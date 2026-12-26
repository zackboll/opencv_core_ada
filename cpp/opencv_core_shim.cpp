#include "opencv_core_shim.h"

#include <opencv2/core.hpp>
#include <opencv2/core/ocl.hpp>
#include <opencv2/core/optim.hpp>

#include <climits>
#include <cstdio>
#include <cstdint>
#include <cfloat>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <algorithm>
#include <exception>
#include <limits>
#include <memory>
#include <new>
#include <set>
#include <stdexcept>
#include <vector>
#include <string>
#include <type_traits>
#include <utility>

struct opencv_core_mat_handle {
    // Optional shallow, reference-counted owner of the storage that value
    // addresses. Ordinary handles leave it empty. A synthetic selected N-D
    // view header is constructed over existing storage without its own
    // UMatData, so storage_guard retains the source allocation. Declared
    // before value so members are destroyed in reverse order: the synthetic
    // header is released before the guard that keeps its storage alive.
    cv::Mat storage_guard;
    cv::Mat value;
    bool temporary_external_view = false;

    opencv_core_mat_handle() = default;

    explicit opencv_core_mat_handle(const cv::Mat &source)
        : value(source) {}
};

struct opencv_core_umat_handle {
    cv::UMat value;
    opencv_core_umat_handle() = default;
    explicit opencv_core_umat_handle(const cv::UMat &source) : value(source) {}
};

struct opencv_core_sparse_mat_handle {
    cv::SparseMat value;
    opencv_core_sparse_mat_handle() = default;
    explicit opencv_core_sparse_mat_handle(const cv::SparseMat &source)
        : value(source) {}
};

struct opencv_core_sparse_const_iterator_handle {
    cv::SparseMat owner;
    cv::SparseMatConstIterator current;
    cv::SparseMatConstIterator finish;
    explicit opencv_core_sparse_const_iterator_handle(const cv::SparseMat &source)
        : owner(source), current(owner.begin()), finish(owner.end()) {}
};

enum class opencv_core_file_storage_structure_kind { map, sequence };

struct opencv_core_file_storage_handle {
    cv::FileStorage value;
    // ABI/lifetime safety: OpenCV 4.10 memory-read sets
    // strbuf = (char *)filename_or_buf and measures it with strlen()
    // while parsing. Keep an owned copy so a temporary Ada C-string
    // cannot dangle during open() or any later access.
    std::string memory_source;
    std::string released_memory_text;
    bool memory_backed = false;
    bool write_mode = false;
    bool released_memory_text_ready = false;
    std::vector<opencv_core_file_storage_structure_kind> write_structure_stack;
    // Declared after value so FileNode copies are destroyed before the
    // FileStorage implementation they reference.
    std::vector<cv::FileNode> read_context_stack;
};


namespace {

constexpr std::size_t error_message_capacity = 1024;
constexpr int maximum_jacobi_dimension = 8460;
// Historic CV_MAX_DIM dimensionality: the size of the shim's fixed scratch
// arrays and the raw C ABI dimension-count domain across 4.1 through 5.0.
// CV_MAX_DIM is not a stable C++ API symbol on 4.1/4.6 (C API only).
constexpr int maximum_mat_dimensions = 32;
// Dimension count that may safely be passed to native operations which
// establish a new Mat shape (constructor, reshape). OpenCV 5.0 stores size
// and step in fixed MatShape::MAX_DIMS-slot arrays, smaller than CV_MAX_DIM.
#if CV_VERSION_MAJOR >= 5
constexpr int native_maximum_mat_dimensions =
    static_cast<int>(cv::MatShape::MAX_DIMS);
static_assert(cv::MatShape::MAX_DIMS == 10,
              "review OpenCV 5 native Mat dimension compatibility");
#else
constexpr int native_maximum_mat_dimensions = maximum_mat_dimensions;
#endif
static_assert(native_maximum_mat_dimensions <= maximum_mat_dimensions,
              "native Mat dimension capacity must fit the shim scratch arrays");
thread_local char last_error_message[error_message_capacity] = "";

void clear_error() noexcept {
    last_error_message[0] = '\0';
}

void set_error(const char *message) noexcept {
    const char *safe_message =
        message == nullptr ? "No diagnostic message is available" : message;

    std::snprintf(last_error_message, error_message_capacity, "%s",
                  safe_message);
}

opencv_core_status translate_current_exception() noexcept {
    try {
        throw;
    } catch (const cv::Exception &error) {
        set_error(error.what());
        return OPENCV_CORE_ERROR_OPENCV;
    } catch (const std::exception &error) {
        set_error(error.what());
        return OPENCV_CORE_ERROR_STD;
    } catch (...) {
        set_error("Unknown C++ exception");
        return OPENCV_CORE_ERROR_UNKNOWN;
    }
}

bool int32_sum_exceeds_max(int32_t left, int32_t right) noexcept {
    return left >= 0 && right >= 0 &&
           left > std::numeric_limits<int32_t>::max() - right;
}

int solve_poly_effective_degree(const cv::Mat &coefficients,
                                bool *has_leading_coefficient) {
    const int original_degree = coefficients.rows == 1
                                    ? coefficients.cols - 1
                                    : coefficients.rows - 1;
    int degree = original_degree;
    cv::Mat converted;
    coefficients.convertTo(
        converted, CV_MAKETYPE(CV_64F, coefficients.channels()));

    const auto coefficient_at = [&converted, &coefficients](int index) {
        return coefficients.channels() == 1
                   ? cv::Vec2d(converted.ptr<double>()[index], 0.0)
                   : converted.ptr<cv::Vec2d>()[index];
    };
    for (; degree > 1; --degree) {
        const cv::Vec2d coefficient = coefficient_at(degree);
        if (std::abs(coefficient[0]) + std::abs(coefficient[1]) > DBL_EPSILON) {
            break;
        }
    }
    const cv::Vec2d leading_coefficient = coefficient_at(degree);
    if (has_leading_coefficient != nullptr) {
        *has_leading_coefficient =
            std::abs(leading_coefficient[0]) + std::abs(leading_coefficient[1]) >
            DBL_EPSILON;
    }
    return degree;
}

bool int32_product_exceeds_max(int32_t left, int32_t right) noexcept {
    return left > 0 && right > 0 &&
           left > std::numeric_limits<int32_t>::max() / right;
}

bool checked_size_mul(size_t a, size_t b, size_t *result) noexcept {
    if (result == nullptr) {
        return false;
    }
    if (a != 0 && b > std::numeric_limits<size_t>::max() / a) {
        return false;
    }
    *result = a * b;
    return true;
}

bool checked_size_add(size_t a, size_t b, size_t *result) noexcept {
    if (result == nullptr) {
        return false;
    }
    if (b > std::numeric_limits<size_t>::max() - a) {
        return false;
    }
    *result = a + b;
    return true;
}

bool checked_align_size_16(size_t value, size_t *result) noexcept {
    const size_t padding = (static_cast<size_t>(16) - (value % 16u)) % 16u;
    return checked_size_add(value, padding, result);
}

bool solve_lp_workspace_fits_size_t(int variables, int constraints) noexcept {
    if (variables < 1 || constraints < 1) {
        return false;
    }

    size_t big_b_elements = 0;
    size_t big_b_bytes = 0;
    if (!checked_size_mul(static_cast<size_t>(constraints),
                          static_cast<size_t>(variables) + 2,
                          &big_b_elements) ||
        !checked_size_mul(big_b_elements, sizeof(double), &big_b_bytes)) {
        return false;
    }

    size_t big_c_bytes = 0;
    size_t solution_bytes = 0;
    return checked_size_mul(static_cast<size_t>(variables) + 1, sizeof(double),
                            &big_c_bytes) &&
           checked_size_mul(static_cast<size_t>(variables), sizeof(double),
                            &solution_bytes);
}

// Models OpenCV 4.10 _SVDcompute's AutoBuffer size:
//   urows * astep + n * vstep + n * esz + 32
// with astep = alignSize(m * esz, 16) and vstep = alignSize(n * esz, 16).
// solveZ requests FULL_UV only when original rows < columns.
bool svd_solve_zero_workspace_fits_size_t(int rows, int columns,
                                          size_t esz) noexcept {
    if (rows < 0 || columns < 0) {
        return false;
    }

    const size_t original_rows = static_cast<size_t>(rows);
    const size_t original_columns = static_cast<size_t>(columns);
    const size_t m =
        original_rows >= original_columns ? original_rows : original_columns;
    const size_t n =
        original_rows >= original_columns ? original_columns : original_rows;
    const bool full_uv = rows < columns;
    const size_t urows = full_uv ? m : n;

    size_t raw_astep = 0;
    if (!checked_size_mul(m, esz, &raw_astep)) {
        return false;
    }
    size_t astep = 0;
    if (!checked_align_size_16(raw_astep, &astep)) {
        return false;
    }

    size_t raw_vstep = 0;
    if (!checked_size_mul(n, esz, &raw_vstep)) {
        return false;
    }
    size_t vstep = 0;
    if (!checked_align_size_16(raw_vstep, &vstep)) {
        return false;
    }

    size_t part_u = 0;
    if (!checked_size_mul(urows, astep, &part_u)) {
        return false;
    }
    size_t part_v = 0;
    if (!checked_size_mul(n, vstep, &part_v)) {
        return false;
    }
    size_t part_w = 0;
    if (!checked_size_mul(n, esz, &part_w)) {
        return false;
    }

    size_t workspace = 0;
    if (!checked_size_add(part_u, part_v, &workspace)) {
        return false;
    }
    if (!checked_size_add(workspace, part_w, &workspace)) {
        return false;
    }
    return checked_size_add(workspace, static_cast<size_t>(32), &workspace);
}

// Models the OpenCV 4.10 cv::solve DECOMP_SVD workspace:
//   asize + 32 + n * 5 * esz + n * vstep + nb * sizeof(double) + 32
// where vstep = alignSize(n * esz, 16),
// astep = alignSize(m * esz, 16), and asize = astep * n.
bool solve_svd_workspace_fits_size_t(int m, int n, int nb,
                                     size_t esz) noexcept {
    if (m < 0 || n < 0 || nb < 0 ||
        n > std::numeric_limits<int>::max() / 5) {
        return false;
    }

    size_t raw_vstep = 0;
    size_t vstep = 0;
    size_t raw_astep = 0;
    size_t astep = 0;
    size_t asize = 0;
    size_t workspace = 0;
    size_t part = 0;
    if (!checked_size_mul(static_cast<size_t>(n), esz, &raw_vstep) ||
        !checked_align_size_16(raw_vstep, &vstep) ||
        !checked_size_mul(static_cast<size_t>(m), esz, &raw_astep) ||
        !checked_align_size_16(raw_astep, &astep) ||
        !checked_size_mul(astep, static_cast<size_t>(n), &asize) ||
        !checked_size_add(asize, static_cast<size_t>(32), &workspace) ||
        !checked_size_mul(static_cast<size_t>(n * 5), esz, &part) ||
        !checked_size_add(workspace, part, &workspace) ||
        !checked_size_mul(static_cast<size_t>(n), vstep, &part) ||
        !checked_size_add(workspace, part, &workspace) ||
        !checked_size_mul(static_cast<size_t>(nb), sizeof(double), &part) ||
        !checked_size_add(workspace, part, &workspace)) {
        return false;
    }
    return checked_size_add(workspace, static_cast<size_t>(32), &workspace);
}

bool solve_svd_strides_fit_int(int m, int n, int nb, size_t esz,
                               size_t rhs_step) noexcept {
    size_t raw_vstep = 0;
    size_t vstep = 0;
    size_t raw_astep = 0;
    size_t astep = 0;
    if (!checked_size_mul(static_cast<size_t>(n), esz, &raw_vstep) ||
        !checked_align_size_16(raw_vstep, &vstep) ||
        !checked_size_mul(static_cast<size_t>(m), esz, &raw_astep) ||
        !checked_align_size_16(raw_astep, &astep)) {
        return false;
    }

    const size_t int_max =
        static_cast<size_t>(std::numeric_limits<int>::max());
    if (esz == 0 || astep / esz > int_max || vstep / esz > int_max ||
        rhs_step / esz > int_max) {
        return false;
    }

    // ABI safety: OpenCV 4.10 SVBkSbImpl_ evaluates b[j * ldb] for a
    // one-column RHS after converting bstep / sizeof(T) to int.
    const size_t rhs_ld = rhs_step / esz;
    return nb != 1 || m == 0 || rhs_ld == 0 ||
           static_cast<size_t>(m) <= int_max / rhs_ld;
}

opencv_core_status invalid_argument(const char *message) noexcept {
    set_error(message);
    return OPENCV_CORE_ERROR_INVALID_ARGUMENT;
}

std::pair<size_t, size_t> roi_byte_spans(const cv::Mat &value) {
    return {static_cast<size_t>(value.data - value.datastart),
            static_cast<size_t>(value.dataend - value.datastart)};
}

std::pair<size_t, size_t> roi_byte_spans(const cv::UMat &value) {
    return {value.offset, value.u->size};
}

template <typename Matrix>
opencv_core_status roi_geometry_preflight(const Matrix &value) {
    // ABI safety: Mat::locateROI subtracts data/datastart/dataend pointers;
    // UMat::locateROI dereferences u->size. Empty headers have no such storage.
    if (value.empty()) {
        return invalid_argument("region geometry requires native storage");
    }
    // ABI safety: the overflow preflight and native adjustment use 2-D
    // rows/cols/step fields, not N-D extents (rows/cols can be -1 for N-D).
    if (value.dims != 2) {
        return invalid_argument("region geometry requires a 2-D native header");
    }
    // ABI safety: locateROI converts allocation byte spans to ptrdiff_t;
    // a larger span cannot be represented by its pointer/offset arithmetic.
    if (value.u != nullptr && value.u->size >
        static_cast<size_t>(std::numeric_limits<ptrdiff_t>::max())) {
        return invalid_argument("region allocation exceeds ptrdiff_t range");
    }
    // ABI safety: upstream narrows offset/step, remainder/elemSize and parent
    // extents to int, then adds ofs.x + cols and ofs.y + rows as signed int.
    // Reshaped Core-owned headers can retain a span whose inferred parent
    // axis exceeds int even though the current axes fit. Check precisely
    // those intermediates before native locateROI, without imposing a cap on
    // valid dimensions or using these calculations as the returned geometry.
    const size_t step = value.step[0], element = value.elemSize();
    if (step == 0 || element == 0)
        return invalid_argument("region geometry has no native byte stride");
    const auto spans = roi_byte_spans(value);
    const size_t start = spans.first, span = spans.second;
    const size_t int_max = static_cast<size_t>(std::numeric_limits<int>::max());
    if (start > span || span >
        static_cast<size_t>(std::numeric_limits<ptrdiff_t>::max()))
        return invalid_argument("region byte span exceeds native pointer range");
    const size_t y = start / step, x = (start % step) / element;
    if (y > int_max || x > int_max ||
        static_cast<size_t>(value.rows) > int_max - y ||
        static_cast<size_t>(value.cols) > int_max - x)
        return invalid_argument("region offset plus extent exceeds native int");
    const size_t end_x = x + static_cast<size_t>(value.cols);
    if (end_x > span / element)
        return invalid_argument("region row extent exceeds retained byte span");
    const size_t height_minus_one = (span - end_x * element) / step;
    if (height_minus_one >= int_max)
        return invalid_argument("region whole height exceeds native int");
    const size_t height = std::max(height_minus_one + 1,
                                  y + static_cast<size_t>(value.rows));
    if (height - 1 > span / step ||
        (span - (height - 1) * step) / element > int_max)
        return invalid_argument("region whole width exceeds native int");
    return OPENCV_CORE_OK;
}

bool fits_native_int(int64_t value) noexcept {
    return value >= std::numeric_limits<int>::min() &&
           value <= std::numeric_limits<int>::max();
}

template <typename Matrix>
opencv_core_status roi_adjustment_preflight(const Matrix &value,
    int32_t top, int32_t bottom, int32_t left, int32_t right) {
    cv::Size whole;
    cv::Point offset;
    value.locateROI(whole, offset);
    const int64_t row_end = int64_t(offset.y) + value.rows;
    const int64_t col_end = int64_t(offset.x) + value.cols;
    // ABI safety: upstream evaluates ofs.y - dtop, ofs.y + rows + dbottom,
    // ofs.x - dleft, and ofs.x + cols + dright as signed int BEFORE clipping.
    // Check both additions in the left-associative end expressions as well.
    if (!fits_native_int(top) || !fits_native_int(bottom) ||
        !fits_native_int(left) || !fits_native_int(right) ||
        !fits_native_int(row_end) || !fits_native_int(col_end) ||
        !fits_native_int(int64_t(offset.y) - top) ||
        !fits_native_int(row_end + bottom) ||
        !fits_native_int(int64_t(offset.x) - left) ||
        !fits_native_int(col_end + right)) {
        return invalid_argument("region adjustment would overflow native int");
    }
    return OPENCV_CORE_OK;
}

opencv_core_status roi_temporary_preflight(const opencv_core_mat_handle *self) {
    // ABI safety: external/synthetic headers are temporary logical
    // capabilities. Parent inference or growth could expose row padding or
    // storage outside their callback-scoped logical view (including guards).
    if (self->temporary_external_view) {
        return invalid_argument(
            "Mat parent geometry is unavailable for temporary views");
    }
    return OPENCV_CORE_OK;
}

opencv_core_status roi_mat_pointer_preflight(const cv::Mat &value,
    int32_t top, int32_t bottom, int32_t left, int32_t right) {
    cv::Size whole;
    cv::Point offset;
    value.locateROI(whole, offset);
    const auto clamp = [](int64_t boundary, int extent) {
        return static_cast<size_t>(std::max(int64_t(0),
            std::min(boundary, int64_t(extent))));
    };
    const size_t row = std::min(clamp(int64_t(offset.y) - top, whole.height),
        clamp(int64_t(offset.y) + value.rows + bottom, whole.height));
    const size_t col = std::min(clamp(int64_t(offset.x) - left, whole.width),
        clamp(int64_t(offset.x) + value.cols + right, whole.width));
    // ABI safety: both endpoints can clip to the bottom edge with a nonzero
    // column. Even an empty result makes Mat::adjustROI form a data pointer;
    // row*step + col*elemSize must not go beyond the allocation's one-past end.
    const size_t limit = static_cast<size_t>(value.datalimit - value.datastart);
    if (row > limit / value.step[0] ||
        col > (limit - row * value.step[0]) / value.elemSize())
        return invalid_argument("region adjustment would form a pointer past allocation");
    return OPENCV_CORE_OK;
}

#if CV_VERSION_MAJOR == 4 && CV_VERSION_MINOR < 9
void adjust_mat_roi_legacy_safe(cv::Mat &candidate,
    int top, int bottom, int left, int right) {
    // ABI safety: pre-4.9 Mat::adjustROI converts negative row/column deltas
    // to size_t before pointer addition. Preserve its native endpoint/header
    // algorithm, but use the signed displacement introduced in OpenCV 4.9.
    // The caller has already checked storage, 2-D geometry, native int
    // expressions, representable allocation spans and the final data pointer.
    cv::Size whole;
    cv::Point ofs;
    candidate.locateROI(whole, ofs);
    int row1 = std::min(std::max(ofs.y - top, 0), whole.height);
    int row2 = std::max(0, std::min(ofs.y + candidate.rows + bottom, whole.height));
    int col1 = std::min(std::max(ofs.x - left, 0), whole.width);
    int col2 = std::max(0, std::min(ofs.x + candidate.cols + right, whole.width));
    if (row1 > row2) std::swap(row1, row2);
    if (col1 > col2) std::swap(col1, col2);

    candidate.data +=
        (row1 - ofs.y) * static_cast<std::ptrdiff_t>(candidate.step[0])
        + (col1 - ofs.x) * static_cast<std::ptrdiff_t>(candidate.elemSize());
    candidate.rows = row2 - row1;
    candidate.cols = col2 - col1;
    candidate.size.p[0] = candidate.rows;
    candidate.size.p[1] = candidate.cols;
    candidate.updateContinuityFlag();
}
#endif

opencv_core_status reject_temporary_external_view(
    const opencv_core_mat_handle *source) noexcept {
    if (source != nullptr && source->temporary_external_view) {
        return invalid_argument(
            "temporary external-buffer Mat views cannot create shallow aliases");
    }
    return OPENCV_CORE_OK;
}

bool to_opencv_norm(int32_t norm_kind, int &opencv_norm) noexcept {
    switch (norm_kind) {
    case OPENCV_CORE_NORM_L1:
        opencv_norm = cv::NORM_L1;
        return true;
    case OPENCV_CORE_NORM_L2:
        opencv_norm = cv::NORM_L2;
        return true;
    case OPENCV_CORE_NORM_INF:
        opencv_norm = cv::NORM_INF;
        return true;
    default:
        return false;
    }
}

cv::Mat source_for_norm(const cv::Mat &source) {
#if CV_VERSION_MAJOR > 4 || (CV_VERSION_MAJOR == 4 && CV_VERSION_MINOR >= 8)
    return source;
#else
    // OpenCV < 4.8 single-source cv::norm has no CV_16F kernel.
    // Convert to CV_32F so absolute-norm results match later versions
    // that convert internally before the same L1/L2/Inf kernels.
    // convertTo is lossless for values representable in Float16,
    // preserves channel count, and leaves the borrowed source unchanged.
    // An empty CV_16F Mat stays empty and still returns zero.
    if (source.depth() != CV_16F) {
        return source;
    }

    cv::Mat converted;
    source.convertTo(converted, CV_32F);
    return converted;
#endif
}

bool to_opencv_normalize_kind(int32_t normalize_kind,
                              int &opencv_normalize_kind) noexcept {
    switch (normalize_kind) {
    case OPENCV_CORE_NORMALIZE_L1:
        opencv_normalize_kind = cv::NORM_L1;
        return true;
    case OPENCV_CORE_NORMALIZE_L2:
        opencv_normalize_kind = cv::NORM_L2;
        return true;
    case OPENCV_CORE_NORMALIZE_INF:
        opencv_normalize_kind = cv::NORM_INF;
        return true;
    case OPENCV_CORE_NORMALIZE_MIN_MAX:
        opencv_normalize_kind = cv::NORM_MINMAX;
        return true;
    default:
        return false;
    }
}

bool to_opencv_border_kind(int32_t border_kind, int &opencv_border_kind) noexcept {
    switch (border_kind) {
    case OPENCV_CORE_BORDER_CONSTANT:
        opencv_border_kind = cv::BORDER_CONSTANT;
        return true;
    case OPENCV_CORE_BORDER_REPLICATE:
        opencv_border_kind = cv::BORDER_REPLICATE;
        return true;
    case OPENCV_CORE_BORDER_REFLECT:
        opencv_border_kind = cv::BORDER_REFLECT;
        return true;
    case OPENCV_CORE_BORDER_REFLECT_101:
        opencv_border_kind = cv::BORDER_REFLECT_101;
        return true;
    case OPENCV_CORE_BORDER_WRAP:
        opencv_border_kind = cv::BORDER_WRAP;
        return true;
    default:
        return false;
    }
}

opencv_core_status validate_border_interpolate_arithmetic(
    int32_t position, int32_t length, int32_t border_kind) noexcept {
    if (position >= 0 && position < length) {
        return OPENCV_CORE_OK;
    }

    if ((border_kind == OPENCV_CORE_BORDER_REFLECT ||
         border_kind == OPENCV_CORE_BORDER_REFLECT_101) &&
        position == std::numeric_limits<int32_t>::min()) {
        // ABI safety: OpenCV 4.10 evaluates -p for an out-of-range negative
        // reflected coordinate. Negating INT32_MIN is signed overflow.
        return invalid_argument(
            "reflect border interpolation would negate INT32_MIN");
    }

    if (border_kind == OPENCV_CORE_BORDER_WRAP && position < 0) {
        const int64_t first_subtraction =
            static_cast<int64_t>(position) - static_cast<int64_t>(length);
        // ABI safety: OpenCV 4.10 evaluates p - len before adding 1. This
        // must be representable before the shim calls OpenCV.
        if (first_subtraction < std::numeric_limits<int32_t>::min()) {
            return invalid_argument(
                "wrap border interpolation would overflow p - length");
        }
    }

    return OPENCV_CORE_OK;
}

bool to_opencv_compare_kind(int32_t comparison_kind,
                            int &opencv_compare_kind) noexcept {
    switch (comparison_kind) {
    case OPENCV_CORE_COMPARE_EQUAL:
        opencv_compare_kind = cv::CMP_EQ;
        return true;
    case OPENCV_CORE_COMPARE_NOT_EQUAL:
        opencv_compare_kind = cv::CMP_NE;
        return true;
    case OPENCV_CORE_COMPARE_LESS_THAN:
        opencv_compare_kind = cv::CMP_LT;
        return true;
    case OPENCV_CORE_COMPARE_LESS_OR_EQUAL:
        opencv_compare_kind = cv::CMP_LE;
        return true;
    case OPENCV_CORE_COMPARE_GREATER_THAN:
        opencv_compare_kind = cv::CMP_GT;
        return true;
    case OPENCV_CORE_COMPARE_GREATER_OR_EQUAL:
        opencv_compare_kind = cv::CMP_GE;
        return true;
    default:
        return false;
    }
}

bool to_opencv_depth(int32_t depth, int &opencv_depth) noexcept {
    switch (depth) {
    case OPENCV_CORE_DEPTH_UINT8:
        opencv_depth = CV_8U;
        return true;
    case OPENCV_CORE_DEPTH_INT8:
        opencv_depth = CV_8S;
        return true;
    case OPENCV_CORE_DEPTH_UINT16:
        opencv_depth = CV_16U;
        return true;
    case OPENCV_CORE_DEPTH_INT16:
        opencv_depth = CV_16S;
        return true;
    case OPENCV_CORE_DEPTH_INT32:
        opencv_depth = CV_32S;
        return true;
    case OPENCV_CORE_DEPTH_FLOAT32:
        opencv_depth = CV_32F;
        return true;
    case OPENCV_CORE_DEPTH_FLOAT64:
        opencv_depth = CV_64F;
        return true;
    case OPENCV_CORE_DEPTH_FLOAT16:
        opencv_depth = CV_16F;
        return true;
    default:
        return false;
    }
}

cv::Scalar to_opencv_scalar(const opencv_core_scalar &value) {
    return cv::Scalar(value.component_0, value.component_1, value.component_2,
                      value.component_3);
}

opencv_core_scalar from_opencv_scalar(const cv::Scalar &value) noexcept {
    return {value[0], value[1], value[2], value[3]};
}

cv::Vec<uint8_t, 3>
to_opencv_vec3(const opencv_core_uint8_vec3 &value) noexcept {
    return cv::Vec<uint8_t, 3>(value.component_0, value.component_1,
                               value.component_2);
}

opencv_core_uint8_vec3
from_opencv_vec3(const cv::Vec<uint8_t, 3> &value) noexcept {
    return {value[0], value[1], value[2]};
}

static_assert(
    sizeof(opencv_core_uint16_vec3) == 6 &&
        offsetof(opencv_core_uint16_vec3, component_0) == 0 &&
        offsetof(opencv_core_uint16_vec3, component_1) == 2 &&
        offsetof(opencv_core_uint16_vec3, component_2) == 4,
    "UInt16 Vec3 C ABI must contain three contiguous uint16_t values");
static_assert(sizeof(uint16_t) == 2 && sizeof(cv::Vec<uint16_t, 3>) == 6 &&
                  CV_ELEM_SIZE(CV_16UC3) == 6 &&
                  alignof(cv::Vec<uint16_t, 3>) <= 2,
              "UInt16 Vec3 native storage requires two-byte alignment");

static_assert(sizeof(int16_t) == 2 && sizeof(short) == 2,
              "Int16 C ABI must match OpenCV short");
// The ABI and native scalars need the same domain, not C++ type identity.
static_assert(sizeof(int32_t) == 4 && sizeof(int) == 4 &&
                  std::numeric_limits<int>::is_signed &&
                  std::numeric_limits<int>::min() == INT32_MIN &&
                  std::numeric_limits<int>::max() == INT32_MAX &&
                  alignof(int) == 4,
              "OpenCV int must cover exactly the signed int32_t domain");
static_assert(sizeof(opencv_core_int32_vec2) == 8 &&
                  offsetof(opencv_core_int32_vec2, component_0) == 0 &&
                  offsetof(opencv_core_int32_vec2, component_1) == 4 &&
                  sizeof(cv::Vec<int, 2>) == 8 && CV_ELEM_SIZE(CV_32SC2) == 8 &&
                  alignof(opencv_core_int32_vec2) <= 4 &&
                  alignof(cv::Vec<int, 2>) <= 4,
              "Int32 Vec2 ABI and native layout mismatch");
static_assert(sizeof(opencv_core_int32_vec3) == 12 &&
                  offsetof(opencv_core_int32_vec3, component_0) == 0 &&
                  offsetof(opencv_core_int32_vec3, component_1) == 4 &&
                  offsetof(opencv_core_int32_vec3, component_2) == 8 &&
                  sizeof(cv::Vec<int, 3>) == 12 && CV_ELEM_SIZE(CV_32SC3) == 12 &&
                  alignof(opencv_core_int32_vec3) <= 4 &&
                  alignof(cv::Vec<int, 3>) <= 4,
              "Int32 Vec3 ABI and native layout mismatch");
static_assert(sizeof(opencv_core_int32_vec4) == 16 &&
                  offsetof(opencv_core_int32_vec4, component_0) == 0 &&
                  offsetof(opencv_core_int32_vec4, component_1) == 4 &&
                  offsetof(opencv_core_int32_vec4, component_2) == 8 &&
                  offsetof(opencv_core_int32_vec4, component_3) == 12 &&
                  sizeof(cv::Vec<int, 4>) == 16 && CV_ELEM_SIZE(CV_32SC4) == 16 &&
                  alignof(opencv_core_int32_vec4) <= 4 &&
                  alignof(cv::Vec<int, 4>) <= 4,
              "Int32 Vec4 ABI and native layout mismatch");

// Signed 8-bit vectors. OpenCV's native CV_8S scalar is schar (signed char
// in 4.1/4.10, int8_t in 5.0); the C ABI scalar is int8_t. Type identity is
// not required, only that both describe exactly the signed -128 .. 127
// domain in one byte, so every component converts explicitly and losslessly.
// cv::Vec<schar, N> is used for native storage; the unsigned Vec2b/Vec3b/
// Vec4b (uchar) aliases are never used.
static_assert(CHAR_BIT == 8, "Int8 vectors require 8-bit bytes");
static_assert(sizeof(int8_t) == 1 && sizeof(schar) == 1 &&
                  std::numeric_limits<schar>::is_signed &&
                  std::numeric_limits<schar>::is_integer &&
                  std::numeric_limits<schar>::min() == INT8_MIN &&
                  std::numeric_limits<schar>::max() == INT8_MAX &&
                  std::numeric_limits<int8_t>::min() == INT8_MIN &&
                  std::numeric_limits<int8_t>::max() == INT8_MAX &&
                  alignof(schar) == 1 && alignof(int8_t) == 1,
              "OpenCV schar must cover exactly the signed int8_t domain");
static_assert(sizeof(opencv_core_int8_vec2) == 2 &&
                  offsetof(opencv_core_int8_vec2, component_0) == 0 &&
                  offsetof(opencv_core_int8_vec2, component_1) == 1 &&
                  sizeof(cv::Vec<schar, 2>) == 2 && CV_ELEM_SIZE(CV_8SC2) == 2 &&
                  alignof(opencv_core_int8_vec2) <= 1 &&
                  alignof(cv::Vec<schar, 2>) <= 1,
              "Int8 Vec2 ABI and native layout mismatch");
static_assert(sizeof(opencv_core_int8_vec3) == 3 &&
                  offsetof(opencv_core_int8_vec3, component_0) == 0 &&
                  offsetof(opencv_core_int8_vec3, component_1) == 1 &&
                  offsetof(opencv_core_int8_vec3, component_2) == 2 &&
                  sizeof(cv::Vec<schar, 3>) == 3 && CV_ELEM_SIZE(CV_8SC3) == 3 &&
                  alignof(opencv_core_int8_vec3) <= 1 &&
                  alignof(cv::Vec<schar, 3>) <= 1,
              "Int8 Vec3 ABI and native layout mismatch");
static_assert(sizeof(opencv_core_int8_vec4) == 4 &&
                  offsetof(opencv_core_int8_vec4, component_0) == 0 &&
                  offsetof(opencv_core_int8_vec4, component_1) == 1 &&
                  offsetof(opencv_core_int8_vec4, component_2) == 2 &&
                  offsetof(opencv_core_int8_vec4, component_3) == 3 &&
                  sizeof(cv::Vec<schar, 4>) == 4 && CV_ELEM_SIZE(CV_8SC4) == 4 &&
                  alignof(opencv_core_int8_vec4) <= 1 &&
                  alignof(cv::Vec<schar, 4>) <= 1,
              "Int8 Vec4 ABI and native layout mismatch");

cv::Vec<schar, 3> to_opencv_vec3(const opencv_core_int8_vec3 &value) noexcept {
    return cv::Vec<schar, 3>(static_cast<schar>(value.component_0),
                             static_cast<schar>(value.component_1),
                             static_cast<schar>(value.component_2));
}

opencv_core_int8_vec3 from_opencv_vec3(const cv::Vec<schar, 3> &value) noexcept {
    return {static_cast<int8_t>(value[0]), static_cast<int8_t>(value[1]),
            static_cast<int8_t>(value[2])};
}

cv::Vec<int, 3> to_opencv_vec3(const opencv_core_int32_vec3 &value) noexcept {
    return cv::Vec<int, 3>(static_cast<int>(value.component_0),
                           static_cast<int>(value.component_1),
                           static_cast<int>(value.component_2));
}

opencv_core_int32_vec3 from_opencv_vec3(const cv::Vec<int, 3> &value) noexcept {
    return {static_cast<int32_t>(value[0]), static_cast<int32_t>(value[1]),
            static_cast<int32_t>(value[2])};
}

static_assert(sizeof(opencv_core_int16_vec3) == 6 &&
                  offsetof(opencv_core_int16_vec3, component_0) == 0 &&
                  offsetof(opencv_core_int16_vec3, component_1) == 2 &&
                  offsetof(opencv_core_int16_vec3, component_2) == 4 &&
                  sizeof(cv::Vec<short, 3>) == 6 &&
                  CV_ELEM_SIZE(CV_16SC3) == 6 &&
                  alignof(opencv_core_int16_vec3) <= 2 &&
                  alignof(short) == 2 &&
                  alignof(cv::Vec<short, 3>) <= 2,
              "Int16 Vec3 ABI and native layout mismatch");

cv::Vec<short, 3>
to_opencv_vec3(const opencv_core_int16_vec3 &value) noexcept {
    return cv::Vec<short, 3>(value.component_0, value.component_1,
                             value.component_2);
}

opencv_core_int16_vec3
from_opencv_vec3(const cv::Vec<short, 3> &value) noexcept {
    return {value[0], value[1], value[2]};
}

cv::Vec<uint16_t, 3>
to_opencv_vec3(const opencv_core_uint16_vec3 &value) noexcept {
    return cv::Vec<uint16_t, 3>(value.component_0, value.component_1,
                                value.component_2);
}

opencv_core_uint16_vec3
from_opencv_vec3(const cv::Vec<uint16_t, 3> &value) noexcept {
    return {value[0], value[1], value[2]};
}

cv::Vec<float, 3>
to_opencv_vec3(const opencv_core_float32_vec3 &value) noexcept {
    return cv::Vec<float, 3>(value.component_0, value.component_1,
                             value.component_2);
}

opencv_core_float32_vec3
from_opencv_vec3(const cv::Vec<float, 3> &value) noexcept {
    return {value[0], value[1], value[2]};
}

static_assert(sizeof(double) == 8 && sizeof(cv::Vec<double, 3>) == 24,
              "Float64 C3 requires three contiguous 8-byte scalars");
static_assert(CV_ELEM_SIZE(CV_64FC3) == 24,
              "CV_64FC3 elements must occupy 24 bytes");
static_assert(sizeof(opencv_core_float64_vec3) == 24 &&
                  offsetof(opencv_core_float64_vec3, component_0) == 0 &&
                  offsetof(opencv_core_float64_vec3, component_1) == 8 &&
                  offsetof(opencv_core_float64_vec3, component_2) == 16,
              "Float64 Vec3 C ABI must contain three contiguous doubles");

cv::Vec<double, 3>
to_opencv_vec3(const opencv_core_float64_vec3 &value) noexcept {
    return cv::Vec<double, 3>(value.component_0, value.component_1,
                              value.component_2);
}

opencv_core_float64_vec3
from_opencv_vec3(const cv::Vec<double, 3> &value) noexcept {
    return {value[0], value[1], value[2]};
}

static_assert(sizeof(float) == 4 && sizeof(cv::Vec<float, 4>) == 16 &&
                  CV_ELEM_SIZE(CV_32FC4) == 16,
              "Float32 C4 must occupy 16 bytes");
static_assert(sizeof(double) == 8 && sizeof(cv::Vec<double, 4>) == 32 &&
                  CV_ELEM_SIZE(CV_64FC4) == 32,
              "Float64 C4 must occupy 32 bytes");
static_assert(sizeof(opencv_core_uint8_vec4) == 4 &&
                  offsetof(opencv_core_uint8_vec4, component_0) == 0 &&
                  offsetof(opencv_core_uint8_vec4, component_1) == 1 &&
                  offsetof(opencv_core_uint8_vec4, component_2) == 2 &&
                  offsetof(opencv_core_uint8_vec4, component_3) == 3,
              "UInt8 Vec4 ABI layout mismatch");
static_assert(sizeof(cv::Vec<uint8_t, 4>) == 4 &&
                  alignof(cv::Vec<uint8_t, 4>) <= 1,
              "UInt8 Vec4 native storage requires byte alignment");
static_assert(sizeof(opencv_core_uint16_vec4) == 8 &&
                  offsetof(opencv_core_uint16_vec4, component_0) == 0 &&
                  offsetof(opencv_core_uint16_vec4, component_1) == 2 &&
                  offsetof(opencv_core_uint16_vec4, component_2) == 4 &&
                  offsetof(opencv_core_uint16_vec4, component_3) == 6,
              "UInt16 Vec4 ABI layout mismatch");
static_assert(sizeof(uint16_t) == 2 && sizeof(cv::Vec<uint16_t, 4>) == 8 &&
                  CV_ELEM_SIZE(CV_16UC4) == 8 &&
                  alignof(cv::Vec<uint16_t, 4>) <= 2,
              "UInt16 Vec4 native storage requires two-byte alignment");
static_assert(sizeof(opencv_core_int16_vec4) == 8 &&
                  offsetof(opencv_core_int16_vec4, component_0) == 0 &&
                  offsetof(opencv_core_int16_vec4, component_1) == 2 &&
                  offsetof(opencv_core_int16_vec4, component_2) == 4 &&
                  offsetof(opencv_core_int16_vec4, component_3) == 6 &&
                  sizeof(cv::Vec<short, 4>) == 8 &&
                  CV_ELEM_SIZE(CV_16SC4) == 8 &&
                  alignof(opencv_core_int16_vec4) <= 2 &&
                  alignof(cv::Vec<short, 4>) <= 2,
              "Int16 Vec4 ABI and native layout mismatch");
static_assert(sizeof(opencv_core_float32_vec4) == 16 &&
                  offsetof(opencv_core_float32_vec4, component_0) == 0 &&
                  offsetof(opencv_core_float32_vec4, component_1) == 4 &&
                  offsetof(opencv_core_float32_vec4, component_2) == 8 &&
                  offsetof(opencv_core_float32_vec4, component_3) == 12,
              "Float32 Vec4 ABI layout mismatch");
static_assert(sizeof(opencv_core_float64_vec4) == 32 &&
                  offsetof(opencv_core_float64_vec4, component_0) == 0 &&
                  offsetof(opencv_core_float64_vec4, component_1) == 8 &&
                  offsetof(opencv_core_float64_vec4, component_2) == 16 &&
                  offsetof(opencv_core_float64_vec4, component_3) == 24,
              "Float64 Vec4 ABI layout mismatch");

template <typename T, int cn>
void assign_vec(cv::Vec<T, cn> &dest, const cv::Vec<T, cn> &source) {
#if CV_VERSION_MAJOR > 4 || (CV_VERSION_MAJOR == 4 && CV_VERSION_MINOR >= 2)
    dest = source;
#else
    // OpenCV 4.1 Vec has a user-provided copy constructor but no copy
    // assignment operator. The implicit operator= is deprecated
    // (-Wdeprecated-copy) and is an error under this crate's -Werror
    // C++ flags. Copy components instead of using the implicit operator=.
    for (int index = 0; index < cn; ++index) {
        dest[index] = source[index];
    }
#endif
}

bool size_to_abi(std::size_t value, uint64_t &result) noexcept {
    if constexpr (std::numeric_limits<std::size_t>::max() >
                  std::numeric_limits<uint64_t>::max()) {
        if (value > static_cast<std::size_t>(
                        std::numeric_limits<uint64_t>::max())) {
            return false;
        }
    }

    result = static_cast<uint64_t>(value);
    return true;
}

template <typename T>
opencv_core_status prepare_row(const opencv_core_mat_handle *mat, int32_t row,
                               uint64_t element_count, int expected_depth,
                               const char *depth_name, const T *&row_data,
                               std::size_t &byte_count) {
    row_data = nullptr;
    byte_count = 0;
 
    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }
 
    if (row < 0) {
        return invalid_argument("row must not be negative");
    }

    // ABI safety: this helper forms a typed row pointer and copies
    // element_count * sizeof(T) bytes. Depth, channel, dimension, and
    // bounds errors would cause out-of-bounds access here.
    if (mat->value.dims != 2) {
        return invalid_argument("Mat must be two-dimensional");
    }
 
    if (mat->value.depth() != expected_depth) {
        return invalid_argument(depth_name);
    }
 
    if (mat->value.channels() != 1) {
        return invalid_argument("Mat must have exactly one channel");
    }
 
    if (row >= mat->value.rows) {
        return invalid_argument("row is outside Mat bounds");
    }
 
    if (element_count != static_cast<uint64_t>(mat->value.cols)) {
        return invalid_argument("element_count must equal Mat columns");
    }
 
    if (element_count >
        static_cast<uint64_t>(std::numeric_limits<std::size_t>::max() /
                              sizeof(T))) {
        return invalid_argument("row byte count exceeds the native size range");
    }
 
    byte_count = static_cast<std::size_t>(element_count) * sizeof(T);
    row_data = mat->value.template ptr<T>(static_cast<int>(row));
    return OPENCV_CORE_OK;
}

opencv_core_status
prepare_float16_row(const opencv_core_mat_handle *mat, int32_t row,
                    uint64_t element_count, const uint8_t *&row_data,
                    std::size_t &byte_count) {
    row_data = nullptr;
    byte_count = 0;

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    if (row < 0) {
        return invalid_argument("row must not be negative");
    }

    // ABI safety: the shim copies element_count * 2 bytes from a formed
    // row pointer. A non-2-D Mat, a smaller stored element, a missing
    // data pointer, or an out-of-range row would make that copy
    // out-of-bounds.
    if (mat->value.dims != 2) {
        return invalid_argument("Mat must be two-dimensional");
    }

    if (mat->value.depth() != CV_16F) {
        return invalid_argument("Mat depth must be Float16");
    }

    if (mat->value.channels() != 1) {
        return invalid_argument("Mat must have exactly one channel");
    }

    if (row >= mat->value.rows) {
        return invalid_argument("row is outside Mat bounds");
    }

    if (element_count != static_cast<uint64_t>(mat->value.cols)) {
        return invalid_argument("element_count must equal Mat columns");
    }

    // ABI safety: copying two bytes per column from a smaller stored
    // element would read or write past the logical row.
    if (mat->value.elemSize() != sizeof(uint16_t)) {
        return invalid_argument(
            "Mat element size does not match the Float16 row accessor");
    }

    if (element_count >
        static_cast<uint64_t>(std::numeric_limits<std::size_t>::max() /
                              sizeof(uint16_t))) {
        return invalid_argument("row byte count exceeds the native size range");
    }

    byte_count = static_cast<std::size_t>(element_count) * sizeof(uint16_t);

    if (byte_count != 0 && mat->value.data == nullptr) {
        return invalid_argument("Mat has no row storage");
    }

    // Untyped row pointer plus memcpy preserves exact binary16 object
    // bits without aliasing uint16_t as cv::hfloat or cv::float16_t.
    row_data = mat->value.ptr(static_cast<int>(row));
    return OPENCV_CORE_OK;
}

template <typename T, int N>
opencv_core_status
prepare_vector_row(const opencv_core_mat_handle *mat, int32_t row,
                 uint64_t element_count, int expected_depth,
                  const char *depth_name, const char *channel_message,
                  const cv::Vec<T, N> *&row_data) {
    row_data = nullptr;

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    if (row < 0) {
        return invalid_argument("row must not be negative");
    }

    // ABI safety: this helper forms a typed vector row pointer and copies
    // element_count * N scalars. Depth, channel, dimension, and bounds
    // errors would cause out-of-bounds access here.
    if (mat->value.dims != 2) {
        return invalid_argument("Mat must be two-dimensional");
    }

    if (mat->value.depth() != expected_depth) {
        return invalid_argument(depth_name);
    }

    if (mat->value.channels() != N) {
        return invalid_argument(channel_message);
    }

    if (row >= mat->value.rows) {
        return invalid_argument("row is outside Mat bounds");
    }

    if (element_count != static_cast<uint64_t>(mat->value.cols)) {
        return invalid_argument("element_count must equal Mat columns");
    }

    // ABI safety: the shim indexes a row of vector objects and a caller's
    // scalar buffer; their byte extents must fit native size_t arithmetic.
    if (element_count > static_cast<uint64_t>(
                            std::numeric_limits<std::size_t>::max() /
                            (N * sizeof(T)))) {
        return invalid_argument(
            "vector row byte count exceeds the native size range");
    }

    // ABI safety: ptr<T> does not check the element layout or storage before
    // the shim indexes the returned pointer as complete native vectors.
    if (mat->value.elemSize() != sizeof(cv::Vec<T, N>) ||
        (element_count != 0 && mat->value.data == nullptr)) {
        return invalid_argument("Mat has no matching vector row storage");
    }

    row_data = mat->value.template ptr<cv::Vec<T, N>>(static_cast<int>(row));
    return OPENCV_CORE_OK;
}

// Shared exact-storage row boundary for multi-channel CV_16F vectors
// (C2 = 4, C3 = 6, C4 = 8 bytes per element). expected_channels is one of
// 2, 3 or 4; expected_element_size is always 2 * expected_channels.
opencv_core_status
prepare_float16_vector_row(const opencv_core_mat_handle *mat, int32_t row,
                           uint64_t element_count, int expected_channels,
                           std::size_t expected_element_size,
                           const char *channel_message,
                           const char *element_size_message,
                           const uint8_t *&row_data, std::size_t &byte_count) {
    row_data = nullptr;
    byte_count = 0;

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    if (row < 0) {
        return invalid_argument("row must not be negative");
    }

    // ABI safety: the shim copies element_count * expected_element_size
    // bytes from a formed row pointer. A non-2-D Mat, a different channel
    // layout, a smaller stored element, a missing data pointer, or an
    // out-of-range row would make that copy out-of-bounds.
    if (mat->value.dims != 2) {
        return invalid_argument("Mat must be two-dimensional");
    }

    if (mat->value.depth() != CV_16F) {
        return invalid_argument("Mat depth must be Float16");
    }

    if (mat->value.channels() != expected_channels) {
        return invalid_argument(channel_message);
    }

    if (row >= mat->value.rows) {
        return invalid_argument("row is outside Mat bounds");
    }

    if (element_count != static_cast<uint64_t>(mat->value.cols)) {
        return invalid_argument("element_count must equal Mat columns");
    }

    // ABI safety: copying expected_element_size bytes per column from a
    // smaller stored element would read or write past the logical row.
    if (mat->value.elemSize1() != 2 ||
        mat->value.elemSize() != expected_element_size) {
        return invalid_argument(element_size_message);
    }

    if (element_count >
        static_cast<uint64_t>(std::numeric_limits<std::size_t>::max() /
                              expected_element_size)) {
        return invalid_argument("row byte count exceeds the native size range");
    }

    byte_count = static_cast<std::size_t>(element_count) * expected_element_size;

    if (byte_count != 0 && mat->value.data == nullptr) {
        return invalid_argument("Mat has no row storage");
    }

    // Untyped row pointer plus memcpy preserves exact binary16 object
    // bits without aliasing a C++ half type as uint16_t.
    row_data = mat->value.ptr(static_cast<int>(row));
    return OPENCV_CORE_OK;
}

// Float16 C3 row boundary; diagnostics are unchanged from the original
// dedicated C3 helper.
opencv_core_status
prepare_float16_vec3_row(const opencv_core_mat_handle *mat, int32_t row,
                         uint64_t element_count, const uint8_t *&row_data,
                         std::size_t &byte_count) {
    return prepare_float16_vector_row(
        mat, row, element_count, 3, 6, "Mat must have exactly three channels",
        "Mat element size does not match a Float16 Vec3 pixel", row_data,
        byte_count);
}

// ABI safety: Mat::at<T> relies on CV_DbgAssert for type/dimension/
// bounds validation and then performs typed pointer access. Release
// OpenCV builds cannot be relied upon to reject a raw ABI caller safely.
opencv_core_status validate_typed_at(const cv::Mat &mat, int32_t row,
                                     int32_t column, int expected_depth,
                                     int expected_channels,
                                     const char *depth_message,
                                     const char *channel_message) {
    if (row < 0 || column < 0) {
        return invalid_argument("row and column must not be negative");
    }

    if (mat.dims != 2) {
        return invalid_argument("Mat must be two-dimensional");
    }

    if (mat.depth() != expected_depth) {
        return invalid_argument(depth_message);
    }

    if (mat.channels() != expected_channels) {
        return invalid_argument(channel_message);
    }

    if (row >= mat.rows || column >= mat.cols) {
        return invalid_argument("row or column is outside Mat bounds");
    }

    return OPENCV_CORE_OK;
}
 
// ABI safety: Mat::at<T>(const int*) and Mat::ptr(const int*) rely on
// CV_DbgAssert and then perform unchecked pointer arithmetic over
// mat.dims index slots. Release OpenCV builds cannot be relied upon to
// reject a raw ABI caller safely.
opencv_core_status prepare_nd_typed_at(const cv::Mat &mat, int32_t ndims,
                                       const int32_t *indices,
                                       int opencv_indices[],
                                       std::size_t expected_elem_size) {
    if (ndims < 0) {
        return invalid_argument("dimension count must not be negative");
    }

    // ABI safety: the shim copies indices into a 32-slot stack array that
    // matches OpenCV's established Mat dimensionality limit.
    if (ndims > maximum_mat_dimensions) {
        return invalid_argument(
            "dimension count exceeds OpenCV's 32-dimension limit");
    }

    if (ndims > 0 && indices == nullptr) {
        return invalid_argument(
            "indices must not be null when ndims is positive");
    }

    // ABI safety: Mat::ptr(const int*) asserts dims >= 1 and then
    // dereferences the addressed storage.
    if (mat.dims < 1) {
        return invalid_argument("Mat must have at least one dimension");
    }

    // ABI safety: Mat::ptr(const int*) iterates 0 .. mat.dims-1 over idx.
    // A smaller ndims would read past the supplied indices buffer.
    if (ndims != mat.dims) {
        return invalid_argument("index count must equal Mat dimension count");
    }

    // ABI safety: Mat::at<T> dereferences data after pointer arithmetic.
    if (mat.data == nullptr) {
        return invalid_argument("Mat storage must not be null");
    }

    // ABI safety: Mat::at<T> interprets expected_elem_size bytes at the
    // addressed location. A smaller stored element would read or write
    // outside that element.
    if (mat.elemSize() != expected_elem_size) {
        return invalid_argument(
            "Mat element size does not match the accessor type");
    }

    for (int32_t index = 0; index < ndims; ++index) {
        if (indices[index] < 0) {
            return invalid_argument("indices must not be negative");
        }

        // ABI safety: Mat::ptr(const int*) performs unchecked
        // idx[i] * step[i] arithmetic. An out-of-range index would
        // address outside Mat storage.
        if (indices[index] >= mat.size[static_cast<int>(index)]) {
            return invalid_argument("index is outside Mat bounds");
        }

        opencv_indices[index] = static_cast<int>(indices[index]);
    }

    return OPENCV_CORE_OK;
}

// ABI safety: vector N-D access uses Mat::at<cv::Vec<T,N>>(const int*) or
// Mat::ptr(const int*). Both rely on CV_DbgAssert and then form an
// unchecked address. A same-size but different depth or channel layout
// would reinterpret those bytes as the requested vector type.
opencv_core_status prepare_nd_vector_at(const cv::Mat &mat, int32_t ndims,
                                        const int32_t *indices,
                                        int opencv_indices[], int expected_depth,
                                        int expected_channels,
                                        std::size_t expected_elem_size,
                                        const char *depth_message,
                                        const char *channel_message) {
    const opencv_core_status status = prepare_nd_typed_at(
        mat, ndims, indices, opencv_indices, expected_elem_size);
    if (status != OPENCV_CORE_OK) {
        return status;
    }

    if (mat.depth() != expected_depth) {
        return invalid_argument(depth_message);
    }

    if (mat.channels() != expected_channels) {
        return invalid_argument(channel_message);
    }

    return OPENCV_CORE_OK;
}

// Channel count and exact element byte size for the Float16 C2/C4 raw-bit
// records. Component storage order is channel index order. No C++ half type
// (cv::hfloat / cv::float16_t / cv::Vec<half, N>) is named: the layout is
// the stable CV_16F Mat storage representation.
template <typename Abi> struct float16_vector_layout;

template <> struct float16_vector_layout<opencv_core_float16_vec2> {
    static constexpr int channels = 2;
    static constexpr std::size_t element_size = 4;
};

template <> struct float16_vector_layout<opencv_core_float16_vec4> {
    static constexpr int channels = 4;
    static constexpr std::size_t element_size = 8;
};

static_assert(sizeof(uint16_t) == 2 && CV_ELEM_SIZE1(CV_16F) == 2,
              "one binary16 channel must be exactly 2 bytes");
static_assert(sizeof(opencv_core_float16_vec2) == 4 &&
                  offsetof(opencv_core_float16_vec2, component_0) == 0 &&
                  offsetof(opencv_core_float16_vec2, component_1) == 2 &&
                  alignof(opencv_core_float16_vec2) <= 2 &&
                  CV_ELEM_SIZE(CV_16FC2) == 4,
              "Float16 Vec2 ABI must be two packed binary16 encodings "
              "matching one 4-byte CV_16FC2 element");
static_assert(CV_ELEM_SIZE(CV_16FC3) == 6,
              "CV_16FC3 must be one 6-byte element");
static_assert(sizeof(opencv_core_float16_vec4) == 8 &&
                  offsetof(opencv_core_float16_vec4, component_0) == 0 &&
                  offsetof(opencv_core_float16_vec4, component_1) == 2 &&
                  offsetof(opencv_core_float16_vec4, component_2) == 4 &&
                  offsetof(opencv_core_float16_vec4, component_3) == 6 &&
                  alignof(opencv_core_float16_vec4) <= 2 &&
                  CV_ELEM_SIZE(CV_16FC4) == 8,
              "Float16 Vec4 ABI must be four packed binary16 encodings "
              "matching one 8-byte CV_16FC4 element");

const char *float16_vector_channel_message(int channels) noexcept {
    return channels == 2 ? "Mat must have exactly two channels"
                         : "Mat must have exactly four channels";
}

const char *float16_vector_size_message(int channels) noexcept {
    return channels == 2
               ? "Mat element size does not match a Float16 Vec2 element"
               : "Mat element size does not match a Float16 Vec4 element";
}

// The record is a packed sequence of uint16_t encodings (asserted above),
// so one memcpy of element_size bytes moves every component in channel
// order without constructing or converting through a C++ half object.
template <typename Abi>
void copy_float16_element_out(const unsigned char *pixel, Abi &out) noexcept {
    std::memcpy(static_cast<void *>(&out), pixel,
                float16_vector_layout<Abi>::element_size);
}

template <typename Abi>
void copy_float16_element_in(unsigned char *pixel, const Abi &value) noexcept {
    std::memcpy(pixel, static_cast<const void *>(&value),
                float16_vector_layout<Abi>::element_size);
}

// ABI safety: the shim forms Mat::ptr(row) + column * elemSize() itself and
// copies exactly element_size bytes. Depth, exact channel count, 2-D shape,
// bounds and the full element size must all match or the copy could leave
// the stored element; an equal byte size alone is not sufficient identity.
template <typename Abi>
opencv_core_status float16_vector_pixel(const cv::Mat &mat, int32_t row,
                                        int32_t column,
                                        const unsigned char *&pixel) {
    using layout = float16_vector_layout<Abi>;
    pixel = nullptr;
    const opencv_core_status status = validate_typed_at(
        mat, row, column, CV_16F, layout::channels, "Mat depth must be Float16",
        float16_vector_channel_message(layout::channels));
    if (status != OPENCV_CORE_OK) {
        return status;
    }

    if (mat.elemSize1() != 2 || mat.elemSize() != layout::element_size) {
        return invalid_argument(
            float16_vector_size_message(layout::channels));
    }

    pixel = mat.ptr(static_cast<int>(row)) +
            static_cast<std::size_t>(column) * mat.elemSize();
    return OPENCV_CORE_OK;
}

// ABI safety: Mat::ptr(const int*) performs unchecked N-D address
// arithmetic; the shim then copies exactly element_size bytes.
template <typename Abi>
opencv_core_status float16_vector_pixel_nd(const cv::Mat &mat, int32_t ndims,
                                           const int32_t *indices,
                                           const unsigned char *&pixel) {
    using layout = float16_vector_layout<Abi>;
    pixel = nullptr;
    int opencv_indices[maximum_mat_dimensions];
    const opencv_core_status status = prepare_nd_vector_at(
        mat, ndims, indices, opencv_indices, CV_16F, layout::channels,
        layout::element_size, "Mat depth must be Float16",
        float16_vector_channel_message(layout::channels));
    if (status != OPENCV_CORE_OK) {
        return status;
    }

    if (mat.elemSize1() != 2) {
        return invalid_argument(
            float16_vector_size_message(layout::channels));
    }

    pixel = mat.ptr(opencv_indices);
    return OPENCV_CORE_OK;
}

// Get zeroes the complete output record before any validation that can
// fail. Set writes only after every check has passed.
template <typename Abi>
opencv_core_status float16_vector_get(const opencv_core_mat_handle *mat,
                                      int32_t row, int32_t column, Abi *out) {
    clear_error();
    if (out == nullptr) {
        return invalid_argument("out_value must not be null");
    }
    *out = Abi{};
    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }
    try {
        const unsigned char *pixel = nullptr;
        const opencv_core_status status =
            float16_vector_pixel<Abi>(mat->value, row, column, pixel);
        if (status != OPENCV_CORE_OK) {
            return status;
        }
        copy_float16_element_out(pixel, *out);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

template <typename Abi>
opencv_core_status float16_vector_set(opencv_core_mat_handle *mat, int32_t row,
                                      int32_t column, const Abi *value) {
    clear_error();
    if (value == nullptr) {
        return invalid_argument("value must not be null");
    }
    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }
    try {
        const unsigned char *pixel = nullptr;
        const opencv_core_status status =
            float16_vector_pixel<Abi>(mat->value, row, column, pixel);
        if (status != OPENCV_CORE_OK) {
            return status;
        }
        // The addressed bytes are the non-const Mat's own storage.
        copy_float16_element_in(const_cast<unsigned char *>(pixel), *value);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

template <typename Abi>
opencv_core_status float16_vector_get_nd(const opencv_core_mat_handle *mat,
                                         int32_t ndims, const int32_t *indices,
                                         Abi *out) {
    clear_error();
    if (out == nullptr) {
        return invalid_argument("out_value must not be null");
    }
    *out = Abi{};
    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }
    try {
        const unsigned char *pixel = nullptr;
        const opencv_core_status status =
            float16_vector_pixel_nd<Abi>(mat->value, ndims, indices, pixel);
        if (status != OPENCV_CORE_OK) {
            return status;
        }
        copy_float16_element_out(pixel, *out);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

template <typename Abi>
opencv_core_status float16_vector_set_nd(opencv_core_mat_handle *mat,
                                         int32_t ndims, const int32_t *indices,
                                         const Abi *value) {
    clear_error();
    if (value == nullptr) {
        return invalid_argument("value must not be null");
    }
    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }
    try {
        const unsigned char *pixel = nullptr;
        const opencv_core_status status =
            float16_vector_pixel_nd<Abi>(mat->value, ndims, indices, pixel);
        if (status != OPENCV_CORE_OK) {
            return status;
        }
        // The addressed bytes are the non-const Mat's own storage.
        copy_float16_element_in(const_cast<unsigned char *>(pixel), *value);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

// Copies one complete Float16 C2/C4 row in one bulk memcpy. When write is
// false, row bytes go to out_data; when true, in_data bytes go to the row.
template <typename Abi>
opencv_core_status float16_vector_copy_row(const opencv_core_mat_handle *mat,
                                           int32_t row, bool write,
                                           uint16_t *out_data,
                                           const uint16_t *in_data,
                                           uint64_t element_count) {
    clear_error();
    const void *const data =
        write ? static_cast<const void *>(in_data)
              : static_cast<const void *>(out_data);
    if (data == nullptr && element_count != 0) {
        return invalid_argument(
            "data must not be null when element_count is nonzero");
    }
    try {
        using layout = float16_vector_layout<Abi>;
        const uint8_t *row_data = nullptr;
        std::size_t byte_count = 0;
        const opencv_core_status status = prepare_float16_vector_row(
            mat, row, element_count, layout::channels, layout::element_size,
            float16_vector_channel_message(layout::channels),
            float16_vector_size_message(layout::channels), row_data,
            byte_count);
        if (status != OPENCV_CORE_OK) {
            return status;
        }
        if (byte_count != 0) {
            if (write) {
                // The row belongs to the caller's non-const Mat handle.
                std::memcpy(const_cast<uint8_t *>(row_data), in_data,
                            byte_count);
            } else {
                std::memcpy(out_data, row_data, byte_count);
            }
        }
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

static_assert(sizeof(cv::Vec<float, 2>) == 8 &&
                  sizeof(cv::Vec<double, 2>) == 16,
              "OpenCV Vec2 must contain two contiguous native scalars");
static_assert(sizeof(opencv_core_float32_vec2) == 8 &&
                  sizeof(opencv_core_float64_vec2) == 16,
              "C ABI Vec2 records must contain two contiguous scalars");
static_assert(sizeof(opencv_core_uint8_vec2) == 2 &&
                  offsetof(opencv_core_uint8_vec2, component_0) == 0 &&
                  offsetof(opencv_core_uint8_vec2, component_1) == 1 &&
                  sizeof(uint8_t) == 1 && sizeof(cv::Vec<uint8_t, 2>) == 2 &&
                  CV_ELEM_SIZE(CV_8UC2) == 2 &&
                  alignof(cv::Vec<uint8_t, 2>) <= 1,
              "UInt8 Vec2 layout must be two contiguous bytes");
static_assert(sizeof(opencv_core_uint16_vec2) == 4 &&
                  offsetof(opencv_core_uint16_vec2, component_0) == 0 &&
                  offsetof(opencv_core_uint16_vec2, component_1) == 2 &&
                  sizeof(uint16_t) == 2 && sizeof(cv::Vec<uint16_t, 2>) == 4 &&
                  CV_ELEM_SIZE(CV_16UC2) == 4 &&
                  alignof(cv::Vec<uint16_t, 2>) <= 2,
              "UInt16 Vec2 layout must be two contiguous words");
static_assert(sizeof(opencv_core_int16_vec2) == 4 &&
                  offsetof(opencv_core_int16_vec2, component_0) == 0 &&
                  offsetof(opencv_core_int16_vec2, component_1) == 2 &&
                  sizeof(cv::Vec<short, 2>) == 4 &&
                  CV_ELEM_SIZE(CV_16SC2) == 4 &&
                  alignof(opencv_core_int16_vec2) <= 2 &&
                  alignof(cv::Vec<short, 2>) <= 2,
              "Int16 Vec2 ABI and native layout mismatch");

template <typename T, typename Abi>
opencv_core_status vec2_get(const opencv_core_mat_handle *mat, int32_t row,
                            int32_t column, Abi *out, int depth,
                            const char *depth_message) {
    clear_error();
    if (out == nullptr) return invalid_argument("out_value must not be null");
    *out = {0, 0};
    if (mat == nullptr) return invalid_argument("Mat handle must not be null");
    try {
        // ABI safety: Mat::at forms an unchecked typed address in release builds.
        const opencv_core_status status = validate_typed_at(
            mat->value, row, column, depth, 2, depth_message,
            "Mat must have exactly two channels");
        if (status != OPENCV_CORE_OK) return status;
        // ABI safety: typed access dereferences storage and reads one full Vec2.
        if (mat->value.data == nullptr ||
            mat->value.elemSize() != sizeof(cv::Vec<T, 2>))
            return invalid_argument("Mat element size does not match Vec2");
        const auto &v = mat->value.at<cv::Vec<T, 2>>(row, column);
        *out = {v[0], v[1]};
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

template <typename T, typename Abi>
opencv_core_status vec2_set(opencv_core_mat_handle *mat, int32_t row,
                            int32_t column, const Abi *value, int depth,
                            const char *depth_message) {
    clear_error();
    if (value == nullptr) return invalid_argument("value must not be null");
    if (mat == nullptr) return invalid_argument("Mat handle must not be null");
    try {
        // ABI safety: Mat::at forms an unchecked typed address in release builds.
        const opencv_core_status status = validate_typed_at(
            mat->value, row, column, depth, 2, depth_message,
            "Mat must have exactly two channels");
        if (status != OPENCV_CORE_OK) return status;
        // ABI safety: typed access dereferences storage and writes one full Vec2.
        if (mat->value.data == nullptr ||
            mat->value.elemSize() != sizeof(cv::Vec<T, 2>))
            return invalid_argument("Mat element size does not match Vec2");
        auto &v = mat->value.at<cv::Vec<T, 2>>(row, column);
        v[0] = value->component_0;
        v[1] = value->component_1;
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

template <typename T, typename Abi>
opencv_core_status vec2_get_nd(const opencv_core_mat_handle *mat,
                               int32_t ndims, const int32_t *indices,
                               Abi *out, int depth, const char *message) {
    clear_error();
    if (out == nullptr) return invalid_argument("out_value must not be null");
    *out = {0, 0};
    if (mat == nullptr) return invalid_argument("Mat handle must not be null");
    try {
        int converted[maximum_mat_dimensions];
        const auto status = prepare_nd_vector_at(
            mat->value, ndims, indices, converted, depth, 2,
            sizeof(cv::Vec<T, 2>), message,
            "Mat must have exactly two channels");
        if (status != OPENCV_CORE_OK) return status;
        const auto &v = mat->value.at<cv::Vec<T, 2>>(converted);
        *out = {v[0], v[1]};
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

template <typename T, typename Abi>
opencv_core_status vec2_set_nd(opencv_core_mat_handle *mat, int32_t ndims,
                               const int32_t *indices, const Abi *value,
                               int depth, const char *message) {
    clear_error();
    if (value == nullptr) return invalid_argument("value must not be null");
    if (mat == nullptr) return invalid_argument("Mat handle must not be null");
    try {
        int converted[maximum_mat_dimensions];
        const auto status = prepare_nd_vector_at(
            mat->value, ndims, indices, converted, depth, 2,
            sizeof(cv::Vec<T, 2>), message,
            "Mat must have exactly two channels");
        if (status != OPENCV_CORE_OK) return status;
        auto &v = mat->value.at<cv::Vec<T, 2>>(converted);
        v[0] = value->component_0;
        v[1] = value->component_1;
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

template <typename NativeT, typename AbiT>
opencv_core_status vec2_row(const opencv_core_mat_handle *mat, int32_t row,
                            AbiT *data, uint64_t count, int depth,
                            const char *message, bool write) {
    clear_error();
    if (data == nullptr && count != 0)
        return invalid_argument("row data must not be null");
    if (mat == nullptr) return invalid_argument("Mat handle must not be null");
    try {
        // ABI safety: ptr returns a row address used for count typed writes/reads.
        if (mat->value.dims != 2 || row < 0 || row >= mat->value.rows ||
            count != static_cast<uint64_t>(mat->value.cols) ||
            mat->value.data == nullptr)
            return invalid_argument("row or element count is outside Mat storage");
        // ABI safety: a same-width wrong depth or channel layout would
        // reinterpret native storage through an incompatible typed pointer.
        if (mat->value.depth() != depth) return invalid_argument(message);
        if (mat->value.channels() != 2 ||
            mat->value.elemSize() != sizeof(cv::Vec<NativeT, 2>))
            return invalid_argument("Mat layout must be Vec2");
        // ABI safety: caller-buffer indexing must fit native byte arithmetic.
        if (count > std::numeric_limits<std::size_t>::max() /
                        (2 * sizeof(AbiT)))
            return invalid_argument("row scalar count exceeds native size");
        auto *p = const_cast<cv::Vec<NativeT, 2> *>(
            mat->value.ptr<cv::Vec<NativeT, 2>>(row));
        for (std::size_t i = 0; i < static_cast<std::size_t>(count); ++i) {
            if (write) {
                p[i][0] = static_cast<NativeT>(data[2 * i]);
                p[i][1] = static_cast<NativeT>(data[2 * i + 1]);
            } else {
                data[2 * i] = static_cast<AbiT>(p[i][0]);
                data[2 * i + 1] = static_cast<AbiT>(p[i][1]);
            }
        }
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

#if CV_VERSION_MAJOR > 4 || (CV_VERSION_MAJOR == 4 && CV_VERSION_MINOR >= 10)

using opencv_core_float16_storage = cv::hfloat;
#else
using opencv_core_float16_storage = cv::float16_t;
#endif

static_assert(sizeof(opencv_core_float16_storage) == sizeof(uint16_t),
              "OpenCV binary16 storage must be exactly 16 bits");

uint16_t float16_bits_from_storage(const opencv_core_float16_storage &value) {
    uint16_t bits = 0;
    std::memcpy(&bits, static_cast<const void *>(&value), sizeof(bits));
    return bits;
}

opencv_core_float16_storage float16_storage_from_bits(uint16_t bits) {
    opencv_core_float16_storage value;
    std::memcpy(static_cast<void *>(&value), &bits, sizeof(bits));
    return value;
}


bool from_opencv_depth(int opencv_depth, int32_t &depth) noexcept {
    switch (opencv_depth) {
    case CV_8U:
        depth = OPENCV_CORE_DEPTH_UINT8;
        return true;
    case CV_8S:
        depth = OPENCV_CORE_DEPTH_INT8;
        return true;
    case CV_16U:
        depth = OPENCV_CORE_DEPTH_UINT16;
        return true;
    case CV_16S:
        depth = OPENCV_CORE_DEPTH_INT16;
        return true;
    case CV_32S:
        depth = OPENCV_CORE_DEPTH_INT32;
        return true;
    case CV_32F:
        depth = OPENCV_CORE_DEPTH_FLOAT32;
        return true;
    case CV_64F:
        depth = OPENCV_CORE_DEPTH_FLOAT64;
        return true;
    case CV_16F:
        depth = OPENCV_CORE_DEPTH_FLOAT16;
        return true;
    default:
        return false;
    }
}

bool to_opencv_file_storage_mode(int32_t mode, int &opencv_mode) noexcept {
    switch (mode) {
    case OPENCV_CORE_FILE_STORAGE_READ_ONLY:
        opencv_mode = cv::FileStorage::READ;
        return true;
    case OPENCV_CORE_FILE_STORAGE_WRITE_ONLY:
        opencv_mode = cv::FileStorage::WRITE;
        return true;
    default:
        return false;
    }
}

bool to_opencv_file_storage_format(int32_t format,
                                   int &opencv_format) noexcept {
    switch (format) {
    case OPENCV_CORE_FILE_STORAGE_FORMAT_XML:
        opencv_format = cv::FileStorage::FORMAT_XML;
        return true;
    case OPENCV_CORE_FILE_STORAGE_FORMAT_YAML:
        opencv_format = cv::FileStorage::FORMAT_YAML;
        return true;
    case OPENCV_CORE_FILE_STORAGE_FORMAT_JSON:
        opencv_format = cv::FileStorage::FORMAT_JSON;
        return true;
    default:
        return false;
    }
}

bool to_file_storage_structure_kind(
    int32_t kind, opencv_core_file_storage_structure_kind &decoded) noexcept {
    switch (kind) {
    case OPENCV_CORE_FILE_STORAGE_STRUCTURE_MAP:
        decoded = opencv_core_file_storage_structure_kind::map;
        return true;
    case OPENCV_CORE_FILE_STORAGE_STRUCTURE_SEQUENCE:
        decoded = opencv_core_file_storage_structure_kind::sequence;
        return true;
    default:
        return false;
    }
}

int to_opencv_file_node_flags(
    opencv_core_file_storage_structure_kind kind) noexcept {
    switch (kind) {
    case opencv_core_file_storage_structure_kind::map:
        return cv::FileNode::MAP;
    case opencv_core_file_storage_structure_kind::sequence:
        return cv::FileNode::SEQ;
    }

    return cv::FileNode::NONE;
}

bool write_context_is_sequence(
    const opencv_core_file_storage_handle &storage) noexcept {
    return !storage.write_structure_stack.empty() &&
           storage.write_structure_stack.back() ==
               opencv_core_file_storage_structure_kind::sequence;
}

opencv_core_status require_write_name_for_context(
    const opencv_core_file_storage_handle &storage, const char *name) {
    const bool unnamed = name[0] == '\0';
    if (write_context_is_sequence(storage)) {
        if (!unnamed) {
            return invalid_argument(
                "named write is not valid inside a sequence");
        }
    } else if (unnamed) {
        return invalid_argument(
            "unnamed write is not valid outside a sequence");
    }

    return OPENCV_CORE_OK;
}

cv::FileNode current_read_context(
    const opencv_core_file_storage_handle &storage) {
    if (storage.read_context_stack.empty()) {
        return cv::FileNode();
    }

    return storage.read_context_stack.back();
}

cv::FileNode current_map_context(
    const opencv_core_file_storage_handle &storage) {
    if (storage.read_context_stack.empty()) {
        return storage.value.root();
    }
    return storage.read_context_stack.back();
}

void assign_file_node(cv::FileNode &dest, const cv::FileNode &source) {
#if CV_VERSION_MAJOR > 4 || (CV_VERSION_MAJOR == 4 && CV_VERSION_MINOR >= 2)
    dest = source;
#else
    // OpenCV 4.1 FileNode has a user-provided copy constructor but no
    // copy assignment operator. The implicit operator= is deprecated
    // (-Wdeprecated-copy) and is an error under this crate's -Werror
    // C++ flags. Reconstruct through the copy constructor instead.
    dest.~FileNode();
    new (&dest) cv::FileNode(source);
#endif
}

opencv_core_status lookup_named_node(
    const opencv_core_file_storage_handle &storage, const char *name,
    cv::FileNode &node) {
    assign_file_node(node, cv::FileNode());

    if (storage.read_context_stack.empty()) {
        assign_file_node(node, storage.value[name]);
    } else {
        const cv::FileNode &context = storage.read_context_stack.back();
        if (!context.isMap()) {
            return invalid_argument(
                "named lookup requires a mapping read context");
        }

        assign_file_node(node, context[name]);
    }

    if (node.empty()) {
        return invalid_argument("named file node is missing");
    }

    return OPENCV_CORE_OK;
}

opencv_core_status lookup_indexed_node(
    const opencv_core_file_storage_handle &storage, uint64_t index,
    cv::FileNode &node) {
    assign_file_node(node, cv::FileNode());

    if (storage.read_context_stack.empty()) {
        return invalid_argument(
            "indexed lookup is not valid at the file storage root");
    }

    const cv::FileNode &context = storage.read_context_stack.back();
    if (!context.isSeq()) {
        return invalid_argument(
            "indexed lookup requires a sequence read context");
    }

    const size_t length = context.size();
    if (index >= static_cast<uint64_t>(length)) {
        return invalid_argument("sequence index is out of range");
    }

    // ABI safety: FileNode::operator[](int) takes a signed int. Reject
    // values that cannot convert without implementation-defined narrowing
    // before the shim performs that conversion.
    if (index > static_cast<uint64_t>(std::numeric_limits<int>::max())) {
        return invalid_argument("sequence index exceeds OpenCV int range");
    }

    assign_file_node(node, context[static_cast<int>(index)]);
    if (node.empty()) {
        return invalid_argument("indexed file node is missing");
    }

    return OPENCV_CORE_OK;
}

opencv_core_status classify_file_node(const cv::FileNode &node,
                                      int32_t *out_kind) {
    if (node.isInt()) {
        *out_kind = OPENCV_CORE_FILE_NODE_KIND_INTEGER;
    } else if (node.isReal()) {
        *out_kind = OPENCV_CORE_FILE_NODE_KIND_REAL;
    } else if (node.isString()) {
        *out_kind = OPENCV_CORE_FILE_NODE_KIND_STRING;
    } else if (node.isSeq()) {
        *out_kind = OPENCV_CORE_FILE_NODE_KIND_SEQUENCE;
    } else if (node.isMap()) {
        *out_kind = OPENCV_CORE_FILE_NODE_KIND_MAPPING;
    } else {
        return invalid_argument("file node has an unsupported kind");
    }
    return OPENCV_CORE_OK;
}

opencv_core_status copy_std_string(const std::string &value, char *buffer,
                                   uint64_t capacity, uint64_t *out_length) {
    uint64_t length = 0;
    if (!size_to_abi(value.size(), length)) {
        return invalid_argument("stored string exceeds the ABI size range");
    }

    if (buffer == nullptr) {
        *out_length = length;
        return OPENCV_CORE_OK;
    }

    if (capacity < length) {
        return invalid_argument(
            "string buffer capacity is smaller than the stored value");
    }

    if (!value.empty()) {
        std::memcpy(buffer, value.data(), value.size());
    }

    *out_length = length;
    return OPENCV_CORE_OK;
}

opencv_core_status copy_file_node_string(const cv::FileNode &node,
                                         char *buffer, uint64_t capacity,
                                         uint64_t *out_length) {
    if (!node.isString()) {
        return invalid_argument("file node is not a string");
    }
    return copy_std_string(node.string(), buffer, capacity, out_length);
}

// A default Ada Mat is a genuine cv::Mat() (dims == 0, empty()). Typed
// Create(0, 0, ...) Mats have dims == 2 and are not this case.
bool is_default_empty_mat(const cv::Mat &mat) noexcept {
    return mat.empty() && mat.dims == 0;
}

// After Ada compatibility checks, publicly empty operands may still mix a
// default cv::Mat() (dims == 0) with a typed 0x0 Mat (dims == 2). OpenCV 5
// elementwise output creation can then build a 0-D scalar destination and
// throw in getContinuousSize2D. Detect that mix without treating every
// typed 0x0 pair as a special case.
bool is_compatible_empty_mix(const cv::Mat &left,
                             const cv::Mat &right) noexcept {
    return left.empty() && right.empty() &&
           (is_default_empty_mat(left) || is_default_empty_mat(right));
}

extern "C++" {
template <typename Dense>
bool dense_compatible_empty_mix(const Dense &left, const Dense &right) noexcept {
    return left.empty() && right.empty() &&
           (left.dims == 0 || right.dims == 0);
}

// Preserve Mat's established empty behavior; UMat requires a fresh typed
// header because release() on a default result cannot recover the source type.
static void make_empty_arithmetic_result(const cv::Mat &, const cv::Mat &,
                                         cv::Mat &result) {
    result.release();
}

static void make_empty_dense_like(const cv::UMat &source, cv::UMat &result) {
    if (source.dims == 0) {
        result.release();
    } else {
        result.create(0, 0, source.type(), cv::USAGE_DEFAULT);
    }
}

static void make_empty_arithmetic_result(const cv::UMat &left,
                                         const cv::UMat &right,
                                         cv::UMat &result) {
    // An accepted default/typed mix takes its representation from the typed
    // operand, regardless of operand order.
    make_empty_dense_like(left.dims == 0 ? right : left, result);
}
}

bool is_compatible_empty_mix(const cv::Mat &left, const cv::Mat &right,
                             const cv::Mat &mask) noexcept {
    return left.empty() && right.empty() && mask.empty() &&
           (is_default_empty_mat(left) || is_default_empty_mat(right) ||
            is_default_empty_mat(mask));
}

// OpenCV 5 elementwise output creation can turn a default-empty source into a
// 0-D scalar destination (total() == 1) and then fail in getContinuousSize2D.
// Return an independently owned default-empty result instead of entering that
// path. Do not alias the source header.
opencv_core_status
make_default_empty_mat(opencv_core_mat_handle **out_mat) {
    *out_mat = new opencv_core_mat_handle();
    return OPENCV_CORE_OK;
}

// OpenCV compatibility: construct an independently owned empty result that
// preserves the source header's type. A genuine default cv::Mat() stays a
// genuine default result. A typed empty source (including 0x0) keeps its
// depth and channel count with rows == 0 and columns == 0. Do not alias the
// source header.
opencv_core_status
make_empty_like(const cv::Mat &source, opencv_core_mat_handle **out_mat) {
    if (is_default_empty_mat(source)) {
        return make_default_empty_mat(out_mat);
    }

    *out_mat = new opencv_core_mat_handle(cv::Mat(0, 0, source.type()));
    return OPENCV_CORE_OK;
}

#if !(CV_VERSION_MAJOR > 4 || (CV_VERSION_MAJOR == 4 && CV_VERSION_MINOR >= 6) || \
      (CV_VERSION_MAJOR == 4 && CV_VERSION_MINOR == 5 && CV_VERSION_REVISION >= 5))
template <typename T>
void reduce_arg_extremum_apply(const cv::Mat &src, cv::Mat &dst, int axis,
                               bool minimum, bool last_index) {
    const T *src_ptr = src.ptr<T>();
    int32_t *dst_ptr = dst.ptr<int32_t>();

    const size_t outer_size = src.total(0, axis);
    const auto mid_size = static_cast<size_t>(src.size[axis]);
    const size_t outer_step = src.total(axis);
    const size_t dst_step = dst.total(axis);
    const size_t mid_step = src.total(axis + 1);

    for (size_t outer = 0; outer < outer_size; ++outer) {
        const size_t outer_offset = outer * outer_step;
        const size_t dst_offset = outer * dst_step;
        for (size_t mid = 0; mid != mid_size; ++mid) {
            const size_t src_offset = outer_offset + mid * mid_step;
            for (size_t inner = 0; inner < mid_step; ++inner) {
                int32_t &index = dst_ptr[dst_offset + inner];
                const size_t prev =
                    outer_offset + static_cast<size_t>(index) * mid_step + inner;
                const size_t curr = src_offset + inner;
                const T current = src_ptr[curr];
                const T previous = src_ptr[prev];
                const bool better =
                    minimum ? (last_index ? current <= previous
                                          : current < previous)
                            : (last_index ? current >= previous
                                          : current > previous);
                if (better) {
                    index = static_cast<int32_t>(mid);
                }
            }
        }
    }
}

// OpenCV 4.5.5 introduced cv::reduceArgMin / cv::reduceArgMax. Earlier
// versions have no equivalent API. This 2-D fallback follows the 4.10
// reduceMinMax algorithm: CV_32SC1 output with the reduced axis size set
// to 1, first/last-tie selection, continuous-storage indexing, and
// BadDepth for Float16 / unknown depths.
void reduce_arg_extremum_fallback(const cv::Mat &source, cv::Mat &result,
                                  int axis, bool last_index, bool minimum) {
    CV_Assert(source.channels() == 1);

    const int out_rows = axis == 0 ? 1 : source.rows;
    const int out_cols = axis == 1 ? 1 : source.cols;
    result.create(out_rows, out_cols, CV_32SC1);
    result.setTo(cv::Scalar::all(0));

    cv::Mat src_mat = source;
    if (!src_mat.isContinuous()) {
        src_mat = src_mat.clone();
    }

    switch (src_mat.depth()) {
    case CV_8U:
        reduce_arg_extremum_apply<uint8_t>(src_mat, result, axis, minimum,
                                           last_index);
        break;
    case CV_8S:
        reduce_arg_extremum_apply<int8_t>(src_mat, result, axis, minimum,
                                          last_index);
        break;
    case CV_16U:
        reduce_arg_extremum_apply<uint16_t>(src_mat, result, axis, minimum,
                                            last_index);
        break;
    case CV_16S:
        reduce_arg_extremum_apply<int16_t>(src_mat, result, axis, minimum,
                                           last_index);
        break;
    case CV_32S:
        reduce_arg_extremum_apply<int32_t>(src_mat, result, axis, minimum,
                                           last_index);
        break;
    case CV_32F:
        reduce_arg_extremum_apply<float>(src_mat, result, axis, minimum,
                                         last_index);
        break;
    case CV_64F:
        reduce_arg_extremum_apply<double>(src_mat, result, axis, minimum,
                                          last_index);
        break;
    case CV_16F:
    default:
        CV_Error(cv::Error::BadDepth, "Unsupported matrix type.");
    }
}
#endif

} // namespace

extern "C" {

opencv_core_status opencv_core_sparse_const_iterator_create(
    const opencv_core_sparse_mat_handle *source,
    opencv_core_sparse_const_iterator_handle **out) {
    clear_error();
    if (!out) return invalid_argument("null sparse iterator output");
    *out = nullptr;
    if (!source || !source->value.hdr) return invalid_argument("unallocated sparse source");
    try {
        *out = new opencv_core_sparse_const_iterator_handle(source->value);
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

void opencv_core_sparse_const_iterator_destroy(opencv_core_sparse_const_iterator_handle *self) {
    delete self;
}

} // extern "C": template implementation requires C++ linkage
namespace {
// Sparse vector access copies one complete node element as raw bytes into or
// out of an opencv_core_*_vecN record. That is sound only when the record is
// exactly one CV_<depth>C<N> element: N contiguous channel components in
// channel order, each CV_ELEM_SIZE1 bytes wide, with no padding.
#define SPARSE_VECTOR_LAYOUT_2(name, depth) \
static_assert(sizeof(opencv_core_##name##_vec2) == \
                  static_cast<std::size_t>(CV_ELEM_SIZE(CV_MAKETYPE(depth, 2))) && \
              sizeof(opencv_core_##name##_vec2::component_0) == \
                  static_cast<std::size_t>(CV_ELEM_SIZE1(depth)) && \
              offsetof(opencv_core_##name##_vec2, component_0) == 0 && \
              offsetof(opencv_core_##name##_vec2, component_1) == \
                  sizeof(opencv_core_##name##_vec2::component_0), \
              "sparse " #name " Vec2 must be one packed native element");
#define SPARSE_VECTOR_LAYOUT_3(name, depth) \
static_assert(sizeof(opencv_core_##name##_vec3) == \
                  static_cast<std::size_t>(CV_ELEM_SIZE(CV_MAKETYPE(depth, 3))) && \
              sizeof(opencv_core_##name##_vec3::component_0) == \
                  static_cast<std::size_t>(CV_ELEM_SIZE1(depth)) && \
              offsetof(opencv_core_##name##_vec3, component_0) == 0 && \
              offsetof(opencv_core_##name##_vec3, component_1) == \
                  sizeof(opencv_core_##name##_vec3::component_0) && \
              offsetof(opencv_core_##name##_vec3, component_2) == \
                  2 * sizeof(opencv_core_##name##_vec3::component_0), \
              "sparse " #name " Vec3 must be one packed native element");
#define SPARSE_VECTOR_LAYOUT_4(name, depth) \
static_assert(sizeof(opencv_core_##name##_vec4) == \
                  static_cast<std::size_t>(CV_ELEM_SIZE(CV_MAKETYPE(depth, 4))) && \
              sizeof(opencv_core_##name##_vec4::component_0) == \
                  static_cast<std::size_t>(CV_ELEM_SIZE1(depth)) && \
              offsetof(opencv_core_##name##_vec4, component_0) == 0 && \
              offsetof(opencv_core_##name##_vec4, component_1) == \
                  sizeof(opencv_core_##name##_vec4::component_0) && \
              offsetof(opencv_core_##name##_vec4, component_2) == \
                  2 * sizeof(opencv_core_##name##_vec4::component_0) && \
              offsetof(opencv_core_##name##_vec4, component_3) == \
                  3 * sizeof(opencv_core_##name##_vec4::component_0), \
              "sparse " #name " Vec4 must be one packed native element");
#define SPARSE_VECTOR_LAYOUT(name, depth) \
SPARSE_VECTOR_LAYOUT_2(name, depth) \
SPARSE_VECTOR_LAYOUT_3(name, depth) \
SPARSE_VECTOR_LAYOUT_4(name, depth)
SPARSE_VECTOR_LAYOUT(uint8, CV_8U)
SPARSE_VECTOR_LAYOUT(int8, CV_8S)
SPARSE_VECTOR_LAYOUT(uint16, CV_16U)
SPARSE_VECTOR_LAYOUT(int16, CV_16S)
SPARSE_VECTOR_LAYOUT(int32, CV_32S)
SPARSE_VECTOR_LAYOUT(float16, CV_16F)
SPARSE_VECTOR_LAYOUT(float32, CV_32F)
SPARSE_VECTOR_LAYOUT(float64, CV_64F)
#undef SPARSE_VECTOR_LAYOUT
#undef SPARSE_VECTOR_LAYOUT_4
#undef SPARSE_VECTOR_LAYOUT_3
#undef SPARSE_VECTOR_LAYOUT_2

// T is either a C1 scalar or one of the complete opencv_core_*_vecN records.
// Callers pass the exact native channel count that T represents.
template<typename T> opencv_core_status sparse_iterator_next(
    opencv_core_sparse_const_iterator_handle *it, int32_t dims,
    int32_t *indices, T *value, uint8_t *has_value, int32_t depth,
    int32_t channels) {
    clear_error();
    if (value) std::memset(value, 0, sizeof(T));
    if (has_value) *has_value = 0;
    if (!it || !indices || !value || !has_value)
        return invalid_argument("null sparse iterator argument");
    const cv::SparseMat &owner = it->owner;
    // ABI safety: idx has MAX_DIM slots; mismatched dimensions can overread
    // the node or overwrite a caller buffer sized for a different shape.
    if (!owner.hdr || dims < 1 || dims > static_cast<int32_t>(cv::SparseMat::MAX_DIM) ||
        dims != owner.dims()) return invalid_argument("invalid sparse iterator dimensions");
    // ABI safety: copying a complete T from a node of another depth, channel
    // count or element size reads past the node value or reinterprets the
    // bytes of a different layout; raw callers bypass Ada layout validation.
    if (owner.depth() != depth || owner.channels() != channels ||
        owner.elemSize() != sizeof(T))
        return invalid_argument("incorrect sparse iterator element layout");
    try {
        if (it->current == it->finish) return OPENCV_CORE_OK;
        const cv::SparseMat::Node *node = it->current.node();
        if (!node) return invalid_argument("invalid sparse iterator node");
        // OpenCV stores Node::idx as native int, bounded by the int32_t sparse
        // ABI (extents and coordinates are rejected outside int32_t before a
        // node exists). Convert each coordinate explicitly; do not memcpy the
        // native int representation, which is not the ABI width on every
        // platform.
        static_assert(sizeof(int) >= sizeof(int32_t),
                      "native sparse indices must cover the int32_t ABI");
        int32_t copied_indices[cv::SparseMat::MAX_DIM];
        T copied_value;
        for (int32_t i = 0; i < dims; ++i) {
            const int native_index = node->idx[i];
            // ABI safety: a native int wider than the int32_t index buffer
            // cannot be published without truncation. Reject before advancing.
            if (native_index < std::numeric_limits<int32_t>::min() ||
                native_index > std::numeric_limits<int32_t>::max())
                return invalid_argument("sparse index exceeds ABI width");
            copied_indices[i] = static_cast<int32_t>(native_index);
        }
        std::memcpy(&copied_value, it->current.ptr, sizeof(T));
        ++it->current;
        std::memcpy(indices, copied_indices, static_cast<std::size_t>(dims) * sizeof(int32_t));
        std::memcpy(value, &copied_value, sizeof(T));
        *has_value = 1;
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}
} // namespace
extern "C" {
#define SPARSE_ITERATOR_NEXT(name, scalar, depth) \
opencv_core_status opencv_core_sparse_const_iterator_next_##name( \
    opencv_core_sparse_const_iterator_handle *it, int32_t dims, \
    int32_t *indices, scalar *value, uint8_t *has_value) { \
    return sparse_iterator_next(it, dims, indices, value, has_value, depth, 1); \
}
SPARSE_ITERATOR_NEXT(uint8, uint8_t, CV_8U)
SPARSE_ITERATOR_NEXT(int8, int8_t, CV_8S)
SPARSE_ITERATOR_NEXT(uint16, uint16_t, CV_16U)
SPARSE_ITERATOR_NEXT(int16, int16_t, CV_16S)
SPARSE_ITERATOR_NEXT(int32, int32_t, CV_32S)
SPARSE_ITERATOR_NEXT(float16, uint16_t, CV_16F)
SPARSE_ITERATOR_NEXT(float32, float, CV_32F)
SPARSE_ITERATOR_NEXT(float64, double, CV_64F)
#undef SPARSE_ITERATOR_NEXT

#define SPARSE_VECTOR_ITERATOR_NEXT(name, width, depth) \
opencv_core_status opencv_core_sparse_const_iterator_next_##name##_vec##width( \
    opencv_core_sparse_const_iterator_handle *it, int32_t dims, \
    int32_t *indices, opencv_core_##name##_vec##width *value, uint8_t *has_value) { \
    return sparse_iterator_next(it, dims, indices, value, has_value, depth, width); \
}
#define SPARSE_VECTOR_ITERATOR_NEXT_ALL(name, depth) \
SPARSE_VECTOR_ITERATOR_NEXT(name, 2, depth) \
SPARSE_VECTOR_ITERATOR_NEXT(name, 3, depth) \
SPARSE_VECTOR_ITERATOR_NEXT(name, 4, depth)
SPARSE_VECTOR_ITERATOR_NEXT_ALL(uint8, CV_8U)
SPARSE_VECTOR_ITERATOR_NEXT_ALL(int8, CV_8S)
SPARSE_VECTOR_ITERATOR_NEXT_ALL(uint16, CV_16U)
SPARSE_VECTOR_ITERATOR_NEXT_ALL(int16, CV_16S)
SPARSE_VECTOR_ITERATOR_NEXT_ALL(int32, CV_32S)
SPARSE_VECTOR_ITERATOR_NEXT_ALL(float16, CV_16F)
SPARSE_VECTOR_ITERATOR_NEXT_ALL(float32, CV_32F)
SPARSE_VECTOR_ITERATOR_NEXT_ALL(float64, CV_64F)
#undef SPARSE_VECTOR_ITERATOR_NEXT_ALL
#undef SPARSE_VECTOR_ITERATOR_NEXT

opencv_core_status opencv_core_sparse_create(opencv_core_sparse_mat_handle **out) {
    clear_error();
    if (!out) return invalid_argument("null sparse output");
    *out = nullptr;
    try { *out = new opencv_core_sparse_mat_handle(); return OPENCV_CORE_OK; }
    catch (...) { return translate_current_exception(); }
}

opencv_core_status opencv_core_sparse_create_nd(int32_t dims, const int32_t *sizes,
    int32_t depth, int32_t channels, opencv_core_sparse_mat_handle **out) {
    clear_error();
    if (!out) return invalid_argument("null sparse output");
    *out = nullptr;
    // ABI safety: native SparseMat uses fixed 32-slot shape storage and reads dims extents.
    if (dims < 0 || dims > static_cast<int32_t>(cv::SparseMat::MAX_DIM) || !sizes)
        return invalid_argument("invalid sparse shape or channel encoding");
    // ABI safety: CV_MAKETYPE packs channels-1 in a bounded bit field;
    // out-of-range counts wrap or truncate before OpenCV receives the type.
    if (channels < 1 || channels > OPENCV_CORE_MAX_CHANNELS)
        return invalid_argument("invalid sparse channel encoding");
    int native_depth = 0;
    if (!to_opencv_depth(depth, native_depth)) return invalid_argument("invalid depth");
    try {
        cv::SparseMat mat(dims, sizes, CV_MAKETYPE(native_depth, channels));
        *out = new opencv_core_sparse_mat_handle(mat);
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status opencv_core_sparse_from_dense(const opencv_core_mat_handle *source,
    opencv_core_sparse_mat_handle **out) {
    clear_error();
    if (!out) return invalid_argument("null sparse output");
    *out = nullptr;
    if (!source) return invalid_argument("null dense source");
    try {
        *out = new opencv_core_sparse_mat_handle(cv::SparseMat(source->value));
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status opencv_core_sparse_to_dense(const opencv_core_sparse_mat_handle *source,
    opencv_core_mat_handle **out) {
    clear_error();
    if (!out) return invalid_argument("null dense output");
    *out = nullptr;
    if (!source || !source->value.hdr) return invalid_argument("unallocated sparse source");
    // ABI safety: OpenCV 5 MatShape has fewer slots than SparseMat's 32;
    // copyTo(Mat) would construct a dense header beyond MatShape capacity.
    if (source->value.dims() > native_maximum_mat_dimensions)
        return invalid_argument("sparse dimensions exceed native dense capacity");
    try {
        cv::Mat dense;
        source->value.copyTo(dense);
        *out = new opencv_core_mat_handle(dense);
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status opencv_core_sparse_convert_to_sparse(
    const opencv_core_sparse_mat_handle *source, int32_t output_depth,
    double scale, opencv_core_sparse_mat_handle **out) {
    clear_error();
    if (!out) return invalid_argument("null sparse output");
    *out = nullptr;
    if (!source || !source->value.hdr)
        return invalid_argument("unallocated sparse source");
    int native_depth = 0;
    if (!to_opencv_depth(output_depth, native_depth))
        return invalid_argument("invalid depth");
    try {
        cv::SparseMat converted;
        source->value.convertTo(converted, native_depth, scale);
        *out = new opencv_core_sparse_mat_handle(converted);
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status opencv_core_sparse_convert_to_dense(
    const opencv_core_sparse_mat_handle *source, int32_t output_depth,
    double scale, double offset, opencv_core_mat_handle **out) {
    clear_error();
    if (!out) return invalid_argument("null dense output");
    *out = nullptr;
    if (!source || !source->value.hdr)
        return invalid_argument("unallocated sparse source");
    int native_depth = 0;
    if (!to_opencv_depth(output_depth, native_depth))
        return invalid_argument("invalid depth");
    // ABI safety: OpenCV 5 MatShape has fewer slots than SparseMat's 32;
    // convertTo(Mat) calls Mat::create, which writes size/step past that
    // capacity before its CV_MAX_DIM assertion can reject the shape.
    if (source->value.dims() > native_maximum_mat_dimensions)
        return invalid_argument("sparse dimensions exceed native dense capacity");
    try {
        cv::Mat dense;
        source->value.convertTo(dense, native_depth, scale, offset);
        *out = new opencv_core_mat_handle(dense);
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status opencv_core_sparse_norm(
    const opencv_core_sparse_mat_handle *source, int32_t norm_kind,
    double *result) {
    clear_error();
    if (result == nullptr) {
        return invalid_argument("norm output pointer must not be null");
    }
    *result = 0.0;
    if (source == nullptr || source->value.hdr == nullptr) {
        return invalid_argument("unallocated sparse source");
    }
    int opencv_norm = 0;
    if (!to_opencv_norm(norm_kind, opencv_norm)) {
        return invalid_argument("norm kind is not supported");
    }
    try {
        *result = cv::norm(source->value, opencv_norm);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status opencv_core_sparse_normalize(
    const opencv_core_sparse_mat_handle *source, double target_norm,
    int32_t norm_kind, opencv_core_sparse_mat_handle **out) {
    clear_error();
    if (out == nullptr) {
        return invalid_argument("null sparse output");
    }
    *out = nullptr;
    if (source == nullptr || source->value.hdr == nullptr) {
        return invalid_argument("unallocated sparse source");
    }
    int opencv_norm = 0;
    if (!to_opencv_norm(norm_kind, opencv_norm)) {
        return invalid_argument("norm kind is not supported");
    }
    try {
        cv::SparseMat normalized;
        cv::normalize(source->value, normalized, target_norm, opencv_norm);
        *out = new opencv_core_sparse_mat_handle(normalized);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status opencv_core_sparse_min_max_loc(
    const opencv_core_sparse_mat_handle *source, double *minimum,
    double *maximum, int32_t *minimum_indices, int32_t *maximum_indices,
    int32_t index_count, uint8_t *has_minimum, uint8_t *has_maximum) {
    clear_error();
    if (minimum != nullptr) {
        *minimum = 0.0;
    }
    if (maximum != nullptr) {
        *maximum = 0.0;
    }
    if (has_minimum != nullptr) {
        *has_minimum = 0;
    }
    if (has_maximum != nullptr) {
        *has_maximum = 0;
    }
    if (minimum == nullptr || maximum == nullptr || has_minimum == nullptr ||
        has_maximum == nullptr) {
        return invalid_argument("null sparse extrema output");
    }
    if (source == nullptr || source->value.hdr == nullptr) {
        return invalid_argument("unallocated sparse source");
    }
    const int dims = source->value.dims();
    // ABI safety: OpenCV writes one native int per dimension and does not
    // check the caller buffer length. A mismatched count would write outside
    // the Ada index arrays.
    if (index_count != static_cast<int32_t>(dims) || dims <= 0 ||
        static_cast<int32_t>(dims) > static_cast<int32_t>(cv::SparseMat::MAX_DIM) ||
        minimum_indices == nullptr || maximum_indices == nullptr) {
        return invalid_argument("sparse extrema index buffer mismatch");
    }
    std::memset(minimum_indices, 0, static_cast<std::size_t>(dims) * sizeof(int32_t));
    std::memset(maximum_indices, 0, static_cast<std::size_t>(dims) * sizeof(int32_t));
    try {
        // OpenCV 4.1.0, 4.10.0, and 5.0.0 initialize both trackers to the
        // depth's extreme magnitude and update a location only on a strict
        // comparison. Seed private native index arrays with -1, which cannot
        // be a stored coordinate, and publish a side only when that seed was
        // replaced. Node count cannot distinguish a missing side: +Inf, -Inf,
        // FLT_MAX, and -FLT_MAX can establish only one comparison.
        int native_min[cv::SparseMat::MAX_DIM];
        int native_max[cv::SparseMat::MAX_DIM];
        std::fill_n(native_min, dims, -1);
        std::fill_n(native_max, dims, -1);
        double native_minimum = 0.0;
        double native_maximum = 0.0;
        cv::minMaxLoc(source->value, &native_minimum, &native_maximum,
                      native_min, native_max);
        const bool minimum_established = native_min[0] >= 0;
        const bool maximum_established = native_max[0] >= 0;
        int32_t published_min[cv::SparseMat::MAX_DIM] = {};
        int32_t published_max[cv::SparseMat::MAX_DIM] = {};
        if (minimum_established) {
            for (int axis = 0; axis < dims; ++axis) {
                const int coordinate = native_min[axis];
                // ABI safety: a native int wider than the int32_t index buffer
                // cannot be published without truncation.
                if (coordinate < std::numeric_limits<int32_t>::min() ||
                    coordinate > std::numeric_limits<int32_t>::max()) {
                    return invalid_argument("sparse index exceeds ABI width");
                }
                published_min[axis] = static_cast<int32_t>(coordinate);
            }
        }
        if (maximum_established) {
            for (int axis = 0; axis < dims; ++axis) {
                const int coordinate = native_max[axis];
                // ABI safety: a native int wider than the int32_t index buffer
                // cannot be published without truncation.
                if (coordinate < std::numeric_limits<int32_t>::min() ||
                    coordinate > std::numeric_limits<int32_t>::max()) {
                    return invalid_argument("sparse index exceeds ABI width");
                }
                published_max[axis] = static_cast<int32_t>(coordinate);
            }
        }
        if (minimum_established) {
            *minimum = native_minimum;
            std::memcpy(minimum_indices, published_min,
                        static_cast<std::size_t>(dims) * sizeof(int32_t));
            *has_minimum = 1;
        }
        if (maximum_established) {
            *maximum = native_maximum;
            std::memcpy(maximum_indices, published_max,
                        static_cast<std::size_t>(dims) * sizeof(int32_t));
            *has_maximum = 1;
        }
        return OPENCV_CORE_OK;
    } catch (...) {
        *minimum = 0.0;
        *maximum = 0.0;
        *has_minimum = 0;
        *has_maximum = 0;
        std::memset(minimum_indices, 0,
                    static_cast<std::size_t>(dims) * sizeof(int32_t));
        std::memset(maximum_indices, 0,
                    static_cast<std::size_t>(dims) * sizeof(int32_t));
        return translate_current_exception();
    }
}

opencv_core_status opencv_core_sparse_copy(const opencv_core_sparse_mat_handle *source,
    opencv_core_sparse_mat_handle **out) {
    clear_error();
    if (!out) return invalid_argument("null sparse output");
    *out = nullptr;
    if (!source) return invalid_argument("null sparse source");
    try { *out = new opencv_core_sparse_mat_handle(source->value); return OPENCV_CORE_OK; }
    catch (...) { return translate_current_exception(); }
}

opencv_core_status opencv_core_sparse_clone(const opencv_core_sparse_mat_handle *source,
    opencv_core_sparse_mat_handle **out) {
    clear_error();
    if (!out) return invalid_argument("null sparse output");
    *out = nullptr;
    if (!source) return invalid_argument("null sparse source");
    try { *out = new opencv_core_sparse_mat_handle(source->value.clone()); return OPENCV_CORE_OK; }
    catch (...) { return translate_current_exception(); }
}

void opencv_core_sparse_destroy(opencv_core_sparse_mat_handle *self) {
    try { delete self; } catch (...) { /* no exception crosses the C ABI */ }
}

opencv_core_status opencv_core_sparse_clear(opencv_core_sparse_mat_handle *self) {
    clear_error();
    if (!self) return invalid_argument("null sparse handle");
    try { self->value.clear(); return OPENCV_CORE_OK; }
    catch (...) { return translate_current_exception(); }
}

opencv_core_status opencv_core_sparse_metadata(const opencv_core_sparse_mat_handle *self,
    int32_t *dims, int32_t *depth, int32_t *channels, uint64_t *element_bytes,
    uint64_t *channel_bytes, uint64_t *nodes) {
    clear_error();
    if (dims) *dims = 0;
    if (depth) *depth = 0;
    if (channels) *channels = 0;
    if (element_bytes) *element_bytes = 0;
    if (channel_bytes) *channel_bytes = 0;
    if (nodes) *nodes = 0;
    if (!self || !dims || !depth || !channels || !element_bytes || !channel_bytes || !nodes)
        return invalid_argument("null sparse metadata argument");
    try {
        if (self->value.hdr) {
            const auto &s = self->value;
            if (s.nzcount() > UINT64_MAX || s.elemSize() > UINT64_MAX || s.elemSize1() > UINT64_MAX)
                return invalid_argument("sparse size exceeds ABI width");
            *dims = s.dims(); *depth = s.depth(); *channels = s.channels();
            *element_bytes = static_cast<uint64_t>(s.elemSize());
            *channel_bytes = static_cast<uint64_t>(s.elemSize1());
            *nodes = static_cast<uint64_t>(s.nzcount());
        }
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status opencv_core_sparse_extent(const opencv_core_sparse_mat_handle *self,
    int32_t axis, int32_t *extent) {
    clear_error();
    if (extent) *extent = 0;
    if (!self || !extent || !self->value.hdr || axis < 0 || axis >= self->value.dims())
        return invalid_argument("invalid sparse extent argument");
    try { *extent = self->value.size(axis); return OPENCV_CORE_OK; }
    catch (...) { return translate_current_exception(); }
}

} // extern "C": C++ templates must have C++ linkage
namespace {
opencv_core_status sparse_indices(const opencv_core_sparse_mat_handle *self,
    int32_t dims, const int32_t *indices) {
    if (!self || !self->value.hdr || !indices || dims != self->value.dims())
        return invalid_argument("invalid sparse indices or unallocated handle");
    // ABI safety: native generic ptr/erase do not bounds-check coordinates;
    // an invalid stored index later addresses outside copyTo(Mat) dense storage.
    for (int32_t i = 0; i < dims; ++i)
        if (indices[i] < 0 || indices[i] >= self->value.size(i))
            return invalid_argument("sparse index outside extent");
    return OPENCV_CORE_OK;
}

// T is either a C1 scalar or one of the complete opencv_core_*_vecN records
// whose size and contiguous component offsets are asserted above for the
// sparse vector layouts. Callers pass the channel count that T represents.
template<typename T> opencv_core_status sparse_get(const opencv_core_sparse_mat_handle *self,
    int32_t dims, const int32_t *indices, T *out, int32_t depth, int32_t channels) {
    clear_error();
    if (out) std::memset(out, 0, sizeof(T));
    if (!out) return invalid_argument("null sparse element output");
    if (sparse_indices(self, dims, indices) != OPENCV_CORE_OK)
        return OPENCV_CORE_ERROR_INVALID_ARGUMENT;
    // ABI safety: memcpy of a complete T over a different depth, channel
    // count or element size would read past the node value or reinterpret
    // bytes of another layout; raw callers bypass Ada layout validation.
    if (self->value.depth() != depth || self->value.channels() != channels ||
        self->value.elemSize() != sizeof(T))
        return invalid_argument("incorrect sparse element layout");
    try {
        const uchar *stored = self->value.find<uchar>(indices);
        if (stored) std::memcpy(out, stored, sizeof(T));
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

template<typename T> opencv_core_status sparse_set(opencv_core_sparse_mat_handle *self,
    int32_t dims, const int32_t *indices, const T *value, int32_t depth,
    int32_t channels) {
    clear_error();
    if (!value) return invalid_argument("null sparse element value");
    if (sparse_indices(self, dims, indices) != OPENCV_CORE_OK)
        return OPENCV_CORE_ERROR_INVALID_ARGUMENT;
    // ABI safety: memcpy of a complete T over a different depth, channel
    // count or element size would overwrite past the node value or store
    // bytes of another layout; raw callers bypass Ada layout validation.
    if (self->value.depth() != depth || self->value.channels() != channels ||
        self->value.elemSize() != sizeof(T))
        return invalid_argument("incorrect sparse element layout");
    try {
        T copied_value;
        std::memcpy(&copied_value, value, sizeof(T));
        uchar *stored = self->value.ptr(indices, true);
        std::memcpy(stored, &copied_value, sizeof(T));
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}
}

extern "C" {

opencv_core_status opencv_core_sparse_contains(const opencv_core_sparse_mat_handle *self,
    int32_t dims, const int32_t *indices, uint8_t *found) {
    clear_error();
    if (found) *found = 0;
    if (!found) return invalid_argument("null contains output");
    if (sparse_indices(self, dims, indices) != OPENCV_CORE_OK)
        return OPENCV_CORE_ERROR_INVALID_ARGUMENT;
    try { *found = self->value.find<uchar>(indices) != nullptr ? 1 : 0;
        return OPENCV_CORE_OK; }
    catch (...) { return translate_current_exception(); }
}

opencv_core_status opencv_core_sparse_erase(opencv_core_sparse_mat_handle *self,
    int32_t dims, const int32_t *indices) {
    clear_error();
    if (sparse_indices(self, dims, indices) != OPENCV_CORE_OK)
        return OPENCV_CORE_ERROR_INVALID_ARGUMENT;
    try { self->value.erase(indices); return OPENCV_CORE_OK; }
    catch (...) { return translate_current_exception(); }
}

#define SPARSE_ACCESS(name, scalar, depth) \
opencv_core_status opencv_core_sparse_get_##name(const opencv_core_sparse_mat_handle *s, \
    int32_t n, const int32_t *idx, scalar *v) { return sparse_get(s,n,idx,v,depth,1); } \
opencv_core_status opencv_core_sparse_set_##name(opencv_core_sparse_mat_handle *s, \
    int32_t n, const int32_t *idx, scalar v) { return sparse_set(s,n,idx,&v,depth,1); }
SPARSE_ACCESS(uint8, uint8_t, CV_8U)
SPARSE_ACCESS(int8, int8_t, CV_8S)
SPARSE_ACCESS(uint16, uint16_t, CV_16U)
SPARSE_ACCESS(int16, int16_t, CV_16S)
SPARSE_ACCESS(int32, int32_t, CV_32S)
SPARSE_ACCESS(float16, uint16_t, CV_16F)
SPARSE_ACCESS(float32, float, CV_32F)
SPARSE_ACCESS(float64, double, CV_64F)
#undef SPARSE_ACCESS

#define SPARSE_VECTOR_ACCESS(name, width, depth) \
opencv_core_status opencv_core_sparse_get_##name##_vec##width( \
    const opencv_core_sparse_mat_handle *s, int32_t n, const int32_t *idx, \
    opencv_core_##name##_vec##width *v) { \
    return sparse_get(s, n, idx, v, depth, width); } \
opencv_core_status opencv_core_sparse_set_##name##_vec##width( \
    opencv_core_sparse_mat_handle *s, int32_t n, const int32_t *idx, \
    const opencv_core_##name##_vec##width *v) { \
    return sparse_set(s, n, idx, v, depth, width); }
#define SPARSE_VECTOR_ACCESS_ALL(name, depth) \
SPARSE_VECTOR_ACCESS(name, 2, depth) \
SPARSE_VECTOR_ACCESS(name, 3, depth) \
SPARSE_VECTOR_ACCESS(name, 4, depth)
SPARSE_VECTOR_ACCESS_ALL(uint8, CV_8U)
SPARSE_VECTOR_ACCESS_ALL(int8, CV_8S)
SPARSE_VECTOR_ACCESS_ALL(uint16, CV_16U)
SPARSE_VECTOR_ACCESS_ALL(int16, CV_16S)
SPARSE_VECTOR_ACCESS_ALL(int32, CV_32S)
SPARSE_VECTOR_ACCESS_ALL(float16, CV_16F)
SPARSE_VECTOR_ACCESS_ALL(float32, CV_32F)
SPARSE_VECTOR_ACCESS_ALL(float64, CV_64F)
#undef SPARSE_VECTOR_ACCESS_ALL
#undef SPARSE_VECTOR_ACCESS

const char *opencv_core_last_error_message(void) {
    return last_error_message;
}

opencv_core_status opencv_core_umat_create(opencv_core_umat_handle **out) {
    clear_error();
    if (!out) return invalid_argument("null output UMat pointer");
    *out = nullptr;
    try {
        auto result = std::make_unique<opencv_core_umat_handle>();
        *out = result.release();
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status opencv_core_umat_create_2d(int32_t rows, int32_t columns,
    int32_t depth, int32_t channels, opencv_core_umat_handle **out) {
    clear_error();
    if (!out) return invalid_argument("null output UMat pointer");
    *out = nullptr;
    // ABI safety: CV_MAKETYPE truncates invalid channel counts before OpenCV validates them.
    if (channels < 1 || channels > OPENCV_CORE_MAX_CHANNELS)
        return invalid_argument("invalid channel count");
    int native_depth = 0;
    if (!to_opencv_depth(depth, native_depth)) return invalid_argument("invalid depth");
    try {
        auto result = std::make_unique<opencv_core_umat_handle>();
        result->value.create(rows, columns, CV_MAKETYPE(native_depth, channels),
                             cv::USAGE_DEFAULT);
        *out = result.release();
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status opencv_core_umat_create_nd(int32_t dims, const int32_t *sizes,
    int32_t depth, int32_t channels, opencv_core_umat_handle **out) {
    clear_error();
    if (!out) return invalid_argument("null output UMat pointer");
    *out = nullptr;
    // ABI safety: OpenCV uses fixed 32-slot scratch arrays and, on 5.x,
    // MatShape::MAX_DIMS slots; exceeding capacity can write past either array.
    if (dims < 0 || dims > native_maximum_mat_dimensions)
        return invalid_argument("invalid native dimension count");
    if (!sizes) return invalid_argument("null UMat shape pointer");
    // ABI safety: CV_MAKETYPE truncates invalid channel counts before OpenCV validates them.
    if (channels < 1 || channels > OPENCV_CORE_MAX_CHANNELS)
        return invalid_argument("invalid channel count");
    int native_depth = 0;
    if (!to_opencv_depth(depth, native_depth)) return invalid_argument("invalid depth");
    int extents[maximum_mat_dimensions];
    for (int32_t i = 0; i < dims; ++i) {
        // ABI safety: negative extents can overflow allocator size arithmetic.
        if (sizes[i] < 0) return invalid_argument("negative extent");
        extents[i] = sizes[i];
    }
    try {
        auto result = std::make_unique<opencv_core_umat_handle>();
        result->value.create(dims, extents, CV_MAKETYPE(native_depth, channels),
                             cv::USAGE_DEFAULT);
        *out = result.release();
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

#define UMAT_RESULT(name, input_type, expression) \
opencv_core_status name(const input_type *source, opencv_core_umat_handle **out) { \
    clear_error(); \
    if (!out) return invalid_argument("null output UMat pointer"); \
    *out = nullptr; \
    if (!source) return invalid_argument("null source handle"); \
    try { \
        auto result = std::make_unique<opencv_core_umat_handle>(expression); \
        *out = result.release(); \
        return OPENCV_CORE_OK; \
    } catch (...) { return translate_current_exception(); } \
}
UMAT_RESULT(opencv_core_umat_copy, opencv_core_umat_handle, source->value)
UMAT_RESULT(opencv_core_umat_clone, opencv_core_umat_handle, source->value.clone())
#undef UMAT_RESULT

void opencv_core_umat_destroy(opencv_core_umat_handle *self) {
    try { delete self; } catch (...) { /* No exception crosses the C ABI. */ }
}

opencv_core_status opencv_core_mat_to_umat(const opencv_core_mat_handle *source,
    opencv_core_umat_handle **out) {
    clear_error();
    if (!out) return invalid_argument("null output UMat pointer");
    *out = nullptr;
    if (!source) return invalid_argument("null Mat handle");
    try {
        auto result = std::make_unique<opencv_core_umat_handle>();
        source->value.copyTo(result->value);
        *out = result.release();
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status opencv_core_umat_to_mat(const opencv_core_umat_handle *source,
    opencv_core_mat_handle **out) {
    clear_error();
    if (!out) return invalid_argument("null output Mat pointer");
    *out = nullptr;
    if (!source) return invalid_argument("null UMat handle");
    try {
        auto result = std::make_unique<opencv_core_mat_handle>();
        source->value.copyTo(result->value);
        *out = result.release();
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status opencv_core_umat_copy_to(const opencv_core_umat_handle *source,
    opencv_core_umat_handle **out) {
    clear_error();
    if (!out) return invalid_argument("null output UMat pointer");
    *out = nullptr;
    if (!source) return invalid_argument("null UMat handle");
    try {
        auto result = std::make_unique<opencv_core_umat_handle>();
        source->value.copyTo(result->value);
        *out = result.release();
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status opencv_core_umat_convert_to(const opencv_core_umat_handle *source,
    int32_t depth, double scale, double offset, opencv_core_umat_handle **out) {
    clear_error();
    if (!out) return invalid_argument("null output UMat pointer");
    *out = nullptr;
    if (!source) return invalid_argument("null UMat handle");
    int native_depth = 0;
    if (!to_opencv_depth(depth, native_depth)) return invalid_argument("invalid depth");
    try {
        auto result = std::make_unique<opencv_core_umat_handle>();
        source->value.convertTo(result->value, native_depth, scale, offset);
        *out = result.release();
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status opencv_core_umat_convert_to_into(
    const opencv_core_umat_handle *source, opencv_core_umat_handle *destination,
    int32_t depth, double scale, double offset) {
    clear_error();
    if (!source || !destination)
        return invalid_argument("null conversion source or destination UMat");
    int native_depth = 0;
    // ABI safety: only recognized depth identifiers may select native
    // conversion dispatch/type encodings; arbitrary integers are not depths.
    if (!to_opencv_depth(depth, native_depth))
        return invalid_argument("invalid depth identifier");
    try {
        source->value.convertTo(destination->value, native_depth, scale, offset);
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status opencv_core_umat_set_to(opencv_core_umat_handle *self,
    const opencv_core_scalar *value) {
    clear_error();
    if (!self || !value) return invalid_argument("null UMat or scalar pointer");
    try {
        self->value.setTo(to_opencv_scalar(*value));
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status opencv_core_umat_region(const opencv_core_umat_handle *source,
    int32_t x, int32_t y, int32_t width, int32_t height,
    opencv_core_umat_handle **out) {
    clear_error();
    if (!out) return invalid_argument("null output UMat pointer");
    *out = nullptr;
    if (!source) return invalid_argument("null UMat handle");
    try {
        auto result = std::make_unique<opencv_core_umat_handle>(
            cv::UMat(source->value, cv::Rect(x, y, width, height)));
        *out = result.release();
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status opencv_core_umat_locate_roi(
    const opencv_core_umat_handle *source, int32_t *whole_width,
    int32_t *whole_height, int32_t *offset_x, int32_t *offset_y) {
    clear_error();
    if (whole_width) *whole_width = 0;
    if (whole_height) *whole_height = 0;
    if (offset_x) *offset_x = 0;
    if (offset_y) *offset_y = 0;
    if (!source || !whole_width || !whole_height || !offset_x || !offset_y)
        return invalid_argument("null UMat locate region input/output");
    try {
        const auto status = roi_geometry_preflight(source->value);
        if (status != OPENCV_CORE_OK) return status;
        cv::Size whole;
        cv::Point offset;
        source->value.locateROI(whole, offset);
        *whole_width = static_cast<int32_t>(whole.width);
        *whole_height = static_cast<int32_t>(whole.height);
        *offset_x = static_cast<int32_t>(offset.x);
        *offset_y = static_cast<int32_t>(offset.y);
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status opencv_core_umat_adjust_roi(opencv_core_umat_handle *self,
    int32_t top, int32_t bottom, int32_t left, int32_t right) {
    clear_error();
    if (!self) return invalid_argument("null UMat adjust region handle");
    try {
        auto status = roi_geometry_preflight(self->value);
        if (status != OPENCV_CORE_OK) return status;
        status = roi_adjustment_preflight(self->value, top, bottom, left, right);
        if (status != OPENCV_CORE_OK) return status;
        cv::UMat candidate = self->value;
        candidate.adjustROI(static_cast<int>(top), static_cast<int>(bottom),
                            static_cast<int>(left), static_cast<int>(right));
        self->value = std::move(candidate);
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status opencv_core_umat_slice_nd(const opencv_core_umat_handle *source,
    int32_t dims, const int32_t *starts, const int32_t *stops,
    opencv_core_umat_handle **out) {
    clear_error();
    if (!out) return invalid_argument("null output UMat pointer");
    *out = nullptr;
    if (!source || !starts || !stops) return invalid_argument("null slice input");
    // ABI safety: ranges are indexed by the native source dimension count.
    if (dims != source->value.dims || dims < 1 || dims > native_maximum_mat_dimensions)
        return invalid_argument("invalid slice range count");
    try {
        cv::Range ranges[maximum_mat_dimensions];
        for (int32_t i = 0; i < dims; ++i)
            ranges[i] = cv::Range(starts[i], stops[i]);
        auto result = std::make_unique<opencv_core_umat_handle>(
            cv::UMat(source->value, ranges));
        *out = result.release();
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

#define UMAT_QUERY(name, type, expression) \
opencv_core_status name(const opencv_core_umat_handle *self, type *out) { \
    clear_error(); \
    if (!out) return invalid_argument("null metadata output"); \
    *out = 0; \
    if (!self) return invalid_argument("null UMat handle"); \
    try { *out = static_cast<type>(expression); return OPENCV_CORE_OK; } \
    catch (...) { return translate_current_exception(); } \
}
UMAT_QUERY(opencv_core_umat_is_empty, uint8_t, self->value.empty())
UMAT_QUERY(opencv_core_umat_is_continuous, uint8_t, self->value.isContinuous())
UMAT_QUERY(opencv_core_umat_is_submatrix, uint8_t, self->value.isSubmatrix())
UMAT_QUERY(opencv_core_umat_dimension_count, int32_t, self->value.dims)
UMAT_QUERY(opencv_core_umat_rows, int32_t, self->value.rows)
UMAT_QUERY(opencv_core_umat_columns, int32_t, self->value.cols)
UMAT_QUERY(opencv_core_umat_depth, int32_t, self->value.depth())
UMAT_QUERY(opencv_core_umat_channels, int32_t, self->value.channels())
UMAT_QUERY(opencv_core_umat_total, uint64_t, self->value.total())
UMAT_QUERY(opencv_core_umat_element_size, uint64_t, self->value.elemSize())
UMAT_QUERY(opencv_core_umat_channel_size, uint64_t, self->value.elemSize1())
#undef UMAT_QUERY

opencv_core_status opencv_core_umat_extent(const opencv_core_umat_handle *self,
    int32_t axis, int32_t *out) {
    clear_error();
    if (!out) return invalid_argument("null extent output");
    *out = 0;
    if (!self) return invalid_argument("null UMat handle");
    // ABI safety: UMat::size indexes its dimension array without checking axis.
    if (axis < 0 || axis >= self->value.dims)
        return invalid_argument("extent axis out of bounds");
    try {
        *out = self->value.size[axis];
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status
opencv_core_mat_create(opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    try {
        *out_mat = new opencv_core_mat_handle();
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_create_2d(int32_t rows, int32_t columns, int32_t depth,
                          int32_t channels,
                          opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    // ABI safety: CV_MAKETYPE encodes (channels-1) into a bit field. Values
    // outside 1 .. CV_CN_MAX produce a wrapped or truncated type before
    // OpenCV sees the request.
    if (channels < 1 || channels > OPENCV_CORE_MAX_CHANNELS) {
        return invalid_argument("channels must be in the range 1 .. 512");
    }

    int opencv_depth = 0;
    if (!to_opencv_depth(depth, opencv_depth)) {
        return invalid_argument("depth is not a supported depth identifier");
    }

    try {
        const int type = CV_MAKETYPE(opencv_depth, channels);
        *out_mat = new opencv_core_mat_handle(
            cv::Mat(static_cast<int>(rows), static_cast<int>(columns), type));
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_create_nd(int32_t ndims, const int32_t *sizes, int32_t depth,
                          int32_t channels,
                          opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    if (ndims < 0) {
        return invalid_argument("dimension count must not be negative");
    }

    // ABI safety: OpenCV stores N-D extents in a 32-slot dimension array and
    // indexes the caller sizes pointer for 0 .. ndims-1. A larger ndims
    // would overflow that storage or read past the supplied sizes buffer.
    if (ndims > maximum_mat_dimensions) {
        return invalid_argument(
            "dimension count exceeds OpenCV's 32-dimension limit");
    }

    // ABI safety: compatibility guard. OpenCV 5.0 stores the new shape and
    // steps in fixed MatShape::MAX_DIMS (10) slot arrays, smaller than the
    // historic 32-slot domain. Keep larger counts away from native shape
    // construction instead of relying on OpenCV to reject them.
    if (ndims > native_maximum_mat_dimensions) {
        return invalid_argument(
            "N-D Mat dimension count exceeds this OpenCV version's native"
            " Mat limit");
    }

    if (ndims > 0 && sizes == nullptr) {
        return invalid_argument("sizes must not be null when ndims is positive");
    }

    // ABI safety: CV_MAKETYPE encodes (channels-1) into a bit field. Values
    // outside 1 .. CV_CN_MAX produce a wrapped or truncated type before
    // OpenCV sees the request.
    if (channels < 1 || channels > OPENCV_CORE_MAX_CHANNELS) {
        return invalid_argument("channels must be in the range 1 .. 512");
    }

    int opencv_depth = 0;
    if (!to_opencv_depth(depth, opencv_depth)) {
        return invalid_argument("depth is not a supported depth identifier");
    }

    int opencv_sizes[maximum_mat_dimensions];
    for (int32_t index = 0; index < ndims; ++index) {
        // ABI safety: OpenCV's N-D constructor takes const int* sizes and
        // uses them for allocation arithmetic. A negative extent is not a
        // valid size and would produce undefined allocation behavior.
        if (sizes[index] < 0) {
            return invalid_argument("dimension extents must not be negative");
        }
        opencv_sizes[index] = static_cast<int>(sizes[index]);
    }

    try {
        if (ndims == 0) {
            *out_mat = new opencv_core_mat_handle();
        } else {
            const int type = CV_MAKETYPE(opencv_depth, channels);
            *out_mat = new opencv_core_mat_handle(
                cv::Mat(static_cast<int>(ndims), opencv_sizes, type));
        }
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_create_external_2d(int32_t rows, int32_t columns,
                                   int32_t depth, int32_t channels,
                                   void *data, uint64_t byte_count,
                                   opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    if (rows < 1 || columns < 1) {
        return invalid_argument(
            "external Mat view rows and columns must be positive");
    }

    // ABI safety: CV_MAKETYPE encodes (channels-1) into a bit field. Values
    // outside 1 .. CV_CN_MAX produce a wrapped or truncated type before
    // OpenCV sees the request.
    if (channels < 1 || channels > OPENCV_CORE_MAX_CHANNELS) {
        return invalid_argument("channels must be in the range 1 .. 512");
    }

    int opencv_depth = 0;
    if (!to_opencv_depth(depth, opencv_depth)) {
        return invalid_argument("depth is not a supported depth identifier");
    }

    if (data == nullptr) {
        return invalid_argument("external Mat view data must not be null");
    }

    const size_t scalar_alignment = CV_ELEM_SIZE1(opencv_depth);
    if (scalar_alignment == 0 ||
        (reinterpret_cast<uintptr_t>(data) % scalar_alignment) != 0) {
        return invalid_argument(
            "external Mat view data is not aligned for the selected depth");
    }

    try {
        const int type = CV_MAKETYPE(opencv_depth, channels);
        const size_t element_size = CV_ELEM_SIZE(type);
        size_t expected_bytes = 0;
        if (!checked_size_mul(static_cast<size_t>(rows),
                              static_cast<size_t>(columns),
                              &expected_bytes) ||
            !checked_size_mul(expected_bytes, element_size, &expected_bytes)) {
            return invalid_argument(
                "external Mat view byte count exceeds the native size range");
        }

        if (byte_count != static_cast<uint64_t>(expected_bytes)) {
            return invalid_argument(
                "external Mat view byte count must equal"
                " rows * columns * elemSize()");
        }

        std::unique_ptr<opencv_core_mat_handle> handle(
            new opencv_core_mat_handle(
                cv::Mat(static_cast<int>(rows), static_cast<int>(columns), type,
                        data, cv::Mat::AUTO_STEP)));
        handle->temporary_external_view = true;
        *out_mat = handle.release();
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status opencv_core_mat_create_external_2d_strided(
    int32_t rows, int32_t columns, int32_t depth, int32_t channels,
    void *data, uint64_t byte_count, uint64_t row_stride_bytes,
    opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    if (rows < 1 || columns < 1) {
        return invalid_argument(
            "external strided Mat view rows and columns must be positive");
    }

    // ABI safety: CV_MAKETYPE encodes (channels-1) into a bit field. Values
    // outside 1 .. CV_CN_MAX produce a wrapped or truncated type before
    // OpenCV sees the request.
    if (channels < 1 || channels > OPENCV_CORE_MAX_CHANNELS) {
        return invalid_argument("channels must be in the range 1 .. 512");
    }

    int opencv_depth = 0;
    if (!to_opencv_depth(depth, opencv_depth)) {
        return invalid_argument("depth is not a supported depth identifier");
    }

    try {
        const int type = CV_MAKETYPE(opencv_depth, channels);
        const size_t element_size = CV_ELEM_SIZE(type);
        const size_t scalar_size = CV_ELEM_SIZE1(opencv_depth);
        size_t logical_row_bytes = 0;
        if (!checked_size_mul(static_cast<size_t>(columns), element_size,
                              &logical_row_bytes)) {
            return invalid_argument(
                "external strided Mat view logical row exceeds native size range");
        }
        if (row_stride_bytes > std::numeric_limits<size_t>::max()) {
            return invalid_argument(
                "external strided Mat view row stride exceeds native size range");
        }
        const size_t row_stride = static_cast<size_t>(row_stride_bytes);
        if (row_stride < logical_row_bytes) {
            return invalid_argument(
                "external strided Mat view row stride is smaller than a logical row");
        }
        if (scalar_size == 0 || row_stride % scalar_size != 0) {
            return invalid_argument(
                "external strided Mat view row stride is incompatible with scalar size");
        }
        // ABI safety: OpenCV 4.10 Mat::Mat(rows, cols, type, data, step) sets
        // datalimit = datastart + step * rows before any logical-element
        // operation. Checking only through the last logical element leaves
        // the final-row padding outside the caller-declared capacity while
        // the header still spans it.
        size_t required_capacity_bytes = 0;
        if (!checked_size_mul(static_cast<size_t>(rows), row_stride,
                              &required_capacity_bytes)) {
            return invalid_argument(
                "external strided Mat view required capacity exceeds native size range");
        }
        uint64_t required_capacity_abi = 0;
        if (!size_to_abi(required_capacity_bytes, required_capacity_abi)) {
            return invalid_argument(
                "external strided Mat view required capacity exceeds C ABI range");
        }
        if (byte_count < required_capacity_abi) {
            return invalid_argument(
                "external strided Mat view backing storage is too short");
        }
        if (data == nullptr) {
            return invalid_argument("external strided Mat view data must not be null");
        }

        // ABI safety: OpenCV forms datastart + step * rows while constructing
        // the header. Reject an address-span wrap before that pointer
        // arithmetic can occur. This does not verify the real allocation;
        // raw callers must still report truthful capacity and live storage.
        const uintptr_t data_address = reinterpret_cast<uintptr_t>(data);
        if (required_capacity_bytes >
            std::numeric_limits<uintptr_t>::max() - data_address) {
            return invalid_argument(
                "external strided Mat view address extent exceeds native range");
        }

        const size_t scalar_alignment = CV_ELEM_SIZE1(opencv_depth);
        if (scalar_alignment == 0 ||
            (reinterpret_cast<uintptr_t>(data) % scalar_alignment) != 0) {
            return invalid_argument(
                "external strided Mat view data is not aligned for the selected depth");
        }

        std::unique_ptr<opencv_core_mat_handle> handle(
            new opencv_core_mat_handle(cv::Mat(
                static_cast<int>(rows), static_cast<int>(columns), type, data,
                row_stride)));
        handle->temporary_external_view = true;
        *out_mat = handle.release();
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_create_external_nd(int32_t ndims, const int32_t *sizes,
                                   int32_t depth, int32_t channels,
                                   void *data, uint64_t byte_count,
                                   opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    // ABI safety: ndims > 32 would overflow the shim's fixed extent array
    // and OpenCV's CV_MAX_DIM-sized header storage while the shim reads
    // sizes[0 .. ndims-1]. ndims < 2 has no stable packed-view geometry
    // across supported versions: a non-positive count gives no element
    // extent for the exact byte-count relation, and OpenCV 4.x promotes a
    // 1-D header to 2-D while 5.0 keeps it 1-D.
    if (ndims < 2 || ndims > maximum_mat_dimensions) {
        return invalid_argument(
            "external N-D Mat view dimension count must be in 2 .. 32");
    }

    // ABI safety: compatibility guard. OpenCV 5.0 stores the new shape and
    // steps in fixed MatShape::MAX_DIMS (10) slot arrays, smaller than the
    // historic 32-slot domain. Keep larger counts away from the native
    // external-data constructor instead of relying on OpenCV to reject them.
    if (ndims > native_maximum_mat_dimensions) {
        return invalid_argument(
            "external N-D Mat view dimension count exceeds this OpenCV"
            " version's native Mat limit");
    }

    if (sizes == nullptr) {
        return invalid_argument("external N-D Mat view sizes must not be null");
    }

    int opencv_sizes[maximum_mat_dimensions];
    for (int32_t index = 0; index < ndims; ++index) {
        // ABI safety: OpenCV finalizeHdr forms
        // dataend += (size[i] - 1) * step[i] over caller storage; a zero or
        // negative extent makes that pointer arithmetic leave the caller
        // buffer, and a negative extent also corrupts the unsigned
        // byte-count product computed below.
        if (sizes[index] < 1) {
            return invalid_argument(
                "external N-D Mat view extents must be positive");
        }
        opencv_sizes[index] = static_cast<int>(sizes[index]);
    }

    int opencv_depth = 0;
    if (!to_opencv_depth(depth, opencv_depth)) {
        return invalid_argument("depth is not a supported depth identifier");
    }

    // ABI safety: CV_MAKETYPE encodes (channels-1) into a bit field. Values
    // outside 1 .. CV_CN_MAX produce a wrapped or truncated type before
    // OpenCV sees the request.
    if (channels < 1 || channels > OPENCV_CORE_MAX_CHANNELS) {
        return invalid_argument("channels must be in the range 1 .. 512");
    }

    // ABI safety: every accepted shape has at least one element, so a null
    // base would publish a non-empty header over address zero.
    if (data == nullptr) {
        return invalid_argument("external N-D Mat view data must not be null");
    }

    const size_t scalar_alignment = CV_ELEM_SIZE1(opencv_depth);
    if (scalar_alignment == 0 ||
        (reinterpret_cast<uintptr_t>(data) % scalar_alignment) != 0) {
        return invalid_argument(
            "external N-D Mat view data is not aligned for the selected depth");
    }

    try {
        const int type = CV_MAKETYPE(opencv_depth, channels);
        size_t element_count = 1;
        for (int32_t index = 0; index < ndims; ++index) {
            if (!checked_size_mul(element_count,
                                  static_cast<size_t>(opencv_sizes[index]),
                                  &element_count)) {
                return invalid_argument(
                    "external N-D Mat view element count exceeds the native"
                    " size range");
            }
        }

        size_t expected_bytes = 0;
        if (!checked_size_mul(element_count,
                              static_cast<size_t>(CV_ELEM_SIZE(type)),
                              &expected_bytes)) {
            return invalid_argument(
                "external N-D Mat view byte count exceeds the native size"
                " range");
        }

        uint64_t expected_bytes_abi = 0;
        if (!size_to_abi(expected_bytes, expected_bytes_abi)) {
            return invalid_argument(
                "external N-D Mat view byte count exceeds the C ABI range");
        }

        if (byte_count != expected_bytes_abi) {
            return invalid_argument(
                "external N-D Mat view byte count must equal"
                " product(sizes) * elemSize()");
        }

        // ABI safety: OpenCV forms datalimit = datastart + size[0] * step[0],
        // which is data + expected_bytes for packed steps. Reject an
        // address-span wrap before that pointer arithmetic can occur. This
        // does not verify the real allocation; raw callers must still
        // report truthful capacity and live storage.
        const uintptr_t data_address = reinterpret_cast<uintptr_t>(data);
        if (expected_bytes >
            std::numeric_limits<uintptr_t>::max() - data_address) {
            return invalid_argument(
                "external N-D Mat view address extent exceeds native range");
        }

        // A null steps pointer selects OpenCV's automatically computed
        // packed continuous steps in 4.1 through 5.0.
        std::unique_ptr<opencv_core_mat_handle> handle(
            new opencv_core_mat_handle(cv::Mat(static_cast<int>(ndims),
                                               opencv_sizes, type, data,
                                               nullptr)));
        handle->temporary_external_view = true;
        *out_mat = handle.release();
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status opencv_core_mat_create_external_nd_strided(
    int32_t ndims, const int32_t *sizes, const uint64_t *element_strides,
    int32_t depth, int32_t channels, void *data, uint64_t byte_count,
    opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    // ABI safety: ndims > 32 would overflow the shim's fixed extent and step
    // arrays while the shim reads sizes/element_strides[0 .. ndims-1].
    // ndims < 2 has no stable geometry across supported versions: OpenCV 4.x
    // promotes a 1-D header to 2-D while 5.0 keeps it 1-D.
    if (ndims < 2 || ndims > maximum_mat_dimensions) {
        return invalid_argument(
            "external strided N-D Mat view dimension count must be in 2 .. 32");
    }

    // ABI safety: compatibility guard. OpenCV 5.0 stores the new shape and
    // steps in fixed MatShape::MAX_DIMS (10) slot arrays, smaller than the
    // historic 32-slot domain. Keep larger counts away from the native
    // external-data constructor instead of relying on OpenCV to reject them.
    if (ndims > native_maximum_mat_dimensions) {
        return invalid_argument(
            "external strided N-D Mat view dimension count exceeds this"
            " OpenCV version's native Mat limit");
    }

    if (sizes == nullptr) {
        return invalid_argument(
            "external strided N-D Mat view sizes must not be null");
    }

    if (element_strides == nullptr) {
        return invalid_argument(
            "external strided N-D Mat view strides must not be null");
    }

    int opencv_sizes[maximum_mat_dimensions];
    for (int32_t index = 0; index < ndims; ++index) {
        // ABI safety: OpenCV finalizeHdr forms
        // dataend += (size[i] - 1) * step[i] over caller storage; a zero or
        // negative extent makes that pointer arithmetic leave the caller
        // buffer, and a negative extent also corrupts the unsigned capacity
        // products computed below.
        if (sizes[index] < 1) {
            return invalid_argument(
                "external strided N-D Mat view extents must be positive");
        }
        opencv_sizes[index] = static_cast<int>(sizes[index]);
    }

    int opencv_depth = 0;
    if (!to_opencv_depth(depth, opencv_depth)) {
        return invalid_argument("depth is not a supported depth identifier");
    }

    // ABI safety: CV_MAKETYPE encodes (channels-1) into a bit field. Values
    // outside 1 .. CV_CN_MAX produce a wrapped or truncated type before
    // OpenCV sees the request.
    if (channels < 1 || channels > OPENCV_CORE_MAX_CHANNELS) {
        return invalid_argument("channels must be in the range 1 .. 512");
    }

    for (int32_t index = 0; index < ndims; ++index) {
        // ABI safety: a zero stride aliases distinct logical elements onto
        // the same caller storage and, for the outer dimension, makes
        // datalimit = datastart + size[0] * step[0] precede the logical data.
        if (element_strides[index] == 0) {
            return invalid_argument(
                "external strided N-D Mat view strides must be positive");
        }
    }

    // ABI safety: OpenCV 4.1 through 5.0 always install elemSize() as the
    // final native step, whatever the caller supplies. A final stride other
    // than one element would make the shim's capacity and logical-end
    // arithmetic describe a different layout than the header addresses.
    if (element_strides[ndims - 1] != 1) {
        return invalid_argument(
            "external strided N-D Mat view final stride must be 1");
    }

    // ABI safety: OpenCV does not check that steps nest (4.1 through 5.0;
    // 5.0 has that assertion commented out). A stride smaller than its
    // complete inner block overlaps distinct logical elements and lets the
    // final logical element fall outside datalimit = size[0] * step[0].
    for (int32_t index = 0; index + 1 < ndims; ++index) {
        const uint64_t inner_extent =
            static_cast<uint64_t>(opencv_sizes[index + 1]);
        const uint64_t inner_stride = element_strides[index + 1];
        if (inner_stride >
            std::numeric_limits<uint64_t>::max() / inner_extent) {
            return invalid_argument(
                "external strided N-D Mat view nested stride exceeds the C"
                " ABI range");
        }
        if (element_strides[index] < inner_stride * inner_extent) {
            return invalid_argument(
                "external strided N-D Mat view stride is smaller than its"
                " nested inner block");
        }
    }

    try {
        const int type = CV_MAKETYPE(opencv_depth, channels);
        const size_t element_size = CV_ELEM_SIZE(type);

        // Full ndims-entry native step array. OpenCV documents the steps
        // argument as ndims-1 entries, but OpenCV 4.1 setSize() evaluates
        // _steps[i] % esz1 for i == ndims-1 before substituting elemSize()
        // (4.6/4.10/5.0 guard that read), so a short array would be read one
        // element past its end on 4.1. The final entry is set to elemSize().
        // Every entry is a whole number of elements, hence a multiple of
        // esz1 as setSize() requires.
        size_t opencv_steps[maximum_mat_dimensions];
        for (int32_t index = 0; index < ndims; ++index) {
            if (element_strides[index] > std::numeric_limits<size_t>::max()) {
                return invalid_argument(
                    "external strided N-D Mat view stride exceeds the native"
                    " size range");
            }
            if (!checked_size_mul(static_cast<size_t>(element_strides[index]),
                                  element_size, &opencv_steps[index])) {
                return invalid_argument(
                    "external strided N-D Mat view byte stride exceeds the"
                    " native size range");
            }
        }
        opencv_steps[ndims - 1] = element_size;

        // ABI safety: OpenCV finalizeHdr sets
        // datalimit = datastart + size[0] * step[0], so the complete outer
        // stride (including padding after the final logical outer block) is
        // part of the native header extent and must be caller capacity.
        size_t required_capacity_elements = 0;
        size_t required_capacity_bytes = 0;
        if (!checked_size_mul(static_cast<size_t>(opencv_sizes[0]),
                              static_cast<size_t>(element_strides[0]),
                              &required_capacity_elements) ||
            !checked_size_mul(required_capacity_elements, element_size,
                              &required_capacity_bytes)) {
            return invalid_argument(
                "external strided N-D Mat view required capacity exceeds the"
                " native size range");
        }

        // ABI safety: finalizeHdr also forms dataend from
        // (size[i] - 1) * step[i]. Confirm with checked arithmetic that the
        // final logical element lies within the declared header extent.
        size_t logical_end_elements = 1;
        for (int32_t index = 0; index < ndims; ++index) {
            size_t term = 0;
            if (!checked_size_mul(
                    static_cast<size_t>(opencv_sizes[index] - 1),
                    static_cast<size_t>(element_strides[index]), &term) ||
                !checked_size_add(logical_end_elements, term,
                                  &logical_end_elements)) {
                return invalid_argument(
                    "external strided N-D Mat view logical extent exceeds the"
                    " native size range");
            }
        }
        if (logical_end_elements > required_capacity_elements) {
            return invalid_argument(
                "external strided N-D Mat view logical extent exceeds its"
                " outer stride");
        }

        uint64_t required_capacity_abi = 0;
        if (!size_to_abi(required_capacity_bytes, required_capacity_abi)) {
            return invalid_argument(
                "external strided N-D Mat view required capacity exceeds the"
                " C ABI range");
        }
        if (byte_count < required_capacity_abi) {
            return invalid_argument(
                "external strided N-D Mat view backing storage is too short");
        }

        // ABI safety: every accepted shape has at least one element, so a
        // null base would publish a non-empty header over address zero.
        if (data == nullptr) {
            return invalid_argument(
                "external strided N-D Mat view data must not be null");
        }

        const size_t scalar_alignment = CV_ELEM_SIZE1(opencv_depth);
        if (scalar_alignment == 0 ||
            (reinterpret_cast<uintptr_t>(data) % scalar_alignment) != 0) {
            return invalid_argument(
                "external strided N-D Mat view data is not aligned for the"
                " selected depth");
        }

        // ABI safety: OpenCV forms datalimit = data + size[0] * step[0].
        // Reject an address-span wrap of that complete outer extent (not
        // merely the last logical element) before the pointer arithmetic
        // occurs. This does not verify the real allocation; raw callers must
        // still report truthful capacity and live storage.
        const uintptr_t data_address = reinterpret_cast<uintptr_t>(data);
        if (required_capacity_bytes >
            std::numeric_limits<uintptr_t>::max() - data_address) {
            return invalid_argument(
                "external strided N-D Mat view address extent exceeds native"
                " range");
        }

        std::unique_ptr<opencv_core_mat_handle> handle(
            new opencv_core_mat_handle(cv::Mat(static_cast<int>(ndims),
                                               opencv_sizes, type, data,
                                               opencv_steps)));
        handle->temporary_external_view = true;
        *out_mat = handle.release();
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_copy(const opencv_core_mat_handle *source,
                     opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    if (source == nullptr) {
        return invalid_argument("source Mat handle must not be null");
    }

    if (reject_temporary_external_view(source) != OPENCV_CORE_OK) {
        return OPENCV_CORE_ERROR_INVALID_ARGUMENT;
    }

    try {
        *out_mat = new opencv_core_mat_handle(source->value);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status opencv_core_mat_acquire_borrow_lease(
    const opencv_core_mat_handle *source, opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    if (source == nullptr) {
        return invalid_argument("source Mat handle must not be null");
    }

    try {
        std::unique_ptr<opencv_core_mat_handle> lease(
            new opencv_core_mat_handle(source->value));
        // Lifetime safety: a selected N-D view header has no UMatData of its
        // own; its storage is retained only by storage_guard. The lease must
        // retain that same allocation so rebinding or finalizing the view
        // header during a nested borrow cannot release the borrowed storage.
        lease->storage_guard = source->storage_guard;
        lease->temporary_external_view = source->temporary_external_view;
        *out_mat = lease.release();
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status opencv_core_mat_resolve_input(
    const opencv_core_mat_handle *source, void **out_native_mat) {
    clear_error();

    if (out_native_mat == nullptr) {
        return invalid_argument("out_native_mat must not be null");
    }
    *out_native_mat = nullptr;
    if (source == nullptr) {
        return invalid_argument("source Mat handle must not be null");
    }

    try {
        *out_native_mat = const_cast<cv::Mat *>(&source->value);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status opencv_core_mat_resolve_output(
    opencv_core_mat_handle *destination, void **out_native_mat) {
    clear_error();

    if (out_native_mat == nullptr) {
        return invalid_argument("out_native_mat must not be null");
    }
    *out_native_mat = nullptr;
    if (destination == nullptr) {
        return invalid_argument("destination Mat handle must not be null");
    }
    // ABI safety: rebinding an external-view header would leave the temporary
    // Ada view detached from caller-owned storage, defeating its no-escape
    // lifetime contract before the callback returns.
    if (destination->temporary_external_view) {
        return invalid_argument(
            "temporary external-buffer Mat views cannot be output Mat handles");
    }

    try {
        *out_native_mat = &destination->value;
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status opencv_core_umat_resolve_input(
    const opencv_core_umat_handle *source, void **out_native_umat) {
    clear_error();
    if (out_native_umat == nullptr) {
        return invalid_argument("out_native_umat must not be null");
    }
    *out_native_umat = nullptr;
    if (source == nullptr) {
        return invalid_argument("source UMat handle must not be null");
    }
    try {
        *out_native_umat = const_cast<cv::UMat *>(&source->value);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status opencv_core_umat_resolve_output(
    opencv_core_umat_handle *destination, void **out_native_umat) {
    clear_error();
    if (out_native_umat == nullptr) {
        return invalid_argument("out_native_umat must not be null");
    }
    *out_native_umat = nullptr;
    if (destination == nullptr) {
        return invalid_argument("destination UMat handle must not be null");
    }
    try {
        *out_native_umat = &destination->value;
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status opencv_core_sparse_resolve_input(
    const opencv_core_sparse_mat_handle *source, void **out_native_sparse_mat) {
    clear_error();

    if (out_native_sparse_mat == nullptr) {
        return invalid_argument("out_native_sparse_mat must not be null");
    }
    *out_native_sparse_mat = nullptr;
    if (source == nullptr) {
        return invalid_argument("source SparseMat handle must not be null");
    }

    try {
        *out_native_sparse_mat = const_cast<cv::SparseMat *>(&source->value);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status opencv_core_sparse_resolve_output(
    opencv_core_sparse_mat_handle *destination, void **out_native_sparse_mat) {
    clear_error();

    if (out_native_sparse_mat == nullptr) {
        return invalid_argument("out_native_sparse_mat must not be null");
    }
    *out_native_sparse_mat = nullptr;
    if (destination == nullptr) {
        return invalid_argument("destination SparseMat handle must not be null");
    }

    try {
        *out_native_sparse_mat = &destination->value;
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_clone(const opencv_core_mat_handle *source,
                      opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    if (source == nullptr) {
        return invalid_argument("source Mat handle must not be null");
    }

    try {
        *out_mat = new opencv_core_mat_handle(source->value.clone());
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_kmeans(const opencv_core_mat_handle *samples,
                       int32_t cluster_count, int32_t maximum_iterations,
                       double epsilon, int32_t attempts,
                       int32_t initialization,
                       opencv_core_mat_handle **out_labels,
                       opencv_core_mat_handle **out_centers,
                       double *out_compactness) {
    clear_error();

    if (out_labels != nullptr) {
        *out_labels = nullptr;
    }
    if (out_centers != nullptr) {
        *out_centers = nullptr;
    }
    if (out_compactness != nullptr) {
        *out_compactness = 0.0;
    }

    if (out_labels == nullptr || out_centers == nullptr ||
        out_compactness == nullptr) {
        return invalid_argument("kmeans output pointers must not be null");
    }
    if (out_labels == out_centers) {
        return invalid_argument("kmeans output handle pointers must be distinct");
    }

    if (samples == nullptr) {
        return invalid_argument("kmeans samples handle must not be null");
    }

    int flags;
    switch (initialization) {
    case 0:
        flags = cv::KMEANS_RANDOM_CENTERS;
        break;
    case 1:
        flags = cv::KMEANS_PP_CENTERS;
        break;
    default:
        return invalid_argument("invalid kmeans initialization");
    }

    const cv::Mat &source = samples->value;
    const int32_t maximum_int = std::numeric_limits<int32_t>::max();
    const int32_t sample_count = source.rows == 1 ? source.cols : source.rows;
    const int32_t base_dimensions = source.rows == 1 ? 1 : source.cols;
    const int32_t channel_count = source.channels();

    // ABI safety: OpenCV 4.10 computes base_dimensions * channels() as a
    // signed int before constructing its data view.
    if (base_dimensions > 0 && channel_count > maximum_int / base_dimensions) {
        return invalid_argument("kmeans feature dimension exceeds signed int range");
    }
    const int32_t dimensions = base_dimensions * channel_count;

    // ABI safety: kmeans.cpp passes K and dims to cv::Mat constructors for
    // centers and temporary Mats. Their allocation arithmetic is internal to
    // cv::Mat, but this bound keeps the scalar extent representable in the
    // signed-int domain used by this OpenCV 4.10 call path.
    if (dimensions > 0 && cluster_count > maximum_int / dimensions) {
        return invalid_argument("kmeans center scalar count exceeds signed int range");
    }
    // ABI safety: OpenCV 4.10 evaluates dims * N for parallel granularity.
    if (sample_count > 0 && dimensions > maximum_int / sample_count) {
        return invalid_argument("kmeans sample scalar count exceeds signed int range");
    }
    // ABI safety: OpenCV 4.10 evaluates dims * N * K as signed int for
    // assignment parallel granularity.
    if (sample_count > 0 && cluster_count > 0 &&
        dimensions > maximum_int / sample_count / cluster_count) {
        return invalid_argument("kmeans assignment work exceeds signed int range");
    }
    // ABI safety: k-means++ allocates AutoBuffer<float>(N * 3) after signed
    // multiplication. Random-center initialization does not execute this path.
    if (initialization == 1 && sample_count > maximum_int / 3) {
        return invalid_argument("kmeans++ distance buffer exceeds signed int range");
    }

    try {
        cv::Mat labels;
        cv::Mat centers;
        const double compactness = cv::kmeans(
            source, cluster_count, labels,
            cv::TermCriteria(cv::TermCriteria::COUNT | cv::TermCriteria::EPS,
                             maximum_iterations, epsilon),
            attempts, flags, centers);

        std::unique_ptr<opencv_core_mat_handle> labels_handle(
            new opencv_core_mat_handle(labels));
        std::unique_ptr<opencv_core_mat_handle> centers_handle(
            new opencv_core_mat_handle(centers));
        *out_labels = labels_handle.release();
        *out_centers = centers_handle.release();
        *out_compactness = compactness;
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status opencv_core_mat_kmeans_with_initial_labels(
    const opencv_core_mat_handle *samples,
    const opencv_core_mat_handle *initial_labels, int32_t cluster_count,
    int32_t maximum_iterations, double epsilon, int32_t attempts,
    int32_t subsequent_initialization, opencv_core_mat_handle **out_labels,
    opencv_core_mat_handle **out_centers, double *out_compactness) {
    clear_error();

    if (out_labels != nullptr) {
        *out_labels = nullptr;
    }
    if (out_centers != nullptr) {
        *out_centers = nullptr;
    }
    if (out_compactness != nullptr) {
        *out_compactness = 0.0;
    }

    if (out_labels == nullptr || out_centers == nullptr ||
        out_compactness == nullptr) {
        return invalid_argument("kmeans output pointers must not be null");
    }
    if (out_labels == out_centers) {
        return invalid_argument("kmeans output handle pointers must be distinct");
    }
    if (samples == nullptr || initial_labels == nullptr) {
        return invalid_argument("kmeans Mat handles must not be null");
    }

    int flags;
    switch (subsequent_initialization) {
    case 0:
        flags = cv::KMEANS_RANDOM_CENTERS;
        break;
    case 1:
        flags = cv::KMEANS_PP_CENTERS;
        break;
    default:
        return invalid_argument("invalid kmeans subsequent initialization");
    }

    const cv::Mat &source = samples->value;
    const cv::Mat &source_labels = initial_labels->value;
    const int32_t maximum_int = std::numeric_limits<int32_t>::max();
    const int32_t sample_count = source.rows == 1 ? source.cols : source.rows;
    const int32_t base_dimensions = source.rows == 1 ? 1 : source.cols;
    const int32_t channel_count = source.channels();

    // ABI safety: OpenCV 4.10 computes base_dimensions * channels() as a
    // signed int before constructing its data view.
    if (base_dimensions > 0 && channel_count > maximum_int / base_dimensions) {
        return invalid_argument("kmeans feature dimension exceeds signed int range");
    }
    const int32_t dimensions = base_dimensions * channel_count;

    // ABI safety: kmeans.cpp passes K and dims to cv::Mat constructors for
    // centers and temporary Mats. Their allocation arithmetic is internal to
    // cv::Mat, but this bound keeps the scalar extent representable in the
    // signed-int domain used by this OpenCV 4.10 call path.
    if (dimensions > 0 && cluster_count > maximum_int / dimensions) {
        return invalid_argument("kmeans center scalar count exceeds signed int range");
    }
    // ABI safety: OpenCV 4.10 evaluates dims * N for parallel granularity.
    if (sample_count > 0 && dimensions > maximum_int / sample_count) {
        return invalid_argument("kmeans sample scalar count exceeds signed int range");
    }
    // ABI safety: OpenCV 4.10 evaluates dims * N * K as signed int for
    // assignment parallel granularity.
    if (sample_count > 0 && cluster_count > 0 &&
        dimensions > maximum_int / sample_count / cluster_count) {
        return invalid_argument("kmeans assignment work exceeds signed int range");
    }
    // ABI safety: OpenCV 4.10's k-means++ uses AutoBuffer<float>(N * 3)
    // after signed multiplication. Its first initial-label attempt does not
    // execute that path; K = 1 forces attempts to one before the loop.
    if (subsequent_initialization == 1 && attempts > 1 && cluster_count != 1 &&
        sample_count > maximum_int / 3) {
        return invalid_argument("kmeans++ distance buffer exceeds signed int range");
    }

    try {
        // ABI safety: cv::Mat::reshape would otherwise reinterpret arbitrary
        // multi-channel scalar storage as labels before cv::kmeans validates it.
        if (source_labels.type() != CV_32SC1 ||
            (source_labels.rows != 1 && source_labels.cols != 1) ||
            source_labels.total() != static_cast<size_t>(sample_count)) {
            return invalid_argument(
                "kmeans initial labels must be an Int32 C1 row or column vector"
                " with one label per sample");
        }

        cv::Mat labels = source_labels.clone().reshape(1, sample_count);
        cv::Mat centers;
        const double compactness = cv::kmeans(
            source, cluster_count, labels,
            cv::TermCriteria(cv::TermCriteria::COUNT | cv::TermCriteria::EPS,
                             maximum_iterations, epsilon),
            attempts, cv::KMEANS_USE_INITIAL_LABELS | flags, centers);

        std::unique_ptr<opencv_core_mat_handle> labels_handle(
            new opencv_core_mat_handle(labels));
        std::unique_ptr<opencv_core_mat_handle> centers_handle(
            new opencv_core_mat_handle(centers));
        *out_labels = labels_handle.release();
        *out_centers = centers_handle.release();
        *out_compactness = compactness;
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_batch_distance(const opencv_core_mat_handle *queries,
                               const opencv_core_mat_handle *candidates,
                               int32_t neighbor_count, int32_t kind,
                               opencv_core_mat_handle **out_distances,
                               opencv_core_mat_handle **out_indices) {
    clear_error();

    if (out_distances != nullptr) {
        *out_distances = nullptr;
    }
    if (out_indices != nullptr) {
        *out_indices = nullptr;
    }
    if (out_distances == nullptr || out_indices == nullptr) {
        return invalid_argument("batch distance output pointers must not be null");
    }
    if (out_distances == out_indices) {
        return invalid_argument("batch distance output pointers must be distinct");
    }
    if (queries == nullptr || candidates == nullptr) {
        return invalid_argument("batch distance Mat handles must not be null");
    }

    int norm_type;
    switch (kind) {
    case 0:
        norm_type = cv::NORM_L1;
        break;
    case 1:
        norm_type = cv::NORM_L2;
        break;
    case 2:
        norm_type = cv::NORM_L2SQR;
        break;
    case 3:
        norm_type = cv::NORM_HAMMING;
        break;
    case 4:
        norm_type = cv::NORM_HAMMING2;
        break;
    default:
        return invalid_argument("invalid batch distance kind");
    }

    const cv::Mat &query_mat = queries->value;
    const cv::Mat &candidate_mat = candidates->value;
    // ABI safety: OpenCV 4.10 indexes distptr[K - 1] and allocates an
    // AutoBuffer<int> using candidate rows for every query row.
    if (neighbor_count <= 0 || candidate_mat.rows <= 0 ||
        neighbor_count > candidate_mat.rows) {
        return invalid_argument("invalid batch distance neighbor count");
    }

    try {
        cv::Mat distances;
        cv::Mat indices;
        cv::batchDistance(query_mat, candidate_mat, distances, -1, indices,
                          norm_type, neighbor_count, cv::noArray(), 0, false);

        std::unique_ptr<opencv_core_mat_handle> distances_handle(
            new opencv_core_mat_handle(distances));
        std::unique_ptr<opencv_core_mat_handle> indices_handle(
            new opencv_core_mat_handle(indices));
        *out_distances = distances_handle.release();
        *out_indices = indices_handle.release();
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_transpose(const opencv_core_mat_handle *source,
                          opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    if (source == nullptr) {
        return invalid_argument("source Mat handle must not be null");
    }

    try {
        cv::Mat transposed;
        cv::transpose(source->value, transposed);
        *out_mat = new opencv_core_mat_handle(transposed);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_flip(const opencv_core_mat_handle *source, int32_t flip_kind,
                     opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    if (source == nullptr) {
        return invalid_argument("source Mat handle must not be null");
    }

    if (flip_kind != OPENCV_CORE_FLIP_VERTICAL &&
        flip_kind != OPENCV_CORE_FLIP_HORIZONTAL &&
        flip_kind != OPENCV_CORE_FLIP_BOTH_AXES) {
        return invalid_argument("flip kind is not supported");
    }

    try {
        cv::Mat flipped;
        cv::flip(source->value, flipped, flip_kind);
        *out_mat = new opencv_core_mat_handle(flipped);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_sort(const opencv_core_mat_handle *source, uint8_t axis,
                     uint8_t descending, opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    if (source == nullptr) {
        return invalid_argument("source Mat handle must not be null");
    }

    if (axis != 0 && axis != 1) {
        return invalid_argument("sort axis must be 0 or 1");
    }

    if (descending != 0 && descending != 1) {
        return invalid_argument("descending must be 0 or 1");
    }

    try {
        // OpenCV compatibility: OpenCV 5 cv::sort uses createSameSize, which
        // can construct a 0-D scalar destination for a default-constructed
        // source (dims == 0) rather than preserving default-empty metadata.
        // After Ada type validation and ABI flag checks, a default-empty
        // source produces an independently owned default-empty result. Typed
        // 0x0 Mats keep the native path.
        if (is_default_empty_mat(source->value)) {
            return make_empty_like(source->value, out_mat);
        }

        int flags = (axis == 0 ? cv::SORT_EVERY_ROW : cv::SORT_EVERY_COLUMN) |
                    (descending == 0 ? cv::SORT_ASCENDING : cv::SORT_DESCENDING);
        cv::Mat sorted;
        cv::sort(source->value, sorted, flags);
        *out_mat = new opencv_core_mat_handle(sorted);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_sort_indices(const opencv_core_mat_handle *source, uint8_t axis,
                             uint8_t descending,
                             opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    if (source == nullptr) {
        return invalid_argument("source Mat handle must not be null");
    }

    if (axis != 0 && axis != 1) {
        return invalid_argument("sort axis must be 0 or 1");
    }

    if (descending != 0 && descending != 1) {
        return invalid_argument("descending must be 0 or 1");
    }

    // OpenCV compatibility: OpenCV 5 sortIdx accepts a default-constructed
    // 0-D source and produces a result. The established binding contract
    // continues to reject a default empty Mat.
    if (is_default_empty_mat(source->value)) {
        return invalid_argument(
            "Sort_Indices does not accept a default empty Mat");
    }

    try {
        int flags = (axis == 0 ? cv::SORT_EVERY_ROW : cv::SORT_EVERY_COLUMN) |
                    (descending == 0 ? cv::SORT_ASCENDING : cv::SORT_DESCENDING);
        cv::Mat indices;
        cv::sortIdx(source->value, indices, flags);
        *out_mat = new opencv_core_mat_handle(indices);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status opencv_core_border_interpolate(int32_t position,
                                                   int32_t length,
                                                   int32_t border_kind,
                                                   int32_t *out_index) {
    clear_error();

    if (out_index == nullptr) {
        return invalid_argument("out_index must not be null");
    }

    *out_index = -1;

    if (length <= 0) {
        return invalid_argument("length must be positive");
    }

    int opencv_border_kind = 0;
    if (!to_opencv_border_kind(border_kind, opencv_border_kind)) {
        return invalid_argument("border kind is not supported");
    }

    const opencv_core_status arithmetic_status =
        validate_border_interpolate_arithmetic(position, length, border_kind);
    if (arithmetic_status != OPENCV_CORE_OK) {
        return arithmetic_status;
    }

    try {
        *out_index = cv::borderInterpolate(position, length, opencv_border_kind);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_copy_make_border(const opencv_core_mat_handle *source,
                                 int32_t top, int32_t bottom, int32_t left,
                                 int32_t right, int32_t border_kind,
                                 const opencv_core_scalar *value,
                                 uint8_t isolated,
                                 opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    if (source == nullptr || value == nullptr) {
        return invalid_argument("source Mat handle and border value must not be null");
    }

    if (isolated != 0 && isolated != 1) {
        return invalid_argument("isolated must be 0 or 1");
    }

    int opencv_border_kind = 0;
    if (!to_opencv_border_kind(border_kind, opencv_border_kind)) {
        return invalid_argument("border kind is not supported");
    }

    if (isolated != 0) {
        opencv_border_kind |= cv::BORDER_ISOLATED;
    }

    try {
        // ABI safety: OpenCV forms destination dimensions using signed int
        // additions before allocation. Reject combinations exceeding INT_MAX.
        if (top >= 0 && bottom >= 0 &&
            (int32_sum_exceeds_max(top, bottom) ||
             int32_sum_exceeds_max(source->value.rows, top + bottom))) {
            return invalid_argument(
                "bordered row count would exceed the signed 32-bit range");
        }
        if (left >= 0 && right >= 0 &&
            (int32_sum_exceeds_max(left, right) ||
             int32_sum_exceeds_max(source->value.cols, left + right))) {
            return invalid_argument(
                "bordered column count would exceed the signed 32-bit range");
        }
        cv::Mat bordered;
#if CV_VERSION_MAJOR > 5 || (CV_VERSION_MAJOR == 5 && CV_VERSION_MINOR >= 1)
        // OpenCV compatibility: OpenCV 5.1 copyMakeBorder asserts
        // !_src.empty() (copy.cpp). OpenCV 4.1-5.0 returned an empty 0x0
        // result of the source type for an empty source with all borders
        // zero, which the Ada contract documents. Reproduce exactly that
        // result; nonzero borders on an empty source keep native behavior.
        if (source->value.empty() && source->value.dims <= 2 && top == 0 &&
            bottom == 0 && left == 0 && right == 0) {
            *out_mat =
                new opencv_core_mat_handle(cv::Mat(0, 0, source->value.type()));
            return OPENCV_CORE_OK;
        }
#endif
        cv::copyMakeBorder(source->value, bordered, top, bottom, left, right,
                           opencv_border_kind, to_opencv_scalar(*value));
        *out_mat = new opencv_core_mat_handle(bordered);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_rotate(const opencv_core_mat_handle *source, int32_t rotation_kind,
                       opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    if (source == nullptr) {
        return invalid_argument("source Mat handle must not be null");
    }

    int rotate_code;
    switch (rotation_kind) {
    case OPENCV_CORE_ROTATE_90_CLOCKWISE:
        rotate_code = cv::ROTATE_90_CLOCKWISE;
        break;
    case OPENCV_CORE_ROTATE_180:
        rotate_code = cv::ROTATE_180;
        break;
    case OPENCV_CORE_ROTATE_90_COUNTERCLOCKWISE:
        rotate_code = cv::ROTATE_90_COUNTERCLOCKWISE;
        break;
    default:
        return invalid_argument("rotation kind is not supported");
    }

    try {
        cv::Mat rotated;
        cv::rotate(source->value, rotated, rotate_code);
        *out_mat = new opencv_core_mat_handle(rotated);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_repeat(const opencv_core_mat_handle *source,
                       int32_t row_repetitions, int32_t column_repetitions,
                       opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    if (source == nullptr) {
        return invalid_argument("source Mat handle must not be null");
    }

    try {
        // ABI safety: OpenCV computes repeated dimensions using signed int
        // multiplication before destination creation. Reject values whose
        // products would exceed INT_MAX and otherwise risk signed overflow.
        if (int32_product_exceeds_max(source->value.rows, row_repetitions) ||
            int32_product_exceeds_max(source->value.cols,
                                      column_repetitions)) {
            return invalid_argument(
                "repeated dimensions would exceed the signed 32-bit range");
        }
        cv::Mat repeated;
        cv::repeat(source->value, row_repetitions, column_repetitions, repeated);
        *out_mat = new opencv_core_mat_handle(repeated);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_reduce(const opencv_core_mat_handle *source, int32_t axis,
                       int32_t reduction_kind, int32_t output_depth,
                       opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }
    *out_mat = nullptr;

    if (source == nullptr) {
        return invalid_argument("source Mat handle must not be null");
    }

    int opencv_axis;
    switch (axis) {
    case OPENCV_CORE_REDUCE_ACROSS_ROWS:
        opencv_axis = 0;
        break;
    case OPENCV_CORE_REDUCE_ACROSS_COLUMNS:
        opencv_axis = 1;
        break;
    default:
        return invalid_argument("reduction axis is not supported");
    }

    int opencv_kind;
    switch (reduction_kind) {
    case OPENCV_CORE_REDUCE_SUM:
        opencv_kind = cv::REDUCE_SUM;
        break;
    case OPENCV_CORE_REDUCE_AVERAGE:
        opencv_kind = cv::REDUCE_AVG;
        break;
    case OPENCV_CORE_REDUCE_MAXIMUM:
        opencv_kind = cv::REDUCE_MAX;
        break;
    case OPENCV_CORE_REDUCE_MINIMUM:
        opencv_kind = cv::REDUCE_MIN;
        break;
    case OPENCV_CORE_REDUCE_SUM_OF_SQUARES:
#if CV_VERSION_MAJOR > 4 || (CV_VERSION_MAJOR == 4 && CV_VERSION_MINOR >= 8)
        opencv_kind = cv::REDUCE_SUM2;
#else
        // OpenCV < 4.8 has no REDUCE_SUM2. Emulate below after dest depth
        // is resolved. Keep a distinct kind so the later path can see it.
        opencv_kind = OPENCV_CORE_REDUCE_SUM_OF_SQUARES;
#endif
        break;
    default:
        return invalid_argument("reduction kind is not supported");
    }

    int opencv_depth = -1;
    if (output_depth != OPENCV_CORE_DEFAULT_OUTPUT_DEPTH &&
        !to_opencv_depth(output_depth, opencv_depth)) {
        return invalid_argument("output depth is not a supported depth identifier");
    }

    try {
        // OpenCV compatibility: OpenCV 5 cv::reduce dest construction for a
        // genuine default Mat (dims == 0) yields a typed 0x0 and skips the
        // kernel/dtype lookup that OpenCV 4.x performed after creating the
        // 1 x cols / rows x 1 empty result. After axis, kind, and output-depth
        // identifier validation, reduce a typed 0x0 header with the source
        // type so dest shape and dtype checks follow the two-dimensional empty
        // path. Typed 0x0 sources keep the native path. Do not alias the
        // source header.
        const cv::Mat *reduce_source = &source->value;
        cv::Mat typed_empty;
        if (is_default_empty_mat(source->value)) {
            typed_empty = cv::Mat(0, 0, source->value.type());
            reduce_source = &typed_empty;
        }

        cv::Mat reduced;
#if CV_VERSION_MAJOR > 5 || (CV_VERSION_MAJOR == 5 && CV_VERSION_MINOR >= 1)
        // OpenCV compatibility: OpenCV 5.1 cv::reduce sends every empty
        // source through convertTo, so an empty R x C source keeps its
        // R x C shape rather than becoming the 1 x C (Across_Rows) or
        // R x 1 (Across_Columns) result of OpenCV 4.x-5.0 that the Ada
        // contract documents ("one row" / "one column"). Native probes
        // (CORE-COMPAT-510-001) recorded both shapes. Only when that
        // documented reduced shape is itself empty (Across_Rows with zero
        // columns, Across_Columns with zero rows), determine the native
        // result type and dtype/kernel support by reducing a 1x1 zero Mat of
        // the source type through cv::reduce (unsupported combinations raise
        // the same native exception as before), then publish the empty
        // documented shape. No storage is exposed. Every other source,
        // including a 0 x C source reduced Across_Rows, keeps native 5.1
        // behavior.
        if (reduce_source->empty() && reduce_source->dims == 2 &&
            ((opencv_axis == 0 && reduce_source->cols == 0) ||
             (opencv_axis == 1 && reduce_source->rows == 0))) {
            const cv::Mat unit = cv::Mat::zeros(1, 1, reduce_source->type());
            cv::Mat unit_result;
            cv::reduce(unit, unit_result, opencv_axis, opencv_kind,
                       opencv_depth);
            reduced = opencv_axis == 0
                          ? cv::Mat(1, reduce_source->cols, unit_result.type())
                          : cv::Mat(reduce_source->rows, 1, unit_result.type());
        } else {
            cv::reduce(*reduce_source, reduced, opencv_axis, opencv_kind,
                       opencv_depth);
        }
#elif CV_VERSION_MAJOR > 4 || (CV_VERSION_MAJOR == 4 && CV_VERSION_MINOR >= 8)
        cv::reduce(*reduce_source, reduced, opencv_axis, opencv_kind,
                   opencv_depth);
#else
        if (reduction_kind == OPENCV_CORE_REDUCE_SUM_OF_SQUARES) {
            // REDUCE_SUM2 squares after promoting to the destination type.
            // src.mul(src) then REDUCE_SUM is not equivalent: integer
            // multiply saturates/overflows in the source type first.
            const int dest_depth = opencv_depth < 0
                                       ? reduce_source->depth()
                                       : opencv_depth;
            const int src_depth = reduce_source->depth();
            // Match OpenCV 4.10 REDUCE_SUM / REDUCE_SUM2 dest-type pairs.
            const bool supported =
                (src_depth == CV_8U &&
                 (dest_depth == CV_32S || dest_depth == CV_32F ||
                  dest_depth == CV_64F)) ||
                (src_depth == CV_16U &&
                 (dest_depth == CV_32F || dest_depth == CV_64F)) ||
                (src_depth == CV_16S &&
                 (dest_depth == CV_32F || dest_depth == CV_64F)) ||
                (src_depth == CV_32F &&
                 (dest_depth == CV_32F || dest_depth == CV_64F)) ||
                (src_depth == CV_64F && dest_depth == CV_64F);
            if (!supported) {
                CV_Error(cv::Error::StsUnsupportedFormat,
                         "Unsupported combination of input and output array "
                         "formats");
            }
            const int dest_type =
                CV_MAKETYPE(dest_depth, reduce_source->channels());
            cv::Mat promoted;
            reduce_source->convertTo(promoted, dest_type);
            cv::Mat squares;
            cv::multiply(promoted, promoted, squares);
            // REDUCE_SUM accepts same-type floating sources, but not
            // Int32->Int32. Square in dest type, then accumulate in a
            // REDUCE_SUM-legal depth and convert back when needed.
            if (dest_depth == CV_32F || dest_depth == CV_64F) {
                cv::reduce(squares, reduced, opencv_axis, cv::REDUCE_SUM,
                           dest_depth);
            } else {
                cv::Mat squares64;
                squares.convertTo(squares64,
                                  CV_MAKETYPE(CV_64F, squares.channels()));
                cv::Mat reduced64;
                cv::reduce(squares64, reduced64, opencv_axis, cv::REDUCE_SUM,
                           CV_64F);
                reduced64.convertTo(reduced, dest_type);
            }
        } else {
            cv::reduce(*reduce_source, reduced, opencv_axis, opencv_kind,
                       opencv_depth);
        }
#endif
        *out_mat = new opencv_core_mat_handle(reduced);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

namespace {

opencv_core_status reduce_arg_extremum(const opencv_core_mat_handle *source,
                                       int32_t axis, uint8_t last_index,
                                       bool minimum,
                                       opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }
    *out_mat = nullptr;

    if (source == nullptr) {
        return invalid_argument("source Mat handle must not be null");
    }

    // ABI safety: reduceMinMax evaluates (axis + dims) % dims before its
    // assertion. A default Mat has zero dimensions (division by zero), and a
    // one-dimensional Mat makes the supported column axis invalid. This C ABI
    // exposes only the binding's two-dimensional Mat contract.
    if (source->value.dims != 2) {
        return invalid_argument("source Mat must be two-dimensional");
    }

    int opencv_axis;
    switch (axis) {
    case OPENCV_CORE_REDUCE_ACROSS_ROWS:
        opencv_axis = 0;
        break;
    case OPENCV_CORE_REDUCE_ACROSS_COLUMNS:
        opencv_axis = 1;
        break;
    default:
        // ABI safety: OpenCV 4.10 first evaluates (axis + dims) % dims;
        // arbitrary int32 axis can overflow that signed addition.
        return invalid_argument("reduction axis is not supported");
    }

    try {
        cv::Mat result;
#if CV_VERSION_MAJOR > 4 || (CV_VERSION_MAJOR == 4 && CV_VERSION_MINOR >= 6) || \
    (CV_VERSION_MAJOR == 4 && CV_VERSION_MINOR == 5 && CV_VERSION_REVISION >= 5)
        if (minimum) {
            cv::reduceArgMin(source->value, result, opencv_axis,
                             last_index != 0);
        } else {
            cv::reduceArgMax(source->value, result, opencv_axis,
                             last_index != 0);
        }
#else
        reduce_arg_extremum_fallback(source->value, result, opencv_axis,
                                     last_index != 0, minimum);
#endif
        std::unique_ptr<opencv_core_mat_handle> handle(
            new opencv_core_mat_handle(result));
        *out_mat = handle.release();
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

} // namespace

opencv_core_status
opencv_core_mat_reduce_arg_min(const opencv_core_mat_handle *source,
                               int32_t axis, uint8_t last_index,
                               opencv_core_mat_handle **out_mat) {
    return reduce_arg_extremum(source, axis, last_index, true, out_mat);
}

opencv_core_status
opencv_core_mat_reduce_arg_max(const opencv_core_mat_handle *source,
                               int32_t axis, uint8_t last_index,
                               opencv_core_mat_handle **out_mat) {
    return reduce_arg_extremum(source, axis, last_index, false, out_mat);
}

opencv_core_status
opencv_core_mat_hconcat(const opencv_core_mat_handle *const *sources,
                        int32_t count, opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }
    *out_mat = nullptr;

    if (count < 0) {
        return invalid_argument("input count must not be negative");
    }
    if (count > 0 && sources == nullptr) {
        return invalid_argument("sources must not be null for nonempty input");
    }

    try {
        std::vector<cv::Mat> inputs;
        inputs.reserve(static_cast<size_t>(count));
        int32_t total_columns = 0;
        for (int32_t index = 0; index < count; ++index) {
            if (sources[index] == nullptr) {
                return invalid_argument("source Mat handle must not be null");
            }
            const int32_t columns = sources[index]->value.cols;
            // ABI safety: OpenCV accumulates concatenated columns in signed int.
            // Reject a total that would exceed INT_MAX before OpenCV performs
            // the addition.
            if (columns >= 0 && int32_sum_exceeds_max(total_columns, columns)) {
                return invalid_argument(
                    "concatenated column count would exceed the signed 32-bit range");
            }
            if (columns >= 0) {
                total_columns += columns;
            }
            inputs.push_back(sources[index]->value);
        }

        cv::Mat concatenated;
        cv::hconcat(inputs, concatenated);
        *out_mat = new opencv_core_mat_handle(concatenated);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_vconcat(const opencv_core_mat_handle *const *sources,
                        int32_t count, opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }
    *out_mat = nullptr;

    if (count < 0) {
        return invalid_argument("input count must not be negative");
    }
    if (count > 0 && sources == nullptr) {
        return invalid_argument("sources must not be null for nonempty input");
    }

    try {
        std::vector<cv::Mat> inputs;
        inputs.reserve(static_cast<size_t>(count));
        int32_t total_rows = 0;
        for (int32_t index = 0; index < count; ++index) {
            if (sources[index] == nullptr) {
                return invalid_argument("source Mat handle must not be null");
            }
            const int32_t rows = sources[index]->value.rows;
            // ABI safety: OpenCV accumulates concatenated rows in signed int.
            // Reject a total that would exceed INT_MAX before OpenCV performs
            // the addition.
            if (rows >= 0 && int32_sum_exceeds_max(total_rows, rows)) {
                return invalid_argument(
                    "concatenated row count would exceed the signed 32-bit range");
            }
            if (rows >= 0) {
                total_rows += rows;
            }
            inputs.push_back(sources[index]->value);
        }

        cv::Mat concatenated;
        cv::vconcat(inputs, concatenated);
        *out_mat = new opencv_core_mat_handle(concatenated);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_copy_to(const opencv_core_mat_handle *source,
                        opencv_core_mat_handle *destination) {
    clear_error();

    if (source == nullptr || destination == nullptr) {
        return invalid_argument("source and destination Mat handles must not be null");
    }

    try {
        source->value.copyTo(destination->value);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_copy_to_masked(const opencv_core_mat_handle *source,
                               opencv_core_mat_handle *destination,
                               const opencv_core_mat_handle *mask) {
    clear_error();

    if (source == nullptr || destination == nullptr || mask == nullptr) {
        return invalid_argument(
            "source, destination, and mask Mat handles must not be null");
    }

    try {
        source->value.copyTo(destination->value, mask->value);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_convert_to(const opencv_core_mat_handle *source, int32_t depth,
                           double scale, double offset,
                           opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    if (source == nullptr) {
        return invalid_argument("source Mat handle must not be null");
    }

    int opencv_depth = 0;
    if (!to_opencv_depth(depth, opencv_depth)) {
        return invalid_argument("depth is not a supported depth identifier");
    }

    try {
        cv::Mat converted;
        source->value.convertTo(converted, opencv_depth, scale, offset);
        *out_mat = new opencv_core_mat_handle(converted);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status opencv_core_mat_convert_to_into(
    const opencv_core_mat_handle *source, opencv_core_mat_handle *destination,
    int32_t depth, double scale, double offset) {
    clear_error();
    if (!source || !destination)
        return invalid_argument("null conversion source or destination Mat");
    int native_depth = 0;
    // ABI safety: reject unrecognized identifiers before native type/dispatch
    // selection; raw integers are not the public Ada depth enumeration.
    if (!to_opencv_depth(depth, native_depth))
        return invalid_argument("invalid depth identifier");
    // ABI safety: convertTo can release/rebind this header, severing the
    // callback-scoped logical capability over caller/selected storage.
    if (destination->temporary_external_view)
        return invalid_argument("temporary Mat cannot be a conversion destination");
    try {
        source->value.convertTo(destination->value, native_depth, scale, offset);
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status
opencv_core_mat_convert_scale_abs(const opencv_core_mat_handle *source,
                                  double scale, double offset,
                                  opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    if (source == nullptr) {
        return invalid_argument("source Mat handle must not be null");
    }

    try {
        cv::Mat converted;
        cv::convertScaleAbs(source->value, converted, scale, offset);
        *out_mat = new opencv_core_mat_handle(converted);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_apply_lut(const opencv_core_mat_handle *source,
                          const opencv_core_mat_handle *lut,
                          opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    if (source == nullptr) {
        return invalid_argument("source Mat handle must not be null");
    }

    if (lut == nullptr) {
        return invalid_argument("lookup-table Mat handle must not be null");
    }

    try {
        cv::Mat transformed;
        cv::LUT(source->value, lut->value, transformed);
        *out_mat = new opencv_core_mat_handle(transformed);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

extern "C++" {
template <typename Dense>
static void dense_normalize(const Dense &source, Dense &dst, int kind,
                            double alpha, double beta) {
    cv::normalize(source, dst, alpha, beta, kind, -1);
}

static void dense_normalize(const cv::UMat &source, cv::UMat &dst, int kind,
                            double alpha, double beta) {
    // ABI safety: OpenCL norm/minMax vector-width selection dereferences
    // min_element on an empty vector when all inputs have no storage.
    // MinMax on Float16 remains native/version-specific.
    if (source.empty() && source.depth() != CV_16F) {
        dst.release(); // Normalize(Mat) releases typed-empty output too.
        return;
    }
    if (source.empty() && kind != cv::NORM_MINMAX) {
        dst.release();
        return;
    }
    cv::normalize(source, dst, alpha, beta, kind, -1);
}

template <typename Dense>
static void dense_sqrt(const Dense &source, Dense &dst) {
    cv::sqrt(source, dst);
}
template <typename Dense>
static void dense_exp(const Dense &source, Dense &dst) {
    cv::exp(source, dst);
}
template <typename Dense>
static void dense_log(const Dense &source, Dense &dst) {
    cv::log(source, dst);
}
static bool empty_float_math(const cv::UMat &source, cv::UMat &dst) {
    // ABI safety: OpenCL math vector-width selection dereferences min_element
    // on an empty vector when all inputs have no storage. The depth condition
    // limits the bypass to valid native float dispatch; other types still fail.
    if (source.empty() &&
        (source.depth() == CV_32F || source.depth() == CV_64F)) {
        make_empty_dense_like(source, dst);
        return true;
    }
    return false;
}
static void dense_sqrt(const cv::UMat &source, cv::UMat &dst) {
    if (empty_float_math(source, dst)) return;
#if CV_VERSION_MAJOR > 5 || (CV_VERSION_MAJOR == 5 && CV_VERSION_MINOR >= 1)
    // OpenCV compatibility: OpenCV 5.1 routes 2-D UMat sqrt through
    // pow(x, 0.5). When OpenCL is not active, pow's CPU engine evaluates
    // small arrays with std::pow, where pow(-Infinity, 0.5) is +Infinity
    // (CORE-COMPAT-510-001 native probes), unlike the Mat sqrt kernel and
    // the OpenCL kernel, which both return NaN for every negative input.
    // Only for the inactive-OpenCL CPU route, run OpenCV's own Mat sqrt
    // kernel on the UMat's host storage. OpenCL execution is unchanged and
    // never disabled. Destination storage is reused as by cv::sqrt; a source
    // sharing the destination's storage is read from an independent copy.
    if (!cv::ocl::useOpenCL()) {
        cv::Mat input;
        if (source.u != nullptr && source.u == dst.u) {
            source.copyTo(input);
        } else {
            input = source.getMat(cv::ACCESS_READ);
        }
        dst.create(source.dims, source.size.p, source.type());
        cv::Mat output = dst.getMat(cv::ACCESS_WRITE);
        cv::sqrt(input, output);
        return;
    }
#endif
    cv::sqrt(source, dst);
}
static void dense_exp(const cv::UMat &source, cv::UMat &dst) {
    if (!empty_float_math(source, dst)) cv::exp(source, dst);
}
static void dense_log(const cv::UMat &source, cv::UMat &dst) {
    if (!empty_float_math(source, dst)) cv::log(source, dst);
}
template <typename Dense>
static void prepare_pow_output(const Dense &source, double power, Dense &dst) {
#if CV_VERSION_MAJOR >= 5 || (CV_VERSION_MAJOR == 4 && CV_VERSION_MINOR >= 10)
    // ABI safety: native Pow's effective integer-2 specialization calls
    // multiply, which selects 16-bit HAL writes from the OLD destination
    // depth before creating byte output storage. Establish byte layout first.
    // Keep cv::pow dispatch (including the 4.10 Intel OpenCL exception).
    const int ipower = cvRound(power);
    if (!source.empty() && ipower == 2 &&
        std::fabs(ipower - power) < DBL_EPSILON &&
        ((source.depth() == CV_8U && dst.depth() == CV_16U) ||
         (source.depth() == CV_8S && dst.depth() == CV_16S))) {
        dst.create(source.dims, source.size.p, source.type());
    }
#else
    (void)source;
    (void)power;
    (void)dst;
#endif
}
static void dense_pow(const cv::Mat &source, double power, cv::Mat &dst) {
    // ABI safety: empty Pow can enter OpenCV 5 ARM64 HAL with null storage.
    // Preserve the allocation-returning Mat policy, including typed empties.
    if (source.empty()) {
        if (source.dims == 0) dst.release();
        else dst = cv::Mat(0, 0, source.type());
        return;
    }
    prepare_pow_output(source, power, dst);
    cv::pow(source, power, dst);
}
static void dense_pow(const cv::UMat &source, double power, cv::UMat &dst) {
    // ABI safety: empty power=2 reaches OpenCL arithmetic vector selection
    // which dereferences min_element on an empty vector; OpenCV 5 ARM64 HAL
    // also fails on empty Pow storage.
    if (source.empty()) {
        make_empty_dense_like(source, dst);
        return;
    }
    prepare_pow_output(source, power, dst);
    cv::pow(source, power, dst);
}
template <typename Dense>
static void dense_magnitude(const Dense &x, const Dense &y, Dense &dst) {
    cv::magnitude(x, y, dst);
}
template <typename Dense>
static void dense_phase(const Dense &x, const Dense &y, Dense &dst, bool degrees) {
    cv::phase(x, y, dst, degrees);
}
static bool empty_float_pair(const cv::UMat &x, const cv::UMat &y,
                             cv::UMat &dst) {
    // ABI safety: Magnitude's OpenCL vector-width selection dereferences
    // min_element on an empty vector. Limit the bypass to matching float
    // empties so invalid raw operands do not become successful results.
    if (x.empty() && y.empty() && x.dims == y.dims && x.type() == y.type() &&
        (x.depth() == CV_32F || x.depth() == CV_64F)) {
        make_empty_dense_like(x, dst);
        return true;
    }
    return false;
}
static void dense_magnitude(const cv::UMat &x, const cv::UMat &y, cv::UMat &dst) {
    if (!empty_float_pair(x, y, dst)) cv::magnitude(x, y, dst);
}
static void dense_phase(const cv::UMat &x, const cv::UMat &y, cv::UMat &dst,
                        bool degrees) {
    if (!empty_float_pair(x, y, dst)) cv::phase(x, y, dst, degrees);
}
template <typename Dense>
static void dense_cart_to_polar(const Dense &x, const Dense &y, Dense &m,
                                Dense &a, bool degrees) {
    cv::cartToPolar(x, y, m, a, degrees);
}
static void dense_cart_to_polar(const cv::UMat &x, const cv::UMat &y,
                                cv::UMat &m, cv::UMat &a, bool degrees) {
    if (empty_float_pair(x, y, m)) {
        make_empty_dense_like(x, a);
        return;
    }
    cv::cartToPolar(x, y, m, a, degrees);
}
template <typename Dense>
static void dense_polar_to_cart(const Dense &m, const Dense &a, Dense &x,
                                Dense &y, bool degrees) {
#if CV_VERSION_MAJOR == 4 && CV_VERSION_MINOR < 10
    // ABI safety: legacy Float64 unit-magnitude polarToCart memcpy copies
    // sizeof(float)*len bytes into double outputs, leaving part uninitialized
    // instead of numerically converting SinCos_32f's results (fixed in 4.10).
    if (m.empty() && !a.empty() && a.depth() == CV_64F) {
        Dense angle32, x32, y32;
        a.convertTo(angle32, CV_32F);
        cv::polarToCart(cv::noArray(), angle32, x32, y32, degrees);
        x32.convertTo(x, CV_64F);
        y32.convertTo(y, CV_64F);
        return;
    }
#endif
    cv::polarToCart(m, a, x, y, degrees);
}
static void dense_polar_to_cart(const cv::UMat &m, const cv::UMat &a,
                                cv::UMat &x, cv::UMat &y, bool degrees) {
    // Storage-free UMat CPU fallback loses typed-empty metadata. Reconstruct
    // both output headers without mapping; this is result construction, not
    // a public semantic rejection. Non-empty inputs remain native dispatch.
    if (a.empty() && m.empty() &&
        (a.depth() == CV_32F || a.depth() == CV_64F)) {
        make_empty_dense_like(a, x);
        make_empty_dense_like(a, y);
        return;
    }
    dense_polar_to_cart<cv::UMat>(m, a, x, y, degrees);
}
}

#define OPENCV_CORE_UNARY_MATH_INTO(name, expression)                         \
opencv_core_status opencv_core_mat_##name##_into(                            \
    const opencv_core_mat_handle *source, opencv_core_mat_handle *destination) { \
    clear_error();                                                         \
    if (!source || !destination)                                           \
        return invalid_argument("null unary math source or destination Mat"); \
    /* ABI safety: output creation can release/rebind callback-scoped       \
       external or selected storage, severing the temporary capability. */ \
    if (destination->temporary_external_view)                               \
        return invalid_argument("temporary Mat cannot be a math destination"); \
    try {                                                                  \
        expression;                                                        \
        return OPENCV_CORE_OK;                                              \
    } catch (...) { return translate_current_exception(); }                 \
}                                                                          \
opencv_core_status opencv_core_umat_##name##_into(                           \
    const opencv_core_umat_handle *source, opencv_core_umat_handle *destination) { \
    clear_error();                                                         \
    if (!source || !destination)                                           \
        return invalid_argument("null unary math source or destination UMat"); \
    try {                                                                  \
        expression;                                                        \
        return OPENCV_CORE_OK;                                              \
    } catch (...) { return translate_current_exception(); }                 \
}
OPENCV_CORE_UNARY_MATH_INTO(sqrt, dense_sqrt(source->value, destination->value))
OPENCV_CORE_UNARY_MATH_INTO(exp, dense_exp(source->value, destination->value))
OPENCV_CORE_UNARY_MATH_INTO(log, dense_log(source->value, destination->value))
#undef OPENCV_CORE_UNARY_MATH_INTO

opencv_core_status opencv_core_mat_pow_into(
    const opencv_core_mat_handle *source, double power,
    opencv_core_mat_handle *destination) {
    clear_error();
    if (!source || !destination)
        return invalid_argument("null power source or destination Mat");
    // ABI safety: native output creation may release/rebind callback-scoped
    // external or selected storage, severing the temporary capability.
    if (destination->temporary_external_view)
        return invalid_argument("temporary Mat cannot be a math destination");
    try {
        dense_pow(source->value, power, destination->value);
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}
opencv_core_status opencv_core_umat_pow_into(
    const opencv_core_umat_handle *source, double power,
    opencv_core_umat_handle *destination) {
    clear_error();
    if (!source || !destination)
        return invalid_argument("null power source or destination UMat");
    try {
        dense_pow(source->value, power, destination->value);
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status
opencv_core_mat_sqrt(const opencv_core_mat_handle *source,
                     opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    if (source == nullptr) {
        return invalid_argument("source Mat handle must not be null");
    }

    try {
        cv::Mat transformed;
        dense_sqrt(source->value, transformed);
        *out_mat = new opencv_core_mat_handle(transformed);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_exp(const opencv_core_mat_handle *source,
                    opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    if (source == nullptr) {
        return invalid_argument("source Mat handle must not be null");
    }

    try {
        cv::Mat transformed;
        dense_exp(source->value, transformed);
        *out_mat = new opencv_core_mat_handle(transformed);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_log(const opencv_core_mat_handle *source,
                    opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    if (source == nullptr) {
        return invalid_argument("source Mat handle must not be null");
    }

    try {
        cv::Mat transformed;
        dense_log(source->value, transformed);
        *out_mat = new opencv_core_mat_handle(transformed);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_pow(const opencv_core_mat_handle *source, double power,
                    opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    if (source == nullptr) {
        return invalid_argument("source Mat handle must not be null");
    }

    try {
        // Empty Pow has no elements to transform. OpenCV 5 arithmetic backends
        // can fail on empty matrices; Homebrew OpenCV 5 ARM64 demonstrated this
        // through the KleidiCV HAL. Handle accepted empty input locally.
        // make_empty_like preserves default-empty versus typed-empty
        // representation and returns an independently owned result.
        if (source->value.empty()) {
            return make_empty_like(source->value, out_mat);
        }

        cv::Mat transformed;
        dense_pow(source->value, power, transformed);
        *out_mat = new opencv_core_mat_handle(transformed);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status opencv_core_mat_magnitude_into(
    const opencv_core_mat_handle *x, const opencv_core_mat_handle *y,
    opencv_core_mat_handle *destination) {
    clear_error();
    if (!x || !y || !destination)
        return invalid_argument("null magnitude operand or destination Mat");
    // ABI safety: native output creation may release/rebind callback-scoped
    // external or selected storage, severing the temporary capability.
    if (destination->temporary_external_view)
        return invalid_argument("temporary Mat cannot be a math destination");
    try {
        dense_magnitude(x->value, y->value, destination->value);
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status opencv_core_mat_phase_into(
    const opencv_core_mat_handle *x, const opencv_core_mat_handle *y,
    uint8_t angle_in_degrees, opencv_core_mat_handle *destination) {
    clear_error();
    if (!x || !y || !destination)
        return invalid_argument("null phase operand or destination Mat");
    // ABI safety: native output creation may release/rebind callback-scoped
    // external or selected storage, severing the temporary capability.
    if (destination->temporary_external_view)
        return invalid_argument("temporary Mat cannot be a math destination");
    if (angle_in_degrees > 1)
        return invalid_argument("angle_in_degrees must be 0 or 1");
    try {
        dense_phase(x->value, y->value, destination->value,
                    angle_in_degrees != 0);
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status opencv_core_umat_magnitude_into(
    const opencv_core_umat_handle *x, const opencv_core_umat_handle *y,
    opencv_core_umat_handle *destination) {
    clear_error();
    if (!x || !y || !destination)
        return invalid_argument("null magnitude operand or destination UMat");
    try {
        dense_magnitude(x->value, y->value, destination->value);
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status opencv_core_umat_phase_into(
    const opencv_core_umat_handle *x, const opencv_core_umat_handle *y,
    uint8_t angle_in_degrees, opencv_core_umat_handle *destination) {
    clear_error();
    if (!x || !y || !destination)
        return invalid_argument("null phase operand or destination UMat");
    if (angle_in_degrees > 1)
        return invalid_argument("angle_in_degrees must be 0 or 1");
    try {
        dense_phase(x->value, y->value, destination->value,
                    angle_in_degrees != 0);
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

extern "C++" {
namespace {
template <typename Handle>
static opencv_core_status polar_destination_preflight(
    const Handle *first, const Handle *second, uint8_t degrees,
    Handle *out_first, Handle *out_second) {
    if (!first || !second || !out_first || !out_second)
        return invalid_argument("null polar source or destination handle");
    if (degrees > 1)
        return invalid_argument("angle_in_degrees must be 0 or 1");
    // ABI safety: 4.1 does not reject identical output objects before writing
    // two different results into one object. 4.6 forbids exact source/output
    // identity; 4.1 can overwrite source values before later native reads.
    // Reject all exact output identities before either output is mutated,
    // providing one portable boundary rather than version-dependent writes.
    if (out_first == out_second || first == out_first || first == out_second ||
        second == out_first || second == out_second)
        return invalid_argument("polar outputs must be distinct from sources and each other");
    return OPENCV_CORE_OK;
}
}
}

opencv_core_status opencv_core_mat_cart_to_polar_into(
    const opencv_core_mat_handle *x, const opencv_core_mat_handle *y,
    uint8_t angle_in_degrees, opencv_core_mat_handle *magnitude_destination,
    opencv_core_mat_handle *angle_destination) {
    clear_error();
    const auto status = polar_destination_preflight(
        x, y, angle_in_degrees, magnitude_destination, angle_destination);
    if (status != OPENCV_CORE_OK) return status;
    // ABI safety: create/release can sever a callback-scoped external or
    // selected Mat capability. Preflight both outputs before native mutation.
    if (magnitude_destination->temporary_external_view ||
        angle_destination->temporary_external_view)
        return invalid_argument("temporary Mat cannot be a polar destination");
    try {
        dense_cart_to_polar(x->value, y->value, magnitude_destination->value,
                            angle_destination->value, angle_in_degrees != 0);
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status opencv_core_mat_polar_to_cart_into(
    const opencv_core_mat_handle *magnitude, const opencv_core_mat_handle *angle,
    uint8_t angle_in_degrees, opencv_core_mat_handle *x_destination,
    opencv_core_mat_handle *y_destination) {
    clear_error();
    const auto status = polar_destination_preflight(
        magnitude, angle, angle_in_degrees, x_destination, y_destination);
    if (status != OPENCV_CORE_OK) return status;
    // ABI safety: create/release can sever a callback-scoped external or
    // selected Mat capability. Preflight both outputs before native mutation.
    if (x_destination->temporary_external_view ||
        y_destination->temporary_external_view)
        return invalid_argument("temporary Mat cannot be a polar destination");
    try {
        dense_polar_to_cart(magnitude->value, angle->value, x_destination->value,
                            y_destination->value, angle_in_degrees != 0);
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status opencv_core_umat_cart_to_polar_into(
    const opencv_core_umat_handle *x, const opencv_core_umat_handle *y,
    uint8_t angle_in_degrees, opencv_core_umat_handle *magnitude_destination,
    opencv_core_umat_handle *angle_destination) {
    clear_error();
    const auto status = polar_destination_preflight(
        x, y, angle_in_degrees, magnitude_destination, angle_destination);
    if (status != OPENCV_CORE_OK) return status;
    try {
        dense_cart_to_polar(x->value, y->value, magnitude_destination->value,
                            angle_destination->value, angle_in_degrees != 0);
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status opencv_core_umat_polar_to_cart_into(
    const opencv_core_umat_handle *magnitude, const opencv_core_umat_handle *angle,
    uint8_t angle_in_degrees, opencv_core_umat_handle *x_destination,
    opencv_core_umat_handle *y_destination) {
    clear_error();
    const auto status = polar_destination_preflight(
        magnitude, angle, angle_in_degrees, x_destination, y_destination);
    if (status != OPENCV_CORE_OK) return status;
    try {
        dense_polar_to_cart(magnitude->value, angle->value, x_destination->value,
                            y_destination->value, angle_in_degrees != 0);
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status
opencv_core_mat_magnitude(const opencv_core_mat_handle *x,
                          const opencv_core_mat_handle *y,
                          opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    if (x == nullptr || y == nullptr) {
        return invalid_argument("Mat operand handles must not be null");
    }

    try {
        cv::Mat magnitude;
        dense_magnitude(x->value, y->value, magnitude);
        *out_mat = new opencv_core_mat_handle(magnitude);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_phase(const opencv_core_mat_handle *x,
                      const opencv_core_mat_handle *y,
                      uint8_t angle_in_degrees,
                      opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    if (x == nullptr || y == nullptr) {
        return invalid_argument("Mat operand handles must not be null");
    }

    if (angle_in_degrees != 0 && angle_in_degrees != 1) {
        return invalid_argument("angle_in_degrees must be 0 or 1");
    }

    try {
        cv::Mat angle;
        dense_phase(x->value, y->value, angle, angle_in_degrees != 0);
        *out_mat = new opencv_core_mat_handle(angle);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_cart_to_polar(const opencv_core_mat_handle *x,
                              const opencv_core_mat_handle *y,
                              uint8_t angle_in_degrees,
                              opencv_core_mat_handle **out_magnitude,
                              opencv_core_mat_handle **out_angle) {
    clear_error();

    if (out_magnitude != nullptr) {
        *out_magnitude = nullptr;
    }
    if (out_angle != nullptr) {
        *out_angle = nullptr;
    }

    if (out_magnitude == nullptr || out_angle == nullptr) {
        return invalid_argument("output Mat handles must not be null");
    }

    if (out_magnitude == out_angle) {
        return invalid_argument("output Mat handle pointers must be distinct");
    }

    if (x == nullptr || y == nullptr) {
        return invalid_argument("Mat operand handles must not be null");
    }

    if (angle_in_degrees != 0 && angle_in_degrees != 1) {
        return invalid_argument("angle_in_degrees must be 0 or 1");
    }

    try {
        cv::Mat magnitude;
        cv::Mat angle;
        dense_cart_to_polar(x->value, y->value, magnitude, angle,
                            angle_in_degrees != 0);

        std::unique_ptr<opencv_core_mat_handle> magnitude_handle(
            new opencv_core_mat_handle(magnitude));
        std::unique_ptr<opencv_core_mat_handle> angle_handle(
            new opencv_core_mat_handle(angle));

        *out_magnitude = magnitude_handle.release();
        *out_angle = angle_handle.release();
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_polar_to_cart(const opencv_core_mat_handle *magnitude,
                              const opencv_core_mat_handle *angle,
                              uint8_t angle_in_degrees,
                              opencv_core_mat_handle **out_x,
                              opencv_core_mat_handle **out_y) {
    clear_error();

    if (out_x != nullptr) {
        *out_x = nullptr;
    }
    if (out_y != nullptr) {
        *out_y = nullptr;
    }

    if (out_x == nullptr || out_y == nullptr) {
        return invalid_argument("output Mat handles must not be null");
    }

    if (out_x == out_y) {
        return invalid_argument("output Mat handle pointers must be distinct");
    }

    if (magnitude == nullptr || angle == nullptr) {
        return invalid_argument("Mat operand handles must not be null");
    }

    if (angle_in_degrees != 0 && angle_in_degrees != 1) {
        return invalid_argument("angle_in_degrees must be 0 or 1");
    }

    try {
        cv::Mat x;
        cv::Mat y;
        dense_polar_to_cart(magnitude->value, angle->value, x, y,
                            angle_in_degrees != 0);

        std::unique_ptr<opencv_core_mat_handle> x_handle(
            new opencv_core_mat_handle(x));
        std::unique_ptr<opencv_core_mat_handle> y_handle(
            new opencv_core_mat_handle(y));

        *out_x = x_handle.release();
        *out_y = y_handle.release();
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_normalize(const opencv_core_mat_handle *source,
                          int32_t normalize_kind, double alpha, double beta,
                          opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    if (source == nullptr) {
        return invalid_argument("source Mat handle must not be null");
    }

    int opencv_normalize_kind = 0;
    if (!to_opencv_normalize_kind(normalize_kind, opencv_normalize_kind)) {
        return invalid_argument("normalization kind is not supported");
    }

    try {
        cv::Mat normalized;
        dense_normalize(source->value, normalized, opencv_normalize_kind,
                        alpha, beta);
        *out_mat = new opencv_core_mat_handle(normalized);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status opencv_core_mat_normalize_into(
    const opencv_core_mat_handle *source, opencv_core_mat_handle *destination,
    int32_t kind, double alpha, double beta) {
    clear_error();
    if (!source || !destination)
        return invalid_argument("null normalization source or destination Mat");
    int native_kind = 0;
    if (!to_opencv_normalize_kind(kind, native_kind))
        return invalid_argument("normalization kind is not supported");
    // ABI safety: normalization can release/rebind this header, severing the
    // callback-scoped logical capability over caller/selected storage.
    if (destination->temporary_external_view)
        return invalid_argument("temporary Mat cannot be a normalization destination");
    try {
        dense_normalize(source->value, destination->value, native_kind,
                        alpha, beta);
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

// OpenCV 4.x exposes CV_16F Mat/UMat storage/conversion but the supported
// 4.x Add/Subtract dispatch tables do not implement CV_16F arithmetic
// (HAL add/sub kernels stop at 8u/8s/16u/16s/32s/32f/64f). OpenCV 5.x
// provides native add16f/sub16f, so use native half arithmetic there
// and widen only on older supported versions. This is OpenCV operation
// support, not CPU FP16 feature detection.
extern "C++" {
template <typename Dense>
static void add_or_subtract_float16(const Dense &left, const Dense &right,
                                    Dense &result, bool subtract) {
#if CV_VERSION_MAJOR >= 5
    if (subtract) {
        cv::subtract(left, right, result, cv::noArray(), -1);
    } else {
        cv::add(left, right, result, cv::noArray(), -1);
    }
#else
    Dense left32;
    Dense right32;
    Dense result32;
    left.convertTo(left32, CV_32F);
    right.convertTo(right32, CV_32F);
    if (subtract) {
        cv::subtract(left32, right32, result32, cv::noArray(), -1);
    } else {
        cv::add(left32, right32, result32, cv::noArray(), -1);
    }
    result32.convertTo(result, CV_16F);
#endif
}
}

extern "C++" {
template <typename Dense>
static void dense_add_or_subtract(const Dense &left, const Dense &right,
                                  Dense &result, bool subtract) {
    // ABI safety: OpenCV 4.10 UMat OpenCL vector-width prediction dereferences
    // empty UMat storage for add/subtract, even with OpenCL unavailable.
    if (std::is_same<Dense, cv::UMat>::value && left.empty() && right.empty()) {
        make_empty_arithmetic_result(left, right, result);
    } else if (left.depth() == CV_16F) {
        add_or_subtract_float16(left, right, result, subtract);
    } else if (subtract) {
#if CV_VERSION_MAJOR >= 5 || (CV_VERSION_MAJOR == 4 && CV_VERSION_MINOR >= 10)
        // ABI safety: subtract selects sub8u32f/sub8s32f from the OLD output
        // depth with dtype=-1, then creates byte output and writes floats into
        // it. Establish the byte layout first to prevent out-of-bounds writes.
        if (!left.empty() && (left.depth() == CV_8U || left.depth() == CV_8S) &&
            right.type() == left.type() && result.depth() == CV_32F) {
            result.create(left.dims, left.size.p, left.type());
        }
#endif
        cv::subtract(left, right, result, cv::noArray(), -1);
    } else {
        cv::add(left, right, result, cv::noArray(), -1);
    }
}
}

extern "C++" {
static void scalar_dispatch(const cv::Mat& source, const cv::Scalar& scalar,
                            int32_t operation, cv::Mat& destination) {
    // ABI safety: legacy arithmetic dispatch tables contain null Float16
    // entries, and flattening a row evaluates columns * channels in int.
    if (source.depth() == CV_16F || source.channels() > INT_MAX /
            std::max(source.cols, 1))
        CV_Error(cv::Error::StsBadArg, "unsafe scalar arithmetic dispatch");
    // ABI safety: actualScalarDepth/cvRound and integer conversion may cast
    // nonfinite/out-of-range doubles to int before OpenCV validates them.
    if (operation == 0 || operation == 1 || operation == 4 ||
        (source.depth() != CV_32F && source.depth() != CV_64F)) {
        for (int i=0; i<std::min(source.channels(), 4); ++i)
            if (!std::isfinite(scalar[i]) || std::abs(scalar[i]) > INT_MAX)
                CV_Error(cv::Error::StsBadArg, "unsafe scalar integer conversion");
    }
    // ABI safety: scalar arithmetic uses floating working-depth division even
    // for integer outputs. Zero denominators can therefore produce Inf/NaN
    // followed by an out-of-range float-to-integer conversion in native code.
    // Reject before destination creation or writes, including for raw callers.
    if (source.depth() < CV_32F) {
        if (operation == OPENCV_CORE_SCALAR_DIVIDE) {
            for (int i = 0; i < std::min(source.channels(), 4); ++i)
                if (scalar[i] == 0)
                    CV_Error(cv::Error::StsBadArg, "zero integer scalar denominator");
        } else if (operation == OPENCV_CORE_SCALAR_DIVIDE_INTO && !source.empty()) {
            cv::Mat zeros;
            // No row-count change: reshape preserves non-contiguous row strides.
            // The checked columns*channels bound above prevents signed overflow.
            cv::compare(source.reshape(1), 0, zeros, cv::CMP_EQ);
            // Norm has no signed-int total count (unlike countNonZero).
            if (cv::norm(zeros, cv::NORM_INF) != 0)
                CV_Error(cv::Error::StsBadArg, "zero integer Mat denominator");
        }
    }
    // Explicit dtype avoids selecting a byte subtraction kernel using the
    // OLD destination depth (the existing matrix subtraction workaround).
    switch (operation) {
    case OPENCV_CORE_SCALAR_ADD:
        cv::add(source, scalar, destination, cv::noArray(), source.depth()); break;
    case OPENCV_CORE_SCALAR_SUBTRACT:
        cv::subtract(source, scalar, destination, cv::noArray(), source.depth()); break;
    case OPENCV_CORE_SCALAR_MULTIPLY:
        cv::multiply(source, scalar, destination, 1.0, source.depth()); break;
    case OPENCV_CORE_SCALAR_DIVIDE:
        cv::divide(source, scalar, destination, 1.0, source.depth()); break;
    case OPENCV_CORE_SCALAR_SUBTRACT_FROM:
        cv::subtract(scalar, source, destination, cv::noArray(), source.depth()); break;
    case OPENCV_CORE_SCALAR_DIVIDE_INTO:
        cv::divide(scalar, source, destination, 1.0, source.depth()); break;
    default: CV_Error(cv::Error::StsBadArg, "invalid scalar operation");
    }
}
static bool scalar_operation_valid(int32_t operation) {
    return operation >= OPENCV_CORE_SCALAR_ADD &&
           operation <= OPENCV_CORE_SCALAR_DIVIDE_INTO;
}
static int scalar_storage_relation(const cv::Mat& a, const cv::Mat& b) {
    if (a.empty() || b.empty()) return 0;
    bool same = a.data == b.data && a.type() == b.type() && a.dims == b.dims;
    for (int axis=0; same && axis<a.dims; ++axis)
        same = a.size[axis] == b.size[axis] && a.step[axis] == b.step[axis];
    if (same) return 1;
    // Integer address comparisons avoid ordering pointers to unrelated objects.
    const uintptr_t ab = reinterpret_cast<uintptr_t>(a.data);
    const uintptr_t ae = reinterpret_cast<uintptr_t>(a.dataend);
    const uintptr_t bb = reinterpret_cast<uintptr_t>(b.data);
    const uintptr_t be = reinterpret_cast<uintptr_t>(b.dataend);
    return ab < be && bb < ae ? 2 : 0;
}
static void scalar_compare_dispatch(const cv::Mat& source, double scalar,
                                    int comparison, cv::Mat& destination) {
    // ABI safety: OpenCV 4.1 dereferences a null compare dispatch entry for
    // Float16; row flattening performs signed int multiplication.
    if (source.depth() == CV_16F || source.channels() > INT_MAX /
            std::max(source.cols, 1))
        CV_Error(cv::Error::StsBadArg, "unsafe scalar comparison dispatch");
    // ABI safety: legacy integer scalar comparison rounds nonfinite values
    // to int. A finite out-of-range scalar is handled natively before rounding.
    if (!std::isfinite(scalar) && source.depth() < CV_32F)
        CV_Error(cv::Error::StsBadArg, "unsafe comparison scalar conversion");
    cv::compare(source, scalar, destination, comparison);
}
}

opencv_core_status opencv_core_mat_storage_relation(
    const opencv_core_mat_handle* source,
    const opencv_core_mat_handle* destination, int32_t* relation) {
    clear_error();
    if (relation) *relation = 0;
    if (!source || !destination || !relation)
        return invalid_argument("null storage relation argument");
    try {
        *relation = scalar_storage_relation(source->value, destination->value);
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status opencv_core_mat_scalar_arithmetic(
    const opencv_core_mat_handle* source, const opencv_core_scalar* scalar,
    int32_t operation, opencv_core_mat_handle** out) {
    clear_error();
    if (out) *out = nullptr;
    if (!source || !scalar || !out || !scalar_operation_valid(operation))
        return invalid_argument("invalid scalar arithmetic argument");
    try {
        auto result = std::make_unique<opencv_core_mat_handle>();
        scalar_dispatch(source->value, to_opencv_scalar(*scalar), operation, result->value);
        *out = result.release();
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status opencv_core_mat_scalar_arithmetic_into(
    const opencv_core_mat_handle* source, const opencv_core_scalar* scalar,
    int32_t operation, opencv_core_mat_handle* destination) {
    clear_error();
    if (!source || !scalar || !destination || !scalar_operation_valid(operation))
        return invalid_argument("invalid scalar destination argument");
    // ABI safety: rebind would sever the callback-scoped external capability.
    if (destination->temporary_external_view)
        return invalid_argument("temporary scalar destination");
    try {
        scalar_dispatch(source->value, to_opencv_scalar(*scalar), operation, destination->value);
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status opencv_core_mat_compare_scalar(
    const opencv_core_mat_handle* source, double scalar, int32_t comparison,
    opencv_core_mat_handle** out) {
    clear_error();
    if (out) *out = nullptr;
    int kind = 0;
    if (!source || !out || !to_opencv_compare_kind(comparison, kind))
        return invalid_argument("invalid scalar comparison argument");
    try {
        auto result = std::make_unique<opencv_core_mat_handle>();
        scalar_compare_dispatch(source->value, scalar, kind, result->value);
        *out = result.release();
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status opencv_core_mat_compare_scalar_into(
    const opencv_core_mat_handle* source, double scalar, int32_t comparison,
    opencv_core_mat_handle* destination) {
    clear_error();
    int kind = 0;
    if (!source || !destination || !to_opencv_compare_kind(comparison, kind))
        return invalid_argument("invalid scalar comparison destination");
    // ABI safety: rebind would sever the callback-scoped external capability.
    if (destination->temporary_external_view)
        return invalid_argument("temporary scalar comparison destination");
    try {
        scalar_compare_dispatch(source->value, scalar, kind, destination->value);
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status opencv_core_mat_add_into(
    const opencv_core_mat_handle *left, const opencv_core_mat_handle *right,
    opencv_core_mat_handle *destination) {
    clear_error();
    if (!left || !right || !destination)
        return invalid_argument("null addition operand or destination Mat");
    // ABI safety: arithmetic can release/rebind this header, severing the
    // callback-scoped logical capability over caller/selected storage.
    if (destination->temporary_external_view)
        return invalid_argument("temporary Mat cannot be an arithmetic destination");
    try {
        dense_add_or_subtract(left->value, right->value, destination->value, false);
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status opencv_core_mat_subtract_into(
    const opencv_core_mat_handle *left, const opencv_core_mat_handle *right,
    opencv_core_mat_handle *destination) {
    clear_error();
    if (!left || !right || !destination)
        return invalid_argument("null subtraction operand or destination Mat");
    // ABI safety: arithmetic can release/rebind this header, severing the
    // callback-scoped logical capability over caller/selected storage.
    if (destination->temporary_external_view)
        return invalid_argument("temporary Mat cannot be an arithmetic destination");
    try {
        dense_add_or_subtract(left->value, right->value, destination->value, true);
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status opencv_core_umat_add_into(
    const opencv_core_umat_handle *left, const opencv_core_umat_handle *right,
    opencv_core_umat_handle *destination) {
    clear_error();
    if (!left || !right || !destination)
        return invalid_argument("null addition operand or destination UMat");
    try {
        dense_add_or_subtract(left->value, right->value, destination->value, false);
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status opencv_core_umat_subtract_into(
    const opencv_core_umat_handle *left, const opencv_core_umat_handle *right,
    opencv_core_umat_handle *destination) {
    clear_error();
    if (!left || !right || !destination)
        return invalid_argument("null subtraction operand or destination UMat");
    try {
        dense_add_or_subtract(left->value, right->value, destination->value, true);
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

// OpenCV 4.x exposes CV_16F Mat storage/conversion but the supported
// 4.x Multiply dispatch tables do not implement CV_16F arithmetic
// (HAL mul kernels stop at 8u/8s/16u/16s/32s/32f/64f). OpenCV 5.x
// provides native mul16f, so use native half arithmetic there and
// widen only on older supported versions. This is OpenCV operation
// support, not CPU FP16 feature detection.
extern "C++" {
template <typename Dense>
static void multiply_float16(const Dense &left, const Dense &right,
                             Dense &result) {
#if CV_VERSION_MAJOR >= 5
    cv::multiply(left, right, result, 1.0, -1);
#else
    Dense left32;
    Dense right32;
    Dense result32;
    left.convertTo(left32, CV_32F);
    right.convertTo(right32, CV_32F);
    cv::multiply(left32, right32, result32, 1.0, -1);
    result32.convertTo(result, CV_16F);
#endif
}
}

extern "C++" {
template <typename Dense>
static void dense_multiply(const Dense &left, const Dense &right,
                           Dense &result) {
    // ABI safety: OpenCV 5 creates a 0-D output for default-empty operands
    // and then fails in getContinuousSize2D due to mismatched totals.
    // ABI safety: OpenCV 4.10 UMat multiply dereferences typed empty storage
    // during OpenCL vector-width prediction, even without an OpenCL device.
    if (dense_compatible_empty_mix(left, right) ||
        (std::is_same<Dense, cv::UMat>::value && left.empty() &&
         right.empty())) {
        make_empty_arithmetic_result(left, right, result);
    } else if (left.depth() == CV_16F) {
        multiply_float16(left, right, result);
    } else {
#if CV_VERSION_MAJOR >= 5 || (CV_VERSION_MAJOR == 4 && CV_VERSION_MINOR >= 10)
        // ABI safety: multiply selects mul8u16u/mul8s16s from the OLD output
        // depth with dtype=-1, then creates byte storage. Their ushort*/short*
        // writes can overrun that storage. Establish the byte layout first.
        if (!left.empty() && right.type() == left.type() &&
            ((left.depth() == CV_8U && result.depth() == CV_16U) ||
             (left.depth() == CV_8S && result.depth() == CV_16S))) {
            result.create(left.dims, left.size.p, left.type());
        }
#endif
        cv::multiply(left, right, result, 1.0, -1);
    }
}
}

opencv_core_status opencv_core_mat_multiply_into(
    const opencv_core_mat_handle *left, const opencv_core_mat_handle *right,
    opencv_core_mat_handle *destination) {
    clear_error();
    if (!left || !right || !destination)
        return invalid_argument("null multiplication operand or destination Mat");
    // ABI safety: arithmetic can release/rebind this header, severing the
    // callback-scoped logical capability over caller/selected storage.
    if (destination->temporary_external_view)
        return invalid_argument("temporary Mat cannot be an arithmetic destination");
    try {
        dense_multiply(left->value, right->value, destination->value);
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status opencv_core_umat_multiply_into(
    const opencv_core_umat_handle *left, const opencv_core_umat_handle *right,
    opencv_core_umat_handle *destination) {
    clear_error();
    if (!left || !right || !destination)
        return invalid_argument("null multiplication operand or destination UMat");
    try {
        dense_multiply(left->value, right->value, destination->value);
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status
opencv_core_mat_add(const opencv_core_mat_handle *left,
                    const opencv_core_mat_handle *right,
                    opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    if (left == nullptr || right == nullptr) {
        return invalid_argument("Mat operand handles must not be null");
    }

    try {
        cv::Mat sum;
        dense_add_or_subtract(left->value, right->value, sum, false);
        *out_mat = new opencv_core_mat_handle(sum);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_subtract(const opencv_core_mat_handle *left,
                         const opencv_core_mat_handle *right,
                         opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    if (left == nullptr || right == nullptr) {
        return invalid_argument("Mat operand handles must not be null");
    }

    try {
        cv::Mat difference;
        dense_add_or_subtract(left->value, right->value, difference, true);
        *out_mat = new opencv_core_mat_handle(difference);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_multiply(const opencv_core_mat_handle *left,
                         const opencv_core_mat_handle *right,
                         opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    if (left == nullptr || right == nullptr) {
        return invalid_argument("Mat operand handles must not be null");
    }

    try {
        cv::Mat product;
        dense_multiply(left->value, right->value, product);
        *out_mat = new opencv_core_mat_handle(product);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

// OpenCV 4.x exposes CV_16F Mat storage/conversion but the supported
// 4.x Divide dispatch tables do not implement CV_16F arithmetic
// (HAL div kernels stop at 8u/8s/16u/16s/32s/32f/64f). OpenCV 5.x
// provides native div16f, so use native half division there and
// widen only on older supported versions. Native execution is used
// only while it satisfies the binding's Float32-to-Float16 result
// model. This is OpenCV operation support, not CPU FP16 feature
// detection.
extern "C++" {
template <typename Dense>
static void divide_float16(const Dense &left, const Dense &right,
                           Dense &result) {
#if CV_VERSION_MAJOR >= 5
    cv::divide(left, right, result, 1.0, -1);
#else
    Dense left32;
    Dense right32;
    Dense result32;
    left.convertTo(left32, CV_32F);
    right.convertTo(right32, CV_32F);
    cv::divide(left32, right32, result32, 1.0, -1);
    result32.convertTo(result, CV_16F);
#endif
}
template <typename Dense>
static void dense_divide(const Dense &left, const Dense &right,
                         Dense &result) {
    // ABI safety: OpenCV 5 can create a 0-D output for default-empty
    // operands and fail in getContinuousSize2D.
    // ABI safety: UMat divide's OpenCV 4.10 OpenCL width prediction can
    // dereference typed empty storage before falling back to the CPU.
    if (dense_compatible_empty_mix(left, right) ||
        (std::is_same<Dense, cv::UMat>::value && left.empty() &&
         right.empty())) {
        make_empty_arithmetic_result(left, right, result);
    } else if (left.depth() == CV_16F) {
        divide_float16(left, right, result);
    } else {
        cv::divide(left, right, result, 1.0, -1);
    }
}
}

opencv_core_status
opencv_core_mat_divide(const opencv_core_mat_handle *left,
                       const opencv_core_mat_handle *right,
                       opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    if (left == nullptr || right == nullptr) {
        return invalid_argument("Mat operand handles must not be null");
    }

    try {
        cv::Mat quotient;
        dense_divide(left->value, right->value, quotient);
        *out_mat = new opencv_core_mat_handle(quotient);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status opencv_core_mat_divide_into(
    const opencv_core_mat_handle *left, const opencv_core_mat_handle *right,
    opencv_core_mat_handle *destination) {
    clear_error();
    if (!left || !right || !destination)
        return invalid_argument("null division operand or destination Mat");
    // ABI safety: arithmetic can release/rebind this header, severing the
    // callback-scoped logical capability over caller/selected storage.
    if (destination->temporary_external_view)
        return invalid_argument("temporary Mat cannot be an arithmetic destination");
    try {
        dense_divide(left->value, right->value, destination->value);
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status opencv_core_umat_divide_into(
    const opencv_core_umat_handle *left, const opencv_core_umat_handle *right,
    opencv_core_umat_handle *destination) {
    clear_error();
    if (!left || !right || !destination)
        return invalid_argument("null division operand or destination UMat");
    try {
        dense_divide(left->value, right->value, destination->value);
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

// OpenCV 4.x exposes CV_16F Mat storage/conversion but its absdiff dispatch
// tables do not implement CV_16F arithmetic. OpenCV 5.x provides native
// Float16 absdiff, so use it there and widen only on older supported versions.
// Native execution is used only while it satisfies the binding's
// Float32-to-Float16 result model. This is OpenCV operation support, not CPU
// FP16 feature detection.
extern "C++" {
template <typename Dense>
static void abs_diff_float16(const Dense &left, const Dense &right,
                             Dense &result) {
#if CV_VERSION_MAJOR >= 5
    cv::absdiff(left, right, result);
#else
    Dense left32;
    Dense right32;
    Dense result32;
    left.convertTo(left32, CV_32F);
    right.convertTo(right32, CV_32F);
    cv::absdiff(left32, right32, result32);
    result32.convertTo(result, CV_16F);
#endif
}
// OpenCV compatibility: |a - b| is never negative zero, but several native
// absdiff kernels return -0 for one operand order of a +0/-0 pair because
// their scalar code computes (a > b ? a - b : b - a) or (a >= b ? ...):
//   * OpenCV 5.1's elementwise engine scalar kernel (CV_16F/32F/64F, every
//     row narrower than the vector body; CORE-COMPAT-510-001 native probes);
//   * the ARM carotene HAL absdiff32f scalar remainder (hal/carotene/src/
//     absdiff.cpp), used by every OpenCV version built with carotene, e.g.
//     the pinned Homebrew 5.0.0_12 ARM64 lane (CORE-COMPAT-510-001-R1), for
//     the columns after the last 2-float NEON chunk; Float16 widened to
//     Float32 on OpenCV 4.x inherits it.
// The correction therefore applies on every supported version. It rewrites
// only elements whose bit pattern is exactly negative zero, using integer
// comparison so it is independent of the floating-point environment
// (rounding mode, flush-to-zero, denormals-are-zero, signaling NaN): finite
// values, subnormals, infinities and NaN payloads stay bit-identical. Adding
// +0 (the previous correction) is not exact under round-toward-negative or
// flush-to-zero, so it is no longer used. This is not public semantic
// validation.
// Branchless integer select over a span; compilers vectorize it.
template <typename Bits>
static void clear_negative_zero_span(uchar *data, size_t count) {
    constexpr Bits negative_zero = Bits(Bits(1) << (sizeof(Bits) * 8 - 1));
    for (size_t index = 0; index < count; ++index) {
        Bits bits;
        std::memcpy(&bits, data + index * sizeof(Bits), sizeof bits);
        bits = bits == negative_zero ? Bits(0) : bits;
        std::memcpy(data + index * sizeof(Bits), &bits, sizeof bits);
    }
}
template <typename Bits> static void clear_negative_zero(cv::Mat &result) {
    const size_t channels = static_cast<size_t>(result.channels());
    if (result.isContinuous()) {
        // One flat span, split across OpenCV's parallel backend.
        const size_t count = result.total() * channels;
        constexpr size_t chunk = 1 << 16;
        const int chunks = static_cast<int>((count + chunk - 1) / chunk);
        uchar *data = result.data;
        cv::parallel_for_(cv::Range(0, chunks), [&](const cv::Range &range) {
            for (int c = range.start; c < range.end; ++c) {
                const size_t first = static_cast<size_t>(c) * chunk;
                clear_negative_zero_span<Bits>(data + first * sizeof(Bits),
                                               std::min(chunk, count - first));
            }
        });
    } else if (result.dims == 2) {
        // Noncontiguous Region: each row separately, never padding bytes.
        const size_t count = static_cast<size_t>(result.cols) * channels;
        cv::parallel_for_(cv::Range(0, result.rows), [&](const cv::Range &range) {
            for (int row = range.start; row < range.end; ++row)
                clear_negative_zero_span<Bits>(result.ptr(row), count);
        });
    } else {
        const cv::Mat *arrays[] = {&result, nullptr};
        uchar *planes[1] = {nullptr};
        // N-dimensional noncontiguous: every element of every plane.
        cv::NAryMatIterator iterator(arrays, planes, 1);
        const size_t count = iterator.size * channels;
        for (size_t plane = 0; plane < iterator.nplanes; ++plane, ++iterator)
            clear_negative_zero_span<Bits>(planes[0], count);
    }
}
static void clear_negative_zero_host(cv::Mat &result) {
    switch (result.depth()) {
    case CV_16F: clear_negative_zero<uint16_t>(result); break;
    case CV_32F: clear_negative_zero<uint32_t>(result); break;
    case CV_64F: clear_negative_zero<uint64_t>(result); break;
    default: break;
    }
}
static bool abs_diff_float_result(int depth) {
    return depth == CV_16F || depth == CV_32F || depth == CV_64F;
}
static void canonicalize_abs_diff_zero(cv::Mat &result) {
    if (!result.empty() && abs_diff_float_result(result.depth()))
        clear_negative_zero_host(result);
}
static void canonicalize_abs_diff_zero(cv::UMat &result) {
    const int depth = result.depth();
    if (result.empty() || !abs_diff_float_result(depth)) return;
    // With OpenCL genuinely active, keep the pass on the device when the
    // device compares the result depth with denormals honored: compare(x, 0,
    // EQ) then selects exactly +0 and -0, and setTo writes +0 bits. Float16
    // (no compare kernel on OpenCV 4.x) and devices without denormal support
    // for the depth use the exact host integer pass instead.
    if (depth != CV_16F && cv::ocl::useOpenCL()) {
        const cv::ocl::Device &device = cv::ocl::Device::getDefault();
        const int fp_config = depth == CV_32F ? device.singleFPConfig()
                                              : device.doubleFPConfig();
        if (fp_config & cv::ocl::Device::FP_DENORM) {
            cv::UMat flat = result.reshape(1);
            cv::UMat zero_mask;
            cv::compare(flat, cv::Scalar::all(0.0), zero_mask, cv::CMP_EQ);
            flat.setTo(cv::Scalar::all(0.0), zero_mask);
            return;
        }
    }
    cv::Mat host = result.getMat(cv::ACCESS_RW);
    clear_negative_zero_host(host);
}

template <typename Dense>
static void dense_abs_diff(const Dense &left, const Dense &right,
                           Dense &result) {
    // ABI safety: OpenCV 4.10 UMat absdiff OpenCL vector-width prediction
    // dereferences empty storage even when no OpenCL device is available.
    if (std::is_same<Dense, cv::UMat>::value && left.empty() && right.empty()) {
        make_empty_arithmetic_result(left, right, result);
    } else if (left.depth() == CV_16F) {
        abs_diff_float16(left, right, result);
        canonicalize_abs_diff_zero(result);
    } else {
        cv::absdiff(left, right, result);
        canonicalize_abs_diff_zero(result);
    }
}
}

// OpenCV 4.1 through 5.0 expose CPU scaleAdd kernels only for CV_32F and
// CV_64F, not CV_16F. Float16 therefore widens both operands to Float32,
// narrows scale to Float32 so the coefficient reaching the Float32 kernel
// is exact, uses OpenCV's optimized cv::scaleAdd, and narrows the result
// back to CV_16F. OpenCV is intentionally allowed to use SIMD multiply-add,
// including fused multiply-add depending on architecture and CPU dispatch.
// Exact Float16 result bits are therefore not promised to be invariant
// across SIMD width, FMA capability, or scalar-tail placement; this is
// normal optimized floating-point behavior.
extern "C++" {
template <typename Dense>
static void scale_add_float16(const Dense &left, double scale,
                              const Dense &right, Dense &result) {
    Dense left32;
    Dense right32;
    Dense result32;
    left.convertTo(left32, CV_32F);
    right.convertTo(right32, CV_32F);

    // ABI safety: default-empty and typed 0x0 CV_16F sources convert to empty
    // CV_32F storage. OpenCV 5 scaleAdd output creation can build a 0-D
    // scalar destination and throw in getContinuousSize2D.
    if (left32.empty()) {
        result.release();
        return;
    }

    const float scale32 = static_cast<float>(scale);
    cv::scaleAdd(left32, static_cast<double>(scale32), right32, result32);
    result32.convertTo(result, CV_16F);
}

// OpenCV 4.x exposes CV_16F Mat storage/conversion but the supported
// 4.x addWeighted dispatch tables do not implement CV_16F arithmetic
// (the CV_16F slot is null after 8u/8s/16u/16s/32s/32f/64f). OpenCV 5.x
// provides native addWeighted16f, so use native half arithmetic there
// and widen only on older supported versions. OpenCV is intentionally
// allowed to use SIMD and fused multiply-add depending on architecture
// and CPU dispatch. Exact Float16 result bits are therefore not promised
// to be invariant across OpenCV version, SIMD width, FMA capability, or
// scalar-tail placement. This is OpenCV operation support, not CPU FP16
// feature detection.
template <typename Dense>
static void add_weighted_float16(const Dense &left, double alpha,
                                 const Dense &right, double beta,
                                 double gamma, Dense &result) {
#if CV_VERSION_MAJOR >= 5
    cv::addWeighted(left, alpha, right, beta, gamma, result, -1);
#else
    Dense left32;
    Dense right32;
    Dense result32;
    left.convertTo(left32, CV_32F);
    right.convertTo(right32, CV_32F);

    // ABI safety: default-empty and typed 0x0 CV_16F sources convert to empty
    // CV_32F storage. Passing those empty headers into addWeighted can construct
    // a 0-D scalar destination and then throw in getContinuousSize2D.
    if (left32.empty()) {
        result.release();
        return;
    }

    cv::addWeighted(left32, alpha, right32, beta, gamma, result32, -1);
    result32.convertTo(result, CV_16F);
#endif
}

template <typename Dense>
static void dense_add_weighted(const Dense &left, double alpha,
                               const Dense &right, double beta, double gamma,
                               Dense &result) {
    // ABI safety: OpenCV 4.10 UMat addWeighted OpenCL vector-width prediction
    // dereferences empty storage, even without an OpenCL device.
    if (std::is_same<Dense, cv::UMat>::value && left.empty() && right.empty())
        make_empty_arithmetic_result(left, right, result);
    else if (left.depth() == CV_16F)
        add_weighted_float16(left, alpha, right, beta, gamma, result);
    else
        cv::addWeighted(left, alpha, right, beta, gamma, result, -1);
}

template <typename Dense>
static void dense_scale_add(const Dense &left, double scale,
                            const Dense &right, Dense &result) {
    // ABI safety: OpenCV 4.10 UMat scaleAdd routes empty storage through
    // addWeighted, whose OpenCL vector-width prediction dereferences it.
    if (std::is_same<Dense, cv::UMat>::value && left.empty() && right.empty())
        make_empty_arithmetic_result(left, right, result);
    else if (left.depth() == CV_16F)
        scale_add_float16(left, scale, right, result);
    else
        cv::scaleAdd(left, scale, right, result);
}
}

opencv_core_status
opencv_core_mat_abs_diff(const opencv_core_mat_handle *left,
                         const opencv_core_mat_handle *right,
                         opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    if (left == nullptr || right == nullptr) {
        return invalid_argument("Mat operand handles must not be null");
    }

    try {
        cv::Mat difference;
        dense_abs_diff(left->value, right->value, difference);
        *out_mat = new opencv_core_mat_handle(difference);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status opencv_core_mat_abs_diff_into(
    const opencv_core_mat_handle *left, const opencv_core_mat_handle *right,
    opencv_core_mat_handle *destination) {
    clear_error();
    if (!left || !right || !destination)
        return invalid_argument("null absolute-difference operand or destination Mat");
    // ABI safety: native output handling may release/rebind this header,
    // severing the callback-scoped capability over caller/selected storage.
    if (destination->temporary_external_view)
        return invalid_argument("temporary Mat cannot be an arithmetic destination");
    try {
        dense_abs_diff(left->value, right->value, destination->value);
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status opencv_core_umat_abs_diff_into(
    const opencv_core_umat_handle *left, const opencv_core_umat_handle *right,
    opencv_core_umat_handle *destination) {
    clear_error();
    if (!left || !right || !destination)
        return invalid_argument("null absolute-difference operand or destination UMat");
    try {
        dense_abs_diff(left->value, right->value, destination->value);
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status
opencv_core_mat_add_weighted(const opencv_core_mat_handle *left, double alpha,
                             const opencv_core_mat_handle *right, double beta,
                             double gamma, opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    if (left == nullptr || right == nullptr) {
        return invalid_argument("Mat operand handles must not be null");
    }

    try {
        cv::Mat weighted_sum;
        dense_add_weighted(left->value, alpha, right->value, beta, gamma,
                           weighted_sum);
        *out_mat = new opencv_core_mat_handle(weighted_sum);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_scale_add(const opencv_core_mat_handle *left, double scale,
                          const opencv_core_mat_handle *right,
                          opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    if (left == nullptr || right == nullptr) {
        return invalid_argument("Mat operand handles must not be null");
    }

    try {
        cv::Mat scaled_sum;
        dense_scale_add(left->value, scale, right->value, scaled_sum);
        *out_mat = new opencv_core_mat_handle(scaled_sum);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status opencv_core_mat_add_weighted_into(
    const opencv_core_mat_handle *left, double alpha,
    const opencv_core_mat_handle *right, double beta, double gamma,
    opencv_core_mat_handle *destination) {
    clear_error();
    if (!left || !right || !destination)
        return invalid_argument("null weighted operand or destination Mat");
    // ABI safety: native output creation may release/rebind this header,
    // severing the callback-scoped capability over external/selected storage.
    if (destination->temporary_external_view)
        return invalid_argument("temporary Mat cannot be an arithmetic destination");
    try {
        dense_add_weighted(left->value, alpha, right->value, beta, gamma,
                           destination->value);
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status opencv_core_umat_add_weighted_into(
    const opencv_core_umat_handle *left, double alpha,
    const opencv_core_umat_handle *right, double beta, double gamma,
    opencv_core_umat_handle *destination) {
    clear_error();
    if (!left || !right || !destination)
        return invalid_argument("null weighted operand or destination UMat");
    try {
        dense_add_weighted(left->value, alpha, right->value, beta, gamma,
                           destination->value);
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status opencv_core_mat_scale_add_into(
    const opencv_core_mat_handle *left, double scale,
    const opencv_core_mat_handle *right, opencv_core_mat_handle *destination) {
    clear_error();
    if (!left || !right || !destination)
        return invalid_argument("null scale-add operand or destination Mat");
    // ABI safety: native output creation may release/rebind this header,
    // severing the callback-scoped capability over external/selected storage.
    if (destination->temporary_external_view)
        return invalid_argument("temporary Mat cannot be an arithmetic destination");
    try {
        dense_scale_add(left->value, scale, right->value, destination->value);
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status opencv_core_umat_scale_add_into(
    const opencv_core_umat_handle *left, double scale,
    const opencv_core_umat_handle *right, opencv_core_umat_handle *destination) {
    clear_error();
    if (!left || !right || !destination)
        return invalid_argument("null scale-add operand or destination UMat");
    try {
        dense_scale_add(left->value, scale, right->value, destination->value);
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

// OpenCV 4.x has no CV_16F min/max kernels: its min/max dispatch tables end
// with a null CV_16F slot. OpenCV 5.x supplies native min16f/max16f. The same
// Float32-model conformance tests run on both paths, including special values.
enum class min_max_operation { minimum, maximum };

extern "C++" {
template <typename Dense>
static void min_max_float16(const Dense &left, const Dense &right,
                            Dense &result, min_max_operation operation) {
#if CV_VERSION_MAJOR >= 5
    if (operation == min_max_operation::minimum) {
        cv::min(left, right, result);
    } else {
        cv::max(left, right, result);
    }
#else
    Dense left32;
    Dense right32;
    Dense result32;
    left.convertTo(left32, CV_32F);
    right.convertTo(right32, CV_32F);
    if (operation == min_max_operation::minimum) {
        cv::min(left32, right32, result32);
    } else {
        cv::max(left32, right32, result32);
    }
    result32.convertTo(result, CV_16F);
#endif
}
template <typename Dense>
static void dense_min_max(const Dense &left, const Dense &right,
                          Dense &result, min_max_operation operation) {
    // ABI safety: OpenCV 5 creates a 0-D output for default-empty operands
    // and fails in getContinuousSize2D due to mismatched totals.
    // ABI safety: cv::min/max UMat OpenCL width prediction dereferences
    // empty typed UMat storage even for a typed 0x0 pair on OpenCV 4.10.
    if (dense_compatible_empty_mix(left, right) ||
        (std::is_same<Dense, cv::UMat>::value && left.empty() &&
         right.empty())) {
        make_empty_arithmetic_result(left, right, result);
    } else if (left.depth() == CV_16F) {
        min_max_float16(left, right, result, operation);
    } else if (operation == min_max_operation::minimum) {
        cv::min(left, right, result);
    } else {
        cv::max(left, right, result);
    }
}
}

opencv_core_status
opencv_core_mat_minimum(const opencv_core_mat_handle *left,
                        const opencv_core_mat_handle *right,
                        opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    if (left == nullptr || right == nullptr) {
        return invalid_argument("Mat operand handles must not be null");
    }

    try {
        cv::Mat result;
        dense_min_max(left->value, right->value, result,
                      min_max_operation::minimum);
        *out_mat = new opencv_core_mat_handle(result);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_maximum(const opencv_core_mat_handle *left,
                        const opencv_core_mat_handle *right,
                        opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    if (left == nullptr || right == nullptr) {
        return invalid_argument("Mat operand handles must not be null");
    }

    try {
        cv::Mat result;
        dense_min_max(left->value, right->value, result,
                      min_max_operation::maximum);
        *out_mat = new opencv_core_mat_handle(result);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status opencv_core_mat_minimum_into(
    const opencv_core_mat_handle *left, const opencv_core_mat_handle *right,
    opencv_core_mat_handle *destination) {
    clear_error();
    if (!left || !right || !destination)
        return invalid_argument("null minimum operand or destination Mat");
    // ABI safety: native output creation may release/rebind this header,
    // severing the callback-scoped capability over external/selected storage.
    if (destination->temporary_external_view)
        return invalid_argument("temporary Mat cannot be an arithmetic destination");
    try {
        dense_min_max(left->value, right->value, destination->value,
                      min_max_operation::minimum);
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status opencv_core_mat_maximum_into(
    const opencv_core_mat_handle *left, const opencv_core_mat_handle *right,
    opencv_core_mat_handle *destination) {
    clear_error();
    if (!left || !right || !destination)
        return invalid_argument("null maximum operand or destination Mat");
    // ABI safety: native output creation may release/rebind this header,
    // severing the callback-scoped capability over external/selected storage.
    if (destination->temporary_external_view)
        return invalid_argument("temporary Mat cannot be an arithmetic destination");
    try {
        dense_min_max(left->value, right->value, destination->value,
                      min_max_operation::maximum);
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status opencv_core_umat_minimum_into(
    const opencv_core_umat_handle *left, const opencv_core_umat_handle *right,
    opencv_core_umat_handle *destination) {
    clear_error();
    if (!left || !right || !destination)
        return invalid_argument("null minimum operand or destination UMat");
    try {
        dense_min_max(left->value, right->value, destination->value,
                      min_max_operation::minimum);
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status opencv_core_umat_maximum_into(
    const opencv_core_umat_handle *left, const opencv_core_umat_handle *right,
    opencv_core_umat_handle *destination) {
    clear_error();
    if (!left || !right || !destination)
        return invalid_argument("null maximum operand or destination UMat");
    try {
        dense_min_max(left->value, right->value, destination->value,
                      min_max_operation::maximum);
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

// Typed C entry points share native execution while preserving distinct
// opaque handle ownership. No InputArray proxy survives a native call.
extern "C++" {
template <typename Handle, typename Operation>
static opencv_core_status publish_dense_arithmetic(
    const Handle *left, const Handle *right, Handle **out,
    Operation operation) {
    clear_error();
    if (out == nullptr) return invalid_argument("out must not be null");
    *out = nullptr;
    if (left == nullptr || right == nullptr)
        return invalid_argument("UMat operand handles must not be null");
    try {
        cv::UMat result;
        operation(left->value, right->value, result);
        std::unique_ptr<Handle> owned(new Handle(result));
        *out = owned.release();
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}
}

#define OPENCV_CORE_UMAT_BINARY(NAME, EXPR)                                 \
opencv_core_status opencv_core_umat_##NAME(                                  \
    const opencv_core_umat_handle *left,                                     \
    const opencv_core_umat_handle *right,                                    \
    opencv_core_umat_handle **out) {                                         \
    return publish_dense_arithmetic(left, right, out,                       \
        [](const cv::UMat &a, const cv::UMat &b, cv::UMat &dst) { EXPR; });   \
}

OPENCV_CORE_UMAT_BINARY(add, dense_add_or_subtract(a, b, dst, false))
OPENCV_CORE_UMAT_BINARY(subtract, dense_add_or_subtract(a, b, dst, true))
OPENCV_CORE_UMAT_BINARY(multiply, dense_multiply(a, b, dst))
OPENCV_CORE_UMAT_BINARY(divide, dense_divide(a, b, dst))
OPENCV_CORE_UMAT_BINARY(abs_diff, dense_abs_diff(a, b, dst))
OPENCV_CORE_UMAT_BINARY(minimum,
                        dense_min_max(a, b, dst, min_max_operation::minimum))
OPENCV_CORE_UMAT_BINARY(maximum,
                        dense_min_max(a, b, dst, min_max_operation::maximum))

#undef OPENCV_CORE_UMAT_BINARY

opencv_core_status opencv_core_umat_add_weighted(
    const opencv_core_umat_handle *left, double alpha,
    const opencv_core_umat_handle *right, double beta, double gamma,
    opencv_core_umat_handle **out) {
    return publish_dense_arithmetic(left, right, out,
        [=](const cv::UMat &a, const cv::UMat &b, cv::UMat &dst) {
            dense_add_weighted(a, alpha, b, beta, gamma, dst);
        });
}

opencv_core_status opencv_core_umat_scale_add(
    const opencv_core_umat_handle *left, double scale,
    const opencv_core_umat_handle *right, opencv_core_umat_handle **out) {
    return publish_dense_arithmetic(left, right, out,
        [=](const cv::UMat &a, const cv::UMat &b, cv::UMat &dst) {
            dense_scale_add(a, scale, b, dst);
        });
}

extern "C++" {
enum class bitwise_operation { bit_and, bit_or, bit_xor };

static void make_empty_dense_like(const cv::Mat &source, cv::Mat &dst) {
    if (source.dims == 0) dst.release();
    else dst = cv::Mat(0, 0, source.type());
}

static bool bitwise_empty_bypass(const cv::Mat &a, const cv::Mat &b,
                                  const cv::Mat *mask) {
    // Empty compatibility: OpenCV 5's matching typed-0x0 Mat fast path
    // dispatches a zero-work byte kernel. The hosted macOS ARM64 native HAL
    // returns -1 for and8u rather than accepting that invocation. Avoid native
    // execution when there are no source elements; retain empty metadata below.
    return a.empty() && b.empty() && (mask == nullptr || mask->empty());
}
static bool bitwise_empty_bypass(const cv::UMat &a, const cv::UMat &b,
                                  const cv::UMat *mask) {
    // ABI safety: OpenCV 4.10's ocl_binary_op calls
    // checkOptimalVectorWidth on null typed-0x0 UMat storage before its CPU
    // fallback, dereferencing an invalid buffer even without a usable GPU.
    return a.empty() && b.empty() && (mask == nullptr || mask->empty());
}

// OpenCV compatibility: OpenCV 4.x-5.0 binary_op zero-filled a destination
// it (re)allocated for a masked bitwise operation, so unselected elements of
// a new result are zero, as the Ada contract documents. OpenCV 5.1's
// bitwise_op_ocl (taken for UMat while OpenCL is active) creates the output
// without that fill, leaving unselected elements uninitialized
// (CORE-COMPAT-510-001 native probe: masked fresh UMat bitwise_and mismatches
// only with OpenCL active on 5.1). Reproduce 5.0's own reallocate-and-zero
// step before the native call. Compatible destinations are not touched, so
// their unselected elements keep their values.
static void zero_reallocated_masked_output(const cv::Mat &, cv::Mat &) {}
static void zero_reallocated_masked_output(const cv::UMat &source,
                                           cv::UMat &dst) {
#if CV_VERSION_MAJOR > 5 || (CV_VERSION_MAJOR == 5 && CV_VERSION_MINOR >= 1)
    if (source.empty() ||
        (dst.dims == source.dims && dst.type() == source.type() &&
         dst.size == source.size)) {
        return;
    }
    // Rebind to a fresh, independently owned zero buffer before assigning,
    // exactly as native create() would: the old header storage (which may be
    // shared with an operand or mask view) is released, never written.
    cv::UMat fresh(source.dims, source.size.p, source.type());
    fresh.setTo(cv::Scalar::all(0));
    dst = fresh;
#else
    (void)source;
    (void)dst;
#endif
}

template <typename Dense>
static void dense_bitwise_binary(const Dense &a, const Dense &b, Dense &dst,
                                 bitwise_operation operation,
                                 const Dense *mask = nullptr) {
    // ABI safety: OpenCV 5 creates a 0-D scalar destination for a
    // default-empty input and then accesses mismatched source/destination
    // totals in getContinuousSize2D.
    if ((a.empty() && b.empty() && (a.dims == 0 || b.dims == 0) &&
         (mask == nullptr || mask->empty())) ||
        bitwise_empty_bypass(a, b, mask)) {
        if (mask || (a.dims != 0 && b.dims != 0)) {
            // Masked output follows Left. Unmasked typed/typed output follows
            // the source too, not Mat release()'s old destination type.
            make_empty_dense_like(a, dst);
        } else {
            make_empty_arithmetic_result(a, b, dst);
        }
        return;
    }
    if (mask) zero_reallocated_masked_output(a, dst);
    switch (operation) {
    case bitwise_operation::bit_and:
        if (mask) cv::bitwise_and(a, b, dst, *mask);
        else cv::bitwise_and(a, b, dst);
        break;
    case bitwise_operation::bit_or:
        if (mask) cv::bitwise_or(a, b, dst, *mask);
        else cv::bitwise_or(a, b, dst);
        break;
    case bitwise_operation::bit_xor:
        if (mask) cv::bitwise_xor(a, b, dst, *mask);
        else cv::bitwise_xor(a, b, dst);
        break;
    }
}

template <typename Dense>
static void dense_bitwise_not(const Dense &source, Dense &dst,
                              const Dense *mask = nullptr) {
    // ABI safety: OpenCV 5's default-empty destination becomes a 0-D
    // scalar with a mismatched total in getContinuousSize2D.
    if ((source.empty() && bitwise_empty_bypass(source, source, mask)) ||
        (source.empty() && (source.dims == 0 ||
        (mask && mask->empty() && mask->dims == 0)))) {
        make_empty_dense_like(source, dst);
        return;
    }
    if (mask) zero_reallocated_masked_output(source, dst);
    if (mask) cv::bitwise_not(source, dst, *mask);
    else cv::bitwise_not(source, dst);
}

static void mask_range_alias_preflight(const cv::Mat &, const cv::Mat &) {}
static void mask_range_alias_preflight(const cv::UMat &source,
                                       const cv::UMat &dst) {
    // ABI safety: exact UMat output creation precedes source acquisition in
    // OpenCL inRange; rebinding/mutation invalidates the source seen there,
    // unlike CPU acquisition order. Reject before either native path begins.
    if (&source == &dst)
        CV_Error(cv::Error::StsBadArg,
                 "In_Range cannot use its exact source UMat as destination");
}
static void mask_compare_alias_preflight(const cv::Mat &, const cv::Mat &,
                                         const cv::Mat &) {}
static void mask_compare_alias_preflight(const cv::UMat &a, const cv::UMat &b,
                                         const cv::UMat &dst) {
    // ABI safety: exact type-changing UMat output creation can invalidate
    // mapped source ownership on CPU or mutate the source acquired later by
    // OpenCL Compare. UInt8 output does not require a depth-changing rebind.
    if ((&a == &dst && a.depth() != CV_8U) ||
        (&b == &dst && b.depth() != CV_8U))
        CV_Error(cv::Error::StsBadArg,
                 "Compare cannot change the depth of an exact source UMat");
}

template <typename Dense>
static void dense_in_range_scalar(const Dense &source, const cv::Scalar &lower,
                                  const cv::Scalar &upper, Dense &dst) {
    mask_range_alias_preflight(source, dst);
#if CV_VERSION_MAJOR < 5
    // ABI safety: OpenCV 4.x CPU fallback calls a null Float16 inRange
    // dispatch entry. Reject before native output creation or OpenCL admission.
    if (source.depth() == CV_16F)
        CV_Error(cv::Error::StsUnsupportedFormat,
                 "Float16 In_Range requires OpenCV 5.0 or newer");
#endif
    cv::inRange(source, lower, upper, dst);
}

template <typename Dense>
static void dense_compare(const Dense &a, const Dense &b, int kind, Dense &dst) {
    mask_compare_alias_preflight(a, b, dst);
#if CV_VERSION_MAJOR < 5
    // ABI safety: OpenCV 4.x has no Float16 compare dispatch entry; 4.1
    // invokes that null pointer. CPU fallback must be safe on every device.
    if (a.depth() == CV_16F || b.depth() == CV_16F)
        CV_Error(cv::Error::StsUnsupportedFormat,
                 "Float16 Compare requires OpenCV 5.0 or newer");
#endif
    cv::compare(a, b, dst, kind);
}

template <typename Handle, typename Operation>
static opencv_core_status publish_dense_unary(const Handle *source,
                                               Handle **out, Operation operation) {
    clear_error();
    if (!out) return invalid_argument("out must not be null");
    *out = nullptr;
    if (!source) return invalid_argument("source handle must not be null");
    try {
        using Dense = decltype(source->value);
        Dense result;
        operation(source->value, result);
        std::unique_ptr<Handle> owned(new Handle(result));
        *out = owned.release();
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

template <typename Handle, typename Operation>
static opencv_core_status publish_dense_math_pair(const Handle *left,
    const Handle *right, uint8_t degrees, Handle **first, Handle **second,
    Operation operation) {
    clear_error();
    if (first) *first = nullptr;
    if (second) *second = nullptr;
    if (!first || !second) return invalid_argument("outputs must not be null");
    if (first == second) return invalid_argument("outputs must be distinct");
    if (!left || !right) return invalid_argument("inputs must not be null");
    if (degrees > 1) return invalid_argument("angle flag must be 0 or 1");
    try {
        using Dense = decltype(left->value);
        Dense a, b;
        operation(left->value, right->value, a, b, degrees != 0);
        std::unique_ptr<Handle> owned_a(new Handle(a));
        std::unique_ptr<Handle> owned_b(new Handle(b));
        *first = owned_a.release();
        *second = owned_b.release();
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

template <typename Handle, typename Operation>
static opencv_core_status publish_dense_masked(const Handle *left,
    const Handle *right, const Handle *mask, Handle **out, Operation operation) {
    clear_error();
    if (!out) return invalid_argument("out must not be null");
    *out = nullptr;
    if (!left || !right || !mask)
        return invalid_argument("operand or mask handle must not be null");
    try {
        using Dense = decltype(left->value);
        Dense result;
        operation(left->value, right->value, mask->value, result);
        std::unique_ptr<Handle> owned(new Handle(result));
        *out = owned.release();
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}
}

extern "C++" {
static bool bitwise_temporary_destination(const opencv_core_mat_handle *dst) {
    // ABI safety: output creation may release/rebind the header and sever
    // the callback-scoped capability over external/selected backing storage.
    return dst->temporary_external_view;
}
static bool bitwise_temporary_destination(const opencv_core_umat_handle *) {
    return false;
}
}

#define OPENCV_CORE_BITWISE_INTO(KIND, NAME, OP)                         \
opencv_core_status opencv_core_##KIND##_bitwise_##NAME##_into(           \
    const opencv_core_##KIND##_handle *left,                            \
    const opencv_core_##KIND##_handle *right,                           \
    opencv_core_##KIND##_handle *destination) {                        \
    clear_error();                                                    \
    if (!left || !right || !destination)                              \
        return invalid_argument("null bitwise operand or destination"); \
    if (bitwise_temporary_destination(destination))                   \
        return invalid_argument("temporary Mat cannot be a destination"); \
    try {                                                            \
        dense_bitwise_binary(left->value, right->value,                \
                             destination->value, bitwise_operation::OP); \
        return OPENCV_CORE_OK;                                        \
    } catch (...) { return translate_current_exception(); }           \
}                                                                    \
opencv_core_status opencv_core_##KIND##_bitwise_##NAME##_masked_into(   \
    const opencv_core_##KIND##_handle *left,                            \
    const opencv_core_##KIND##_handle *right,                           \
    const opencv_core_##KIND##_handle *mask,                            \
    opencv_core_##KIND##_handle *destination) {                        \
    clear_error();                                                    \
    if (!left || !right || !mask || !destination)                      \
        return invalid_argument("null bitwise operand, mask or destination"); \
    if (bitwise_temporary_destination(destination))                   \
        return invalid_argument("temporary Mat cannot be a destination"); \
    try {                                                            \
        dense_bitwise_binary(left->value, right->value, destination->value, \
                             bitwise_operation::OP, &mask->value);    \
        return OPENCV_CORE_OK;                                        \
    } catch (...) { return translate_current_exception(); }           \
}
OPENCV_CORE_BITWISE_INTO(mat, and, bit_and)
OPENCV_CORE_BITWISE_INTO(mat, or, bit_or)
OPENCV_CORE_BITWISE_INTO(mat, xor, bit_xor)
OPENCV_CORE_BITWISE_INTO(umat, and, bit_and)
OPENCV_CORE_BITWISE_INTO(umat, or, bit_or)
OPENCV_CORE_BITWISE_INTO(umat, xor, bit_xor)
#undef OPENCV_CORE_BITWISE_INTO

#define OPENCV_CORE_BITWISE_NOT_INTO(KIND)                              \
opencv_core_status opencv_core_##KIND##_bitwise_not_into(               \
    const opencv_core_##KIND##_handle *source,                          \
    opencv_core_##KIND##_handle *destination) {                        \
    clear_error();                                                    \
    if (!source || !destination)                                      \
        return invalid_argument("null bitwise source or destination"); \
    if (bitwise_temporary_destination(destination))                   \
        return invalid_argument("temporary Mat cannot be a destination"); \
    try {                                                            \
        dense_bitwise_not(source->value, destination->value);         \
        return OPENCV_CORE_OK;                                        \
    } catch (...) { return translate_current_exception(); }           \
}                                                                    \
opencv_core_status opencv_core_##KIND##_bitwise_not_masked_into(        \
    const opencv_core_##KIND##_handle *source,                          \
    const opencv_core_##KIND##_handle *mask,                            \
    opencv_core_##KIND##_handle *destination) {                        \
    clear_error();                                                    \
    if (!source || !mask || !destination)                             \
        return invalid_argument("null bitwise source, mask or destination"); \
    if (bitwise_temporary_destination(destination))                   \
        return invalid_argument("temporary Mat cannot be a destination"); \
    try {                                                            \
        dense_bitwise_not(source->value, destination->value, &mask->value); \
        return OPENCV_CORE_OK;                                        \
    } catch (...) { return translate_current_exception(); }           \
}
OPENCV_CORE_BITWISE_NOT_INTO(mat)
OPENCV_CORE_BITWISE_NOT_INTO(umat)
#undef OPENCV_CORE_BITWISE_NOT_INTO

opencv_core_status
opencv_core_mat_bitwise_and(const opencv_core_mat_handle *left,
                            const opencv_core_mat_handle *right,
                            opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    if (left == nullptr || right == nullptr) {
        return invalid_argument("Mat operand handles must not be null");
    }

    try {
        // ABI safety: OpenCV 5 bitwise operations create a 0-D scalar
        // destination for default-constructed operands (dims == 0).
        // getContinuousSize2D then throws because source and destination
        // totals do not match. After Ada compatibility checks, publicly
        // compatible empty operands, including a default-empty / typed 0x0
        // mix, produce an independently owned empty result.
        if (is_compatible_empty_mix(left->value, right->value)) {
            return make_default_empty_mat(out_mat);
        }

        cv::Mat result;
        dense_bitwise_binary(left->value, right->value, result,
                             bitwise_operation::bit_and);
        *out_mat = new opencv_core_mat_handle(result);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_bitwise_or(const opencv_core_mat_handle *left,
                           const opencv_core_mat_handle *right,
                           opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    if (left == nullptr || right == nullptr) {
        return invalid_argument("Mat operand handles must not be null");
    }

    try {
        // ABI safety: OpenCV 5 bitwise operations create a 0-D scalar
        // destination for default-constructed operands (dims == 0).
        // getContinuousSize2D then throws because source and destination
        // totals do not match. After Ada compatibility checks, publicly
        // compatible empty operands, including a default-empty / typed 0x0
        // mix, produce an independently owned empty result.
        if (is_compatible_empty_mix(left->value, right->value)) {
            return make_default_empty_mat(out_mat);
        }

        cv::Mat result;
        dense_bitwise_binary(left->value, right->value, result,
                             bitwise_operation::bit_or);
        *out_mat = new opencv_core_mat_handle(result);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_bitwise_xor(const opencv_core_mat_handle *left,
                            const opencv_core_mat_handle *right,
                            opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    if (left == nullptr || right == nullptr) {
        return invalid_argument("Mat operand handles must not be null");
    }

    try {
        // ABI safety: OpenCV 5 bitwise operations create a 0-D scalar
        // destination for default-constructed operands (dims == 0).
        // getContinuousSize2D then throws because source and destination
        // totals do not match. After Ada compatibility checks, publicly
        // compatible empty operands, including a default-empty / typed 0x0
        // mix, produce an independently owned empty result.
        if (is_compatible_empty_mix(left->value, right->value)) {
            return make_default_empty_mat(out_mat);
        }

        cv::Mat result;
        dense_bitwise_binary(left->value, right->value, result,
                             bitwise_operation::bit_xor);
        *out_mat = new opencv_core_mat_handle(result);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_bitwise_not(const opencv_core_mat_handle *source,
                            opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    if (source == nullptr) {
        return invalid_argument("source Mat handle must not be null");
    }

    try {
        // ABI safety: OpenCV 5 cv::bitwise_not creates a 0-D scalar
        // destination for a default-constructed source (dims == 0).
        // getContinuousSize2D then throws because source and destination
        // totals do not match. The Ada contract accepts this empty case as
        // an independently owned empty result.
        if (is_default_empty_mat(source->value)) {
            return make_default_empty_mat(out_mat);
        }

        cv::Mat result;
        dense_bitwise_not(source->value, result);
        *out_mat = new opencv_core_mat_handle(result);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_bitwise_and_masked(const opencv_core_mat_handle *left,
                                   const opencv_core_mat_handle *right,
                                   const opencv_core_mat_handle *mask,
                                   opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    if (left == nullptr || right == nullptr || mask == nullptr) {
        return invalid_argument("Mat operand and mask handles must not be null");
    }

    try {
        // OpenCV compatibility: OpenCV 5 masked bitwise operations create a
        // 0-D scalar destination for default-constructed operands (dims == 0).
        // getContinuousSize2D then throws because source and destination
        // totals do not match. After Ada compatibility and mask checks,
        // publicly compatible empty operands and masks, including a
        // default-empty / typed 0x0 mix, produce an independently owned empty
        // result whose type follows the operands, not the mask.
        if (is_compatible_empty_mix(left->value, right->value, mask->value)) {
            return make_empty_like(left->value, out_mat);
        }

        cv::Mat result;
        dense_bitwise_binary(left->value, right->value, result,
                             bitwise_operation::bit_and, &mask->value);
        *out_mat = new opencv_core_mat_handle(result);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_bitwise_or_masked(const opencv_core_mat_handle *left,
                                  const opencv_core_mat_handle *right,
                                  const opencv_core_mat_handle *mask,
                                  opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    if (left == nullptr || right == nullptr || mask == nullptr) {
        return invalid_argument("Mat operand and mask handles must not be null");
    }

    try {
        // OpenCV compatibility: OpenCV 5 masked bitwise operations create a
        // 0-D scalar destination for default-constructed operands (dims == 0).
        // getContinuousSize2D then throws because source and destination
        // totals do not match. After Ada compatibility and mask checks,
        // publicly compatible empty operands and masks, including a
        // default-empty / typed 0x0 mix, produce an independently owned empty
        // result whose type follows the operands, not the mask.
        if (is_compatible_empty_mix(left->value, right->value, mask->value)) {
            return make_empty_like(left->value, out_mat);
        }

        cv::Mat result;
        dense_bitwise_binary(left->value, right->value, result,
                             bitwise_operation::bit_or, &mask->value);
        *out_mat = new opencv_core_mat_handle(result);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_bitwise_xor_masked(const opencv_core_mat_handle *left,
                                   const opencv_core_mat_handle *right,
                                   const opencv_core_mat_handle *mask,
                                   opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    if (left == nullptr || right == nullptr || mask == nullptr) {
        return invalid_argument("Mat operand and mask handles must not be null");
    }

    try {
        // OpenCV compatibility: OpenCV 5 masked bitwise operations create a
        // 0-D scalar destination for default-constructed operands (dims == 0).
        // getContinuousSize2D then throws because source and destination
        // totals do not match. After Ada compatibility and mask checks,
        // publicly compatible empty operands and masks, including a
        // default-empty / typed 0x0 mix, produce an independently owned empty
        // result whose type follows the operands, not the mask.
        if (is_compatible_empty_mix(left->value, right->value, mask->value)) {
            return make_empty_like(left->value, out_mat);
        }

        cv::Mat result;
        dense_bitwise_binary(left->value, right->value, result,
                             bitwise_operation::bit_xor, &mask->value);
        *out_mat = new opencv_core_mat_handle(result);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_bitwise_not_masked(const opencv_core_mat_handle *source,
                                   const opencv_core_mat_handle *mask,
                                   opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    if (source == nullptr || mask == nullptr) {
        return invalid_argument("source Mat and mask handles must not be null");
    }

    try {
        // OpenCV compatibility: OpenCV 5 masked bitwise_not creates a 0-D
        // scalar destination for a default-constructed source (dims == 0).
        // getContinuousSize2D then throws because source and destination
        // totals do not match. After Ada mask checks, a compatible empty
        // source and mask produce an independently owned empty result whose
        // type follows the source, not the mask.
        if (is_compatible_empty_mix(source->value, mask->value)) {
            return make_empty_like(source->value, out_mat);
        }

        cv::Mat result;
        dense_bitwise_not(source->value, result, &mask->value);
        *out_mat = new opencv_core_mat_handle(result);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_in_range_scalar(const opencv_core_mat_handle *source,
                                const opencv_core_scalar *lower,
                                const opencv_core_scalar *upper,
                                opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    if (source == nullptr || lower == nullptr || upper == nullptr) {
        return invalid_argument("source Mat and scalar bounds must not be null");
    }

    try {
        cv::Mat result;
        dense_in_range_scalar(source->value, to_opencv_scalar(*lower),
                              to_opencv_scalar(*upper), result);
        *out_mat = new opencv_core_mat_handle(result);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_compare(const opencv_core_mat_handle *left,
                        const opencv_core_mat_handle *right,
                        int32_t comparison_kind,
                        opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    if (left == nullptr || right == nullptr) {
        return invalid_argument("Mat operand handles must not be null");
    }

    int opencv_compare_kind = 0;
    if (!to_opencv_compare_kind(comparison_kind, opencv_compare_kind)) {
        return invalid_argument("comparison kind is not supported");
    }

    try {
        cv::Mat result;
        dense_compare(left->value, right->value, opencv_compare_kind, result);
        *out_mat = new opencv_core_mat_handle(result);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

#define UMAT_BITWISE_BINARY(NAME, OP)                                     \
opencv_core_status opencv_core_umat_bitwise_##NAME(                        \
    const opencv_core_umat_handle *left, const opencv_core_umat_handle *right, \
    opencv_core_umat_handle **out) {                                       \
    return publish_dense_arithmetic(left, right, out,                     \
        [](const cv::UMat &a, const cv::UMat &b, cv::UMat &dst) {           \
            dense_bitwise_binary(a, b, dst, bitwise_operation::OP);       \
        });                                                               \
}                                                                         \
opencv_core_status opencv_core_umat_bitwise_##NAME##_masked(               \
    const opencv_core_umat_handle *left, const opencv_core_umat_handle *right, \
    const opencv_core_umat_handle *mask, opencv_core_umat_handle **out) {  \
    return publish_dense_masked(left, right, mask, out,                   \
        [](const cv::UMat &a, const cv::UMat &b, const cv::UMat &m,         \
           cv::UMat &dst) {                                                \
            dense_bitwise_binary(a, b, dst, bitwise_operation::OP, &m);   \
        });                                                               \
}
UMAT_BITWISE_BINARY(and, bit_and)
UMAT_BITWISE_BINARY(or, bit_or)
UMAT_BITWISE_BINARY(xor, bit_xor)
#undef UMAT_BITWISE_BINARY

opencv_core_status opencv_core_umat_normalize(
    const opencv_core_umat_handle *source, int32_t kind, double alpha,
    double beta, opencv_core_umat_handle **out) {
    clear_error();
    if (!out) return invalid_argument("out must not be null");
    *out = nullptr;
    if (!source) return invalid_argument("source must not be null");
    int native_kind = 0;
    if (!to_opencv_normalize_kind(kind, native_kind))
        return invalid_argument("normalization kind is not supported");
    return publish_dense_unary(source, out,
        [=](const cv::UMat &a, cv::UMat &dst) {
            dense_normalize(a, dst, native_kind, alpha, beta);
        });
}

opencv_core_status opencv_core_umat_normalize_into(
    const opencv_core_umat_handle *source, opencv_core_umat_handle *destination,
    int32_t kind, double alpha, double beta) {
    clear_error();
    if (!source || !destination)
        return invalid_argument("null normalization source or destination UMat");
    int native_kind = 0;
    if (!to_opencv_normalize_kind(kind, native_kind))
        return invalid_argument("normalization kind is not supported");
    try {
        dense_normalize(source->value, destination->value, native_kind,
                        alpha, beta);
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status opencv_core_umat_sqrt(const opencv_core_umat_handle *source,
                                       opencv_core_umat_handle **out) {
    return publish_dense_unary(source, out,
        [](const cv::UMat &a, cv::UMat &dst) { dense_sqrt(a, dst); });
}
opencv_core_status opencv_core_umat_exp(const opencv_core_umat_handle *source,
                                      opencv_core_umat_handle **out) {
    return publish_dense_unary(source, out,
        [](const cv::UMat &a, cv::UMat &dst) { dense_exp(a, dst); });
}
opencv_core_status opencv_core_umat_log(const opencv_core_umat_handle *source,
                                      opencv_core_umat_handle **out) {
    return publish_dense_unary(source, out,
        [](const cv::UMat &a, cv::UMat &dst) { dense_log(a, dst); });
}
opencv_core_status opencv_core_umat_pow(const opencv_core_umat_handle *source,
    double power, opencv_core_umat_handle **out) {
    return publish_dense_unary(source, out,
        [=](const cv::UMat &a, cv::UMat &dst) { dense_pow(a, power, dst); });
}
opencv_core_status opencv_core_umat_magnitude(const opencv_core_umat_handle *x,
    const opencv_core_umat_handle *y, opencv_core_umat_handle **out) {
    return publish_dense_arithmetic(x, y, out,
        [](const cv::UMat &a, const cv::UMat &b, cv::UMat &dst) {
            dense_magnitude(a, b, dst);
        });
}
opencv_core_status opencv_core_umat_phase(const opencv_core_umat_handle *x,
    const opencv_core_umat_handle *y, uint8_t degrees,
    opencv_core_umat_handle **out) {
    clear_error();
    if (!out) return invalid_argument("out must not be null");
    *out = nullptr;
    if (!x || !y) return invalid_argument("inputs must not be null");
    if (degrees > 1) return invalid_argument("angle flag must be 0 or 1");
    return publish_dense_arithmetic(x, y, out,
        [=](const cv::UMat &a, const cv::UMat &b, cv::UMat &dst) {
            dense_phase(a, b, dst, degrees != 0);
        });
}
opencv_core_status opencv_core_umat_cart_to_polar(
    const opencv_core_umat_handle *x, const opencv_core_umat_handle *y,
    uint8_t degrees, opencv_core_umat_handle **m, opencv_core_umat_handle **a) {
    return publish_dense_math_pair(x, y, degrees, m, a,
        [](const cv::UMat &left, const cv::UMat &right, cv::UMat &first,
           cv::UMat &second, bool flag) {
            dense_cart_to_polar(left, right, first, second, flag);
        });
}
opencv_core_status opencv_core_umat_polar_to_cart(
    const opencv_core_umat_handle *m, const opencv_core_umat_handle *a,
    uint8_t degrees, opencv_core_umat_handle **x, opencv_core_umat_handle **y) {
    return publish_dense_math_pair(m, a, degrees, x, y,
        [](const cv::UMat &left, const cv::UMat &right, cv::UMat &first,
           cv::UMat &second, bool flag) {
            dense_polar_to_cart(left, right, first, second, flag);
        });
}

opencv_core_status opencv_core_umat_bitwise_not(
    const opencv_core_umat_handle *source, opencv_core_umat_handle **out) {
    return publish_dense_unary(source, out,
        [](const cv::UMat &a, cv::UMat &dst) { dense_bitwise_not(a, dst); });
}
opencv_core_status opencv_core_umat_bitwise_not_masked(
    const opencv_core_umat_handle *source, const opencv_core_umat_handle *mask,
    opencv_core_umat_handle **out) {
    return publish_dense_masked(source, source, mask, out,
        [](const cv::UMat &a, const cv::UMat &, const cv::UMat &m,
           cv::UMat &dst) { dense_bitwise_not(a, dst, &m); });
}
opencv_core_status opencv_core_umat_in_range_scalar(
    const opencv_core_umat_handle *source, const opencv_core_scalar *lower,
    const opencv_core_scalar *upper, opencv_core_umat_handle **out) {
    clear_error();
    if (!out) return invalid_argument("out must not be null");
    *out = nullptr;
    if (!source || !lower || !upper)
        return invalid_argument("source and bounds must not be null");
    try {
        cv::UMat result;
        dense_in_range_scalar(source->value, to_opencv_scalar(*lower),
                              to_opencv_scalar(*upper), result);
        std::unique_ptr<opencv_core_umat_handle> owned(
            new opencv_core_umat_handle(result));
        *out = owned.release();
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}
opencv_core_status opencv_core_umat_compare(
    const opencv_core_umat_handle *left, const opencv_core_umat_handle *right,
    int32_t kind, opencv_core_umat_handle **out) {
    clear_error();
    if (!out) return invalid_argument("out must not be null");
    *out = nullptr;
    if (!left || !right)
        return invalid_argument("operand handles must not be null");
    int native_kind = 0;
    if (!to_opencv_compare_kind(kind, native_kind))
        return invalid_argument("comparison kind is not supported");
    try {
        cv::UMat result;
        dense_compare(left->value, right->value, native_kind, result);
        std::unique_ptr<opencv_core_umat_handle> owned(
            new opencv_core_umat_handle(result));
        *out = owned.release();
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status opencv_core_mat_compare_into(
    const opencv_core_mat_handle *left, const opencv_core_mat_handle *right,
    int32_t comparison_kind, opencv_core_mat_handle *destination) {
    clear_error();
    if (!left || !right || !destination)
        return invalid_argument("null compare operand or destination");
    int native_kind = 0;
    if (!to_opencv_compare_kind(comparison_kind, native_kind))
        return invalid_argument("comparison kind is not supported");
    // ABI safety: output creation can release/rebind the temporary header,
    // severing its callback-scoped external/selected storage capability.
    if (destination->temporary_external_view)
        return invalid_argument("temporary Mat cannot be a destination");
    try {
        dense_compare(left->value, right->value, native_kind, destination->value);
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status opencv_core_umat_compare_into(
    const opencv_core_umat_handle *left, const opencv_core_umat_handle *right,
    int32_t comparison_kind, opencv_core_umat_handle *destination) {
    clear_error();
    if (!left || !right || !destination)
        return invalid_argument("null compare operand or destination");
    int native_kind = 0;
    if (!to_opencv_compare_kind(comparison_kind, native_kind))
        return invalid_argument("comparison kind is not supported");
    try {
        dense_compare(left->value, right->value, native_kind, destination->value);
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status opencv_core_mat_in_range_scalar_into(
    const opencv_core_mat_handle *source, const opencv_core_scalar *lower,
    const opencv_core_scalar *upper, opencv_core_mat_handle *destination) {
    clear_error();
    if (!source || !lower || !upper || !destination)
        return invalid_argument("null range source, bounds or destination");
    // ABI safety: output creation can release/rebind the temporary header,
    // severing its callback-scoped external/selected storage capability.
    if (destination->temporary_external_view)
        return invalid_argument("temporary Mat cannot be a destination");
    try {
        dense_in_range_scalar(source->value, to_opencv_scalar(*lower),
                              to_opencv_scalar(*upper), destination->value);
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status opencv_core_umat_in_range_scalar_into(
    const opencv_core_umat_handle *source, const opencv_core_scalar *lower,
    const opencv_core_scalar *upper, opencv_core_umat_handle *destination) {
    clear_error();
    if (!source || !lower || !upper || !destination)
        return invalid_argument("null range source, bounds or destination");
    try {
        dense_in_range_scalar(source->value, to_opencv_scalar(*lower),
                              to_opencv_scalar(*upper), destination->value);
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status
opencv_core_mat_region(const opencv_core_mat_handle *source, int32_t x,
                       int32_t y, int32_t width, int32_t height,
                       opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    if (source == nullptr) {
        return invalid_argument("source Mat handle must not be null");
    }

    if (reject_temporary_external_view(source) != OPENCV_CORE_OK) {
        return OPENCV_CORE_ERROR_INVALID_ARGUMENT;
    }

    try {
        // ABI safety: OpenCV's Rect Mat constructor adjusts the data pointer
        // using roi.x/roi.y before its complete ROI bounds assertion. Validate
        // the origin here so a raw ABI caller cannot form an invalid pointer.
        if (source->value.dims != 2) {
            return invalid_argument("source Mat must be two-dimensional");
        }

        if (x < 0 || y < 0 || x >= source->value.cols ||
            y >= source->value.rows) {
            return invalid_argument("region origin is outside source Mat bounds");
        }

        // ABI safety: OpenCV evaluates roi.x + roi.width and
        // roi.y + roi.height as signed int during ROI validation.
        // Reject combinations that would overflow before its assertion.
        if (width >= 0 && int32_sum_exceeds_max(x, width)) {
            return invalid_argument(
                "region x + width would exceed the signed 32-bit range");
        }
        if (height >= 0 && int32_sum_exceeds_max(y, height)) {
            return invalid_argument(
                "region y + height would exceed the signed 32-bit range");
        }

        *out_mat = new opencv_core_mat_handle(
            cv::Mat(source->value, cv::Rect(x, y, width, height)));
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status opencv_core_mat_locate_roi(
    const opencv_core_mat_handle *source, int32_t *whole_width,
    int32_t *whole_height, int32_t *offset_x, int32_t *offset_y) {
    clear_error();
    if (whole_width) *whole_width = 0;
    if (whole_height) *whole_height = 0;
    if (offset_x) *offset_x = 0;
    if (offset_y) *offset_y = 0;
    if (!source || !whole_width || !whole_height || !offset_x || !offset_y)
        return invalid_argument("null Mat locate region input/output");
    if (roi_temporary_preflight(source) != OPENCV_CORE_OK)
        return OPENCV_CORE_ERROR_INVALID_ARGUMENT;
    try {
        const auto status = roi_geometry_preflight(source->value);
        if (status != OPENCV_CORE_OK) return status;
        cv::Size whole;
        cv::Point offset;
        source->value.locateROI(whole, offset);
        *whole_width = static_cast<int32_t>(whole.width);
        *whole_height = static_cast<int32_t>(whole.height);
        *offset_x = static_cast<int32_t>(offset.x);
        *offset_y = static_cast<int32_t>(offset.y);
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status opencv_core_mat_adjust_roi(opencv_core_mat_handle *self,
    int32_t top, int32_t bottom, int32_t left, int32_t right) {
    clear_error();
    if (!self) return invalid_argument("null Mat adjust region handle");
    if (roi_temporary_preflight(self) != OPENCV_CORE_OK)
        return OPENCV_CORE_ERROR_INVALID_ARGUMENT;
    try {
        auto status = roi_geometry_preflight(self->value);
        if (status != OPENCV_CORE_OK) return status;
        status = roi_adjustment_preflight(self->value, top, bottom, left, right);
        if (status != OPENCV_CORE_OK) return status;
        status = roi_mat_pointer_preflight(self->value, top, bottom, left, right);
        if (status != OPENCV_CORE_OK) return status;
        cv::Mat candidate = self->value;
#if CV_VERSION_MAJOR == 4 && CV_VERSION_MINOR < 9
        adjust_mat_roi_legacy_safe(candidate,
            static_cast<int>(top), static_cast<int>(bottom),
            static_cast<int>(left), static_cast<int>(right));
#else
        candidate.adjustROI(static_cast<int>(top), static_cast<int>(bottom),
                            static_cast<int>(left), static_cast<int>(right));
#endif
        self->value = std::move(candidate);
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status
opencv_core_mat_row_view(const opencv_core_mat_handle *source, int32_t row,
                         opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    if (source == nullptr) {
        return invalid_argument("source Mat handle must not be null");
    }

    if (reject_temporary_external_view(source) != OPENCV_CORE_OK) {
        return OPENCV_CORE_ERROR_INVALID_ARGUMENT;
    }

    try {
        // ABI safety: OpenCV Mat::row constructs Range(y, y + 1). y == INT_MAX
        // overflows signed int before OpenCV's Range assertion.
        if (row == std::numeric_limits<int32_t>::max()) {
            return invalid_argument("row is outside source Mat bounds");
        }

        *out_mat = new opencv_core_mat_handle(
            source->value.row(static_cast<int>(row)));
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_column_view(const opencv_core_mat_handle *source,
                            int32_t column,
                            opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    if (source == nullptr) {
        return invalid_argument("source Mat handle must not be null");
    }

    if (reject_temporary_external_view(source) != OPENCV_CORE_OK) {
        return OPENCV_CORE_ERROR_INVALID_ARGUMENT;
    }

    try {
        // ABI safety: OpenCV Mat::col constructs Range(x, x + 1). x == INT_MAX
        // overflows signed int before OpenCV's Range assertion.
        if (column == std::numeric_limits<int32_t>::max()) {
            return invalid_argument("column is outside source Mat bounds");
        }

        *out_mat = new opencv_core_mat_handle(
            source->value.col(static_cast<int>(column)));
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_row_range_view(const opencv_core_mat_handle *source,
                               int32_t start, int32_t stop,
                               opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    if (source == nullptr) {
        return invalid_argument("source Mat handle must not be null");
    }

    if (reject_temporary_external_view(source) != OPENCV_CORE_OK) {
        return OPENCV_CORE_ERROR_INVALID_ARGUMENT;
    }

    try {
        *out_mat = new opencv_core_mat_handle(
            source->value.rowRange(static_cast<int>(start),
                                   static_cast<int>(stop)));
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_column_range_view(const opencv_core_mat_handle *source,
                                  int32_t start, int32_t stop,
                                  opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    if (source == nullptr) {
        return invalid_argument("source Mat handle must not be null");
    }

    if (reject_temporary_external_view(source) != OPENCV_CORE_OK) {
        return OPENCV_CORE_ERROR_INVALID_ARGUMENT;
    }

    try {
        *out_mat = new opencv_core_mat_handle(
            source->value.colRange(static_cast<int>(start),
                                   static_cast<int>(stop)));
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_slice_nd(const opencv_core_mat_handle *source, int32_t ndims,
                         const int32_t *starts, const int32_t *stops,
                         opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    if (source == nullptr) {
        return invalid_argument("source Mat handle must not be null");
    }

    if (reject_temporary_external_view(source) != OPENCV_CORE_OK) {
        return OPENCV_CORE_ERROR_INVALID_ARGUMENT;
    }

    if (ndims < 0) {
        return invalid_argument("dimension count must not be negative");
    }

    // ABI safety: the shim copies ranges into a 32-slot stack array that
    // matches OpenCV's established Mat dimensionality limit. A larger ndims
    // would overflow that storage.
    if (ndims > maximum_mat_dimensions) {
        return invalid_argument(
            "dimension count exceeds OpenCV's 32-dimension limit");
    }

    if (ndims > 0 && (starts == nullptr || stops == nullptr)) {
        return invalid_argument(
            "starts and stops must not be null when ndims is positive");
    }

    try {
        // ABI safety: OpenCV's Range* constructor indexes ranges[0 .. dims-1]
        // and Mat size/step tables of that length. A mismatched ndims would
        // read past the supplied arrays or past Mat dimension storage.
        if (ndims != source->value.dims) {
            return invalid_argument(
                "range count must equal Mat dimension count");
        }

        cv::Range opencv_ranges[maximum_mat_dimensions];
        for (int32_t index = 0; index < ndims; ++index) {
            if (starts[index] < 0 || stops[index] < 0) {
                return invalid_argument("slice ranges must not be negative");
            }

            // ABI safety: OpenCV writes size[i] = end - start and then
            // performs data += start * step[i]. start > stop produces a
            // negative size before later accessors can reject it.
            if (starts[index] > stops[index]) {
                return invalid_argument(
                    "slice range start must not exceed its stop");
            }

            const int extent = source->value.size[static_cast<int>(index)];
            // ABI safety: OpenCV's N-D Range constructor performs
            // data += start * step[i] after asserting end <= size[i].
            // A stop past the native extent would form a view whose later
            // unchecked access addresses storage outside the source Mat.
            if (stops[index] > extent) {
                return invalid_argument(
                    "slice range stop is outside Mat bounds");
            }

            opencv_ranges[index] =
                cv::Range(static_cast<int>(starts[index]),
                          static_cast<int>(stops[index]));
        }

        *out_mat = new opencv_core_mat_handle(
            cv::Mat(source->value, opencv_ranges));
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status opencv_core_mat_select_nd_view(
    const opencv_core_mat_handle *source, int32_t ndims,
    const uint8_t *drop_flags, const int32_t *starts, const int32_t *stops,
    opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    if (source == nullptr) {
        return invalid_argument("source Mat handle must not be null");
    }

    // Lifetime safety: a temporary external-buffer source has no OpenCV
    // reference-counted allocation for storage_guard to retain, so a
    // selected header over it could outlive the caller-owned buffer.
    if (reject_temporary_external_view(source) != OPENCV_CORE_OK) {
        return OPENCV_CORE_ERROR_INVALID_ARGUMENT;
    }

    // ABI safety: the shim reads drop_flags/starts/stops[0 .. ndims-1] and
    // fills fixed maximum_mat_dimensions-slot scratch arrays.
    if (ndims < 0 || ndims > maximum_mat_dimensions) {
        return invalid_argument(
            "selected N-D view dimension count must be in 0 .. 32");
    }

    if (drop_flags == nullptr || starts == nullptr || stops == nullptr) {
        return invalid_argument(
            "selected N-D view selector arrays must not be null");
    }

    try {
        const cv::Mat &value = source->value;

        // ABI safety: the shim itself reads size.p/step.p[0 .. dims-1].
        if (value.dims < 0 || value.dims > maximum_mat_dimensions) {
            return invalid_argument("source Mat dimension count is invalid");
        }

        // ABI safety: selectors are applied index-for-index to the native
        // size/step tables; a mismatch reads past one or the other.
        if (ndims != value.dims) {
            return invalid_argument(
                "selector count must equal source Mat dimension count");
        }

        // ABI safety: the shim performs pointer arithmetic from data and
        // bounds checks against datastart/datalimit.
        if (value.data == nullptr || value.datastart == nullptr ||
            value.datalimit == nullptr) {
            return invalid_argument(
                "selected N-D view source must have allocated storage");
        }

        // Lifetime safety: storage_guard can retain only OpenCV
        // reference-counted storage. Without UMatData the selected header
        // would silently depend on an unknown external lifetime.
        if (value.u == nullptr) {
            return invalid_argument(
                "selected N-D view source storage is not reference-counted");
        }

        int result_sizes[maximum_mat_dimensions];
        size_t result_steps[maximum_mat_dimensions];
        int result_dims = 0;
        int dropped_dims = 0;
        size_t offset_bytes = 0;

        for (int32_t index = 0; index < ndims; ++index) {
            const uint8_t flag = drop_flags[index];
            if (flag != 0 && flag != 1) {
                return invalid_argument(
                    "selected N-D view drop flags must be 0 or 1");
            }

            const int extent = value.size.p[index];
            // ABI safety: every interval feeds the shim's own offset, extent,
            // and pointer arithmetic. A negative, empty, reversed, or
            // out-of-extent interval would address storage outside the
            // source header before OpenCV sees the result.
            if (starts[index] < 0 || stops[index] < 0) {
                return invalid_argument(
                    "selected N-D view ranges must not be negative");
            }
            if (starts[index] >= stops[index]) {
                return invalid_argument(
                    "selected N-D view range start must be below its stop");
            }
            if (stops[index] > extent) {
                return invalid_argument(
                    "selected N-D view range stop is outside source bounds");
            }

            // ABI safety: a dropped axis contributes exactly one index to
            // the shim's base offset; a wider interval would describe
            // elements the reduced header cannot address.
            if (flag == 1 && stops[index] - starts[index] != 1) {
                return invalid_argument(
                    "selected N-D view dropped dimension must select exactly"
                    " one index");
            }

            const size_t step = value.step.p[index];
            size_t term = 0;
            if (!checked_size_mul(static_cast<size_t>(starts[index]), step,
                                  &term) ||
                !checked_size_add(offset_bytes, term, &offset_bytes)) {
                return invalid_argument(
                    "selected N-D view offset exceeds the native size range");
            }

            if (flag == 0) {
                result_sizes[result_dims] =
                    static_cast<int>(stops[index] - starts[index]);
                result_steps[result_dims] = step;
                ++result_dims;
            } else {
                ++dropped_dims;
            }
        }

        // ABI safety: a result with fewer than two dimensions has no stable
        // cross-version native geometry (OpenCV 4.x promotes a 1-D header to
        // 2-D while 5.0 keeps it 1-D), and zero drops leaves the reduced
        // table identical to the source, which this carrier construction
        // does not need to model. Passing both checks also guarantees
        // ndims >= 3 before drop_flags[ndims - 1] is read below.
        if (dropped_dims < 1) {
            return invalid_argument(
                "selected N-D view must drop at least one dimension");
        }
        if (result_dims < 2) {
            return invalid_argument(
                "selected N-D view must retain at least two dimensions");
        }

        // ABI safety: OpenCV's final native step is always elemSize(). If
        // the source's final axis were dropped, the new final stride would
        // generally differ and the constructed header would silently address
        // a different layout than the selected geometry.
        if (drop_flags[ndims - 1] != 0) {
            return invalid_argument(
                "selected N-D view must retain the final source dimension");
        }

        const size_t element_size = value.elemSize();

        // ABI safety: the retained final step must already be elemSize();
        // checked rather than assumed for malformed or future headers.
        if (element_size == 0 ||
            result_steps[result_dims - 1] != element_size) {
            return invalid_argument(
                "selected N-D view final step does not equal the element"
                " size");
        }

        // ABI safety: OpenCV does not check that steps nest. Larger gaps
        // introduced by dropping are allowed; overlapping geometry is not.
        for (int index = 0; index + 1 < result_dims; ++index) {
            size_t inner_block = 0;
            if (!checked_size_mul(
                    result_steps[index + 1],
                    static_cast<size_t>(result_sizes[index + 1]),
                    &inner_block)) {
                return invalid_argument(
                    "selected N-D view nested step exceeds the native size"
                    " range");
            }
            if (result_steps[index] < inner_block) {
                return invalid_argument(
                    "selected N-D view step is smaller than its nested inner"
                    " block");
            }
        }

        // ABI safety: OpenCV's external-data constructor forms
        // datalimit = base + size[0] * step[0] and dataend from
        // (size[i] - 1) * step[i]. Both spans are computed here with checked
        // arithmetic before any pointer arithmetic occurs.
        size_t required_header_bytes = 0;
        if (!checked_size_mul(static_cast<size_t>(result_sizes[0]),
                              result_steps[0], &required_header_bytes)) {
            return invalid_argument(
                "selected N-D view header span exceeds the native size range");
        }
        size_t logical_end_bytes = element_size;
        for (int index = 0; index < result_dims; ++index) {
            size_t term = 0;
            if (!checked_size_mul(
                    static_cast<size_t>(result_sizes[index] - 1),
                    result_steps[index], &term) ||
                !checked_size_add(logical_end_bytes, term,
                                  &logical_end_bytes)) {
                return invalid_argument(
                    "selected N-D view logical extent exceeds the native size"
                    " range");
            }
        }
        if (logical_end_bytes > required_header_bytes) {
            return invalid_argument(
                "selected N-D view logical extent exceeds its outer step");
        }

        // ABI safety: validate the source allocation metadata the shim
        // relies on, using integer addresses so no out-of-range pointer is
        // ever formed.
        const uintptr_t start_address =
            reinterpret_cast<uintptr_t>(value.datastart);
        const uintptr_t data_address = reinterpret_cast<uintptr_t>(value.data);
        const uintptr_t end_address =
            reinterpret_cast<uintptr_t>(value.dataend);
        const uintptr_t limit_address =
            reinterpret_cast<uintptr_t>(value.datalimit);
        if (data_address < start_address || data_address > limit_address ||
            end_address < start_address || end_address > limit_address) {
            return invalid_argument(
                "selected N-D view source allocation bounds are inconsistent");
        }

        // ABI safety: the selected logical span must lie inside the source
        // allocation. The base is computed relative to data, which differs
        // from datastart for an ordinary Slice or Region source.
        if (offset_bytes > limit_address - data_address) {
            return invalid_argument(
                "selected N-D view base lies outside source storage");
        }
        const uintptr_t selected_address = data_address + offset_bytes;
        if (logical_end_bytes > limit_address - selected_address) {
            return invalid_argument(
                "selected N-D view logical extent lies outside source storage");
        }

        // ABI safety: the reduced carrier header is constructed over the
        // source datastart, not the selected base, so the constructor's own
        // datastart + size[0] * step[0] arithmetic must stay inside the
        // allocation. Constructing at the selected base could form a
        // datalimit past the allocation: Shape (2, 3, 2, 4) selecting
        // (1, :, 1, :) ends logically at the allocation end while
        // base + size[0] * step[0] lies four elements beyond it.
        if (required_header_bytes > limit_address - start_address) {
            return invalid_argument(
                "selected N-D view carrier span exceeds source storage");
        }

        // Full result_dims-entry native step array. OpenCV documents the
        // steps argument as ndims-1 entries, but OpenCV 4.1 setSize()
        // evaluates _steps[i] % esz1 for i == ndims-1 before substituting
        // elemSize(), so a short array would be read one past its end on
        // 4.1. The final entry is set to elemSize() explicitly.
        size_t opencv_steps[maximum_mat_dimensions];
        for (int index = 0; index < result_dims; ++index) {
            opencv_steps[index] = result_steps[index];
        }
        opencv_steps[result_dims - 1] = element_size;

        std::unique_ptr<opencv_core_mat_handle> handle(
            new opencv_core_mat_handle());
        // Retain the real source allocation before publishing a header that
        // addresses it. Member order makes the guard outlive value.
        handle->storage_guard = value;
        handle->value =
            cv::Mat(result_dims, result_sizes, value.type(),
                    const_cast<uchar *>(value.datastart), opencv_steps);

        // Retarget the carrier like an OpenCV Range/Rect ROI: data becomes
        // the selected base and the allocation bounds are inherited from the
        // source, so no header field claims memory past source.datalimit.
        // The reduced size/step table built by the constructor is preserved.
        cv::Mat &view = handle->value;
        view.data = value.data + offset_bytes;
        view.datastart = value.datastart;
        view.dataend = value.dataend;
        view.datalimit = value.datalimit;
        view.flags |= cv::Mat::SUBMATRIX_FLAG;

        // storage_guard retains the allocation, but the callback remains the
        // lifetime boundary: shallow aliases would need guard propagation
        // through every header-producing operation.
        handle->temporary_external_view = true;
        *out_mat = handle.release();
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_reshape(const opencv_core_mat_handle *source, int32_t channels,
                        int32_t rows, opencv_core_mat_handle **out_mat) {
    clear_error();


    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    if (source == nullptr) {
        return invalid_argument("source Mat handle must not be null");
    }

    if (reject_temporary_external_view(source) != OPENCV_CORE_OK) {
        return OPENCV_CORE_ERROR_INVALID_ARGUMENT;
    }

    // ABI safety: reshape writes (channels-1) into the Mat channel bit field.
    // Values outside 1 .. CV_CN_MAX would wrap that encoding before OpenCV
    // reports an unsupported reshape.
    if (channels < 1 || channels > OPENCV_CORE_MAX_CHANNELS) {
        return invalid_argument("channels must be in the range 1 .. 512");
    }

    try {
        const cv::Mat &source_mat = source->value;
        const int32_t source_channels = source_mat.channels();

        // ABI safety: OpenCV 4.10 computes cols * channels as signed int
        // before validating the reshape. Reject values that would overflow.
        if (int32_product_exceeds_max(source_mat.cols, source_channels)) {
            return invalid_argument(
                "reshape column-channel product would exceed the signed 32-bit range");
        }

        const int32_t total_width = source_mat.cols * source_channels;
        const bool derive_rows =
            rows == 0 && (channels > total_width || total_width % channels != 0);
        const bool change_rows = rows != 0 && rows != source_mat.rows;

        // ABI safety: OpenCV 4.10 then computes rows * total_width as signed
        // int on the derive-rows and change-rows paths before diagnosing the
        // request. Reject values that would overflow those intermediates.
        if ((derive_rows || change_rows) &&
            int32_product_exceeds_max(source_mat.rows, total_width)) {
            return invalid_argument(
                "reshape row-channel product would exceed the signed 32-bit range");
        }

        *out_mat = new opencv_core_mat_handle(
            source_mat.reshape(static_cast<int>(channels),
                               static_cast<int>(rows)));
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_reshape_nd(const opencv_core_mat_handle *source,
                            int32_t channels, int32_t ndims,
                            const int32_t *sizes,
                            opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    if (source == nullptr) {
        return invalid_argument("source Mat handle must not be null");
    }

    if (reject_temporary_external_view(source) != OPENCV_CORE_OK) {
        return OPENCV_CORE_ERROR_INVALID_ARGUMENT;
    }

    // ABI safety: reshape writes (channels-1) into the Mat channel bit field.
    // Values outside 1 .. CV_CN_MAX must not reach that encoding. Validate
    // explicitly at the stable C ABI, independent of OpenCV's CV_Assert
    // checks (which run in both Debug and Release builds).
    if (channels < 1 || channels > OPENCV_CORE_MAX_CHANNELS) {
        return invalid_argument("channels must be in the range 1 .. 512");
    }

    if (ndims < 2) {
        return invalid_argument("N-D reshape requires at least two dimensions");
    }

    // ABI safety: OpenCV indexes newsz[0 .. ndims-1] and stores the result in
    // a 32-slot dimension table. Reject a larger ndims at the stable C ABI
    // before dimension handling, independently of OpenCV's assertion/error
    // behavior, to prevent out-of-bounds access to the table or caller buffer.
    if (ndims > maximum_mat_dimensions) {
        return invalid_argument(
            "dimension count exceeds OpenCV's 32-dimension limit");
    }

    // ABI safety: compatibility guard. OpenCV 5.0 reshape ends in setSize,
    // which stores the target shape and steps in fixed MatShape::MAX_DIMS
    // (10) slot arrays, smaller than the historic 32-slot domain. Keep
    // larger target counts away from native reshape instead of relying on
    // OpenCV to reject them.
    if (ndims > native_maximum_mat_dimensions) {
        return invalid_argument(
            "N-D reshape dimension count exceeds this OpenCV version's native"
            " Mat limit");
    }

    if (sizes == nullptr) {
        return invalid_argument("sizes must not be null");
    }

    try {
        const cv::Mat &source_mat = source->value;

        // ABI safety: OpenCV's N-D reshape reaches setSize and step arithmetic
        // on a header with no storage when the source is empty. Reject that
        // before constructing another header over a null data pointer.
        if (source_mat.empty() || source_mat.data == nullptr) {
            return invalid_argument(
                "N-D reshape requires a nonempty source Mat");
        }

        int opencv_sizes[maximum_mat_dimensions];
        size_t target_elements = 1;
        for (int32_t index = 0; index < ndims; ++index) {
            // ABI safety: OpenCV 4.1/4.10 use zero as a preserve-dimension
            // sentinel and CV_Assert that extents are nonnegative in both
            // Debug and Release builds. Reject malformed extents explicitly
            // under the binding's stable invalid-argument contract, before
            // a zero sentinel can change the requested shape and scalar count.
            if (sizes[index] <= 0) {
                return invalid_argument(
                    "N-D reshape extents must be positive");
            }

            if (!checked_size_mul(target_elements,
                                  static_cast<size_t>(sizes[index]),
                                  &target_elements)) {
                return invalid_argument(
                    "N-D reshape target element count exceeds native size range");
            }

            opencv_sizes[index] = static_cast<int>(sizes[index]);
        }

        size_t target_scalars = 0;
        if (!checked_size_mul(target_elements, static_cast<size_t>(channels),
                              &target_scalars)) {
            return invalid_argument(
                "N-D reshape target scalar count exceeds native size range");
        }

        // ABI safety: OpenCV computes total() * channels() in size_t before
        // comparing it with the target product. total() itself multiplies
        // extents in size_t with no overflow check. Reject a wrapped source
        // scalar count before that comparison can succeed incorrectly.
        size_t source_elements = 1;
        const int source_dims = source_mat.dims;
        if (source_dims < 1 || source_dims > maximum_mat_dimensions) {
            return invalid_argument("source Mat dimension count is invalid");
        }
        for (int index = 0; index < source_dims; ++index) {
            const int extent = source_mat.size[index];
            if (extent <= 0 ||
                !checked_size_mul(source_elements, static_cast<size_t>(extent),
                                  &source_elements)) {
                return invalid_argument(
                    "source Mat scalar count exceeds native size range");
            }
        }

        const int source_channels = source_mat.channels();
        if (source_channels < 1 ||
            source_channels > OPENCV_CORE_MAX_CHANNELS) {
            return invalid_argument("source Mat channel count is invalid");
        }

        size_t source_scalars = 0;
        if (!checked_size_mul(source_elements,
                              static_cast<size_t>(source_channels),
                              &source_scalars)) {
            return invalid_argument(
                "source Mat scalar count exceeds native size range");
        }

        // ABI safety: OpenCV's scalar-count product can wrap size_t before
        // comparing counts. This checked comparison prevents a wrapped match
        // from constructing a header that addresses beyond source storage.
        if (target_scalars != source_scalars) {
            return invalid_argument(
                "N-D reshape must preserve the source scalar count");
        }

        *out_mat = new opencv_core_mat_handle(source_mat.reshape(
            static_cast<int>(channels), static_cast<int>(ndims),
            opencv_sizes));
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_diagonal_matrix(const opencv_core_mat_handle *diagonal,
                                opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    if (diagonal == nullptr) {
        return invalid_argument("diagonal Mat handle must not be null");
    }

    try {
        // ABI safety: OpenCV computes rows + cols - 1 using signed int after
        // validating that the source is a row or column vector. Protect the
        // intermediate addition from overflow for raw ABI callers.
        if (int32_sum_exceeds_max(diagonal->value.rows, diagonal->value.cols)) {
            return invalid_argument(
                "diagonal length would exceed the signed 32-bit range");
        }

        *out_mat = new opencv_core_mat_handle(cv::Mat::diag(diagonal->value));
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_diagonal_view(const opencv_core_mat_handle *source,
                              int32_t offset,
                              opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    *out_mat = nullptr;

    if (source == nullptr) {
        return invalid_argument("source Mat handle must not be null");
    }

    if (reject_temporary_external_view(source) != OPENCV_CORE_OK) {
        return OPENCV_CORE_ERROR_INVALID_ARGUMENT;
    }

    try {
        // ABI safety: OpenCV 4.10 Mat::diag(offset) constructs a view from
        // rows/cols without a safe empty/out-of-range rejection before
        // forming that header.
        if (source->value.empty() || offset >= source->value.cols ||
            offset <= -source->value.rows) {
            return invalid_argument("diagonal offset selects no source elements");
        }

        *out_mat = new opencv_core_mat_handle(
            source->value.diag(static_cast<int>(offset)));
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

void opencv_core_mat_destroy(opencv_core_mat_handle *mat) {
    clear_error();

    try {
        delete mat;
    } catch (const cv::Exception &error) {
        set_error(error.what());
    } catch (const std::exception &error) {
        set_error(error.what());
    } catch (...) {
        set_error("Unknown C++ exception during Mat destruction");
    }
}

opencv_core_status
opencv_core_mat_is_empty(const opencv_core_mat_handle *mat,
                         uint8_t *out_is_empty) {
    clear_error();

    if (out_is_empty == nullptr) {
        return invalid_argument("out_is_empty must not be null");
    }

    *out_is_empty = 0;

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        *out_is_empty = mat->value.empty() ? UINT8_C(1) : UINT8_C(0);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_rows(const opencv_core_mat_handle *mat, int32_t *out_rows) {
    clear_error();

    if (out_rows == nullptr) {
        return invalid_argument("out_rows must not be null");
    }

    *out_rows = 0;

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        *out_rows = static_cast<int32_t>(mat->value.rows);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_columns(const opencv_core_mat_handle *mat,
                        int32_t *out_columns) {
    clear_error();

    if (out_columns == nullptr) {
        return invalid_argument("out_columns must not be null");
    }

    *out_columns = 0;

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        *out_columns = static_cast<int32_t>(mat->value.cols);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_dimension_count(const opencv_core_mat_handle *mat,
                                int32_t *out_dims) {
    clear_error();

    if (out_dims == nullptr) {
        return invalid_argument("out_dims must not be null");
    }

    *out_dims = 0;

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        *out_dims = static_cast<int32_t>(mat->value.dims);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_extent(const opencv_core_mat_handle *mat, int32_t axis,
                       int32_t *out_extent) {
    clear_error();

    if (out_extent == nullptr) {
        return invalid_argument("out_extent must not be null");
    }

    *out_extent = 0;

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    if (axis < 0) {
        return invalid_argument("axis must not be negative");
    }

    try {
        // ABI safety: MatSize::operator[] is an unchecked index into the Mat
        // dimension array. An out-of-range axis would read outside that
        // storage.
        if (axis >= mat->value.dims) {
            return invalid_argument("axis is outside the Mat dimension range");
        }

        const int extent = mat->value.size[static_cast<int>(axis)];
        if (extent < 0) {
            return invalid_argument("Mat extent is negative");
        }

        *out_extent = static_cast<int32_t>(extent);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_channels(const opencv_core_mat_handle *mat,
                         int32_t *out_channels) {
    clear_error();

    if (out_channels == nullptr) {
        return invalid_argument("out_channels must not be null");
    }

    *out_channels = 0;

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        *out_channels = static_cast<int32_t>(mat->value.channels());
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_depth(const opencv_core_mat_handle *mat, int32_t *out_depth) {
    clear_error();

    if (out_depth == nullptr) {
        return invalid_argument("out_depth must not be null");
    }

    *out_depth = OPENCV_CORE_DEPTH_UINT8;

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        if (!from_opencv_depth(mat->value.depth(), *out_depth)) {
            return invalid_argument("Mat has an unsupported OpenCV depth");
        }
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_total(const opencv_core_mat_handle *mat, uint64_t *out_total) {
    clear_error();

    if (out_total == nullptr) {
        return invalid_argument("out_total must not be null");
    }

    *out_total = 0;

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        if (!size_to_abi(mat->value.total(), *out_total)) {
            return invalid_argument("Mat total exceeds the C ABI size range");
        }
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_element_size(const opencv_core_mat_handle *mat,
                             uint64_t *out_element_size) {
    clear_error();

    if (out_element_size == nullptr) {
        return invalid_argument("out_element_size must not be null");
    }

    *out_element_size = 0;

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        // OpenCV compatibility: OpenCV 5 derives elemSize() from type flags,
        // so a genuine default cv::Mat() (CV_8UC1, dims == 0) reports 1 byte.
        // OpenCV 4.x and the Ada contract report 0 for that case. Typed empty
        // Mats (dims == 2) keep the size implied by their actual type.
        size_t element_size = 0;
        if (!is_default_empty_mat(mat->value)) {
            element_size = mat->value.elemSize();
        }
        if (!size_to_abi(element_size, *out_element_size)) {
            return invalid_argument(
                "Mat element size exceeds the C ABI size range");
        }
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_channel_size(const opencv_core_mat_handle *mat,
                             uint64_t *out_channel_size) {
    clear_error();

    if (out_channel_size == nullptr) {
        return invalid_argument("out_channel_size must not be null");
    }

    *out_channel_size = 0;

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        if (!size_to_abi(mat->value.elemSize1(), *out_channel_size)) {
            return invalid_argument(
                "Mat channel size exceeds the C ABI size range");
        }
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_is_continuous(const opencv_core_mat_handle *mat,
                              uint8_t *out_is_continuous) {
    clear_error();

    if (out_is_continuous == nullptr) {
        return invalid_argument("out_is_continuous must not be null");
    }

    *out_is_continuous = 0;

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        *out_is_continuous =
            mat->value.isContinuous() ? UINT8_C(1) : UINT8_C(0);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_is_submatrix(const opencv_core_mat_handle *mat,
                             uint8_t *out_is_submatrix) {
    clear_error();

    if (out_is_submatrix == nullptr) {
        return invalid_argument("out_is_submatrix must not be null");
    }

    *out_is_submatrix = 0;

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        *out_is_submatrix =
            mat->value.isSubmatrix() ? UINT8_C(1) : UINT8_C(0);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_get_uint8(const opencv_core_mat_handle *mat, int32_t row,
                          int32_t column, uint8_t *out_value) {
    clear_error();

    if (out_value == nullptr) {
        return invalid_argument("out_value must not be null");
    }

    *out_value = 0;

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        const opencv_core_status status =
            validate_typed_at(mat->value, row, column, CV_8U, 1,
                              "Mat depth must be UInt8",
                              "Mat must have exactly one channel");
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        *out_value =
            mat->value.at<uint8_t>(static_cast<int>(row),
                                   static_cast<int>(column));
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_set_uint8(opencv_core_mat_handle *mat, int32_t row,
                          int32_t column, uint8_t value) {
    clear_error();

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        const opencv_core_status status =
            validate_typed_at(mat->value, row, column, CV_8U, 1,
                              "Mat depth must be UInt8",
                              "Mat must have exactly one channel");
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        mat->value.at<uint8_t>(static_cast<int>(row),
                               static_cast<int>(column)) = value;
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

static_assert(sizeof(int8_t) == 1, "CV_8S Int8 accessors require 8-bit int8_t");

opencv_core_status
opencv_core_mat_get_int8(const opencv_core_mat_handle *mat, int32_t row,
                         int32_t column, int8_t *out_value) {
    clear_error();

    if (out_value == nullptr) {
        return invalid_argument("out_value must not be null");
    }

    *out_value = 0;

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        const opencv_core_status status =
            validate_typed_at(mat->value, row, column, CV_8S, 1,
                              "Mat depth must be Int8",
                              "Mat must have exactly one channel");
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        *out_value =
            mat->value.at<int8_t>(static_cast<int>(row),
                                  static_cast<int>(column));
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_set_int8(opencv_core_mat_handle *mat, int32_t row,
                         int32_t column, int8_t value) {
    clear_error();

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        const opencv_core_status status =
            validate_typed_at(mat->value, row, column, CV_8S, 1,
                              "Mat depth must be Int8",
                              "Mat must have exactly one channel");
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        mat->value.at<int8_t>(static_cast<int>(row),
                              static_cast<int>(column)) = value;
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_get_uint16(const opencv_core_mat_handle *mat, int32_t row,
                           int32_t column, uint16_t *out_value) {
    clear_error();

    if (out_value == nullptr) {
        return invalid_argument("out_value must not be null");
    }

    *out_value = 0;

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        const opencv_core_status status =
            validate_typed_at(mat->value, row, column, CV_16U, 1,
                              "Mat depth must be UInt16",
                              "Mat must have exactly one channel");
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        *out_value =
            mat->value.at<uint16_t>(static_cast<int>(row),
                                    static_cast<int>(column));
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_set_uint16(opencv_core_mat_handle *mat, int32_t row,
                           int32_t column, uint16_t value) {
    clear_error();

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        const opencv_core_status status =
            validate_typed_at(mat->value, row, column, CV_16U, 1,
                              "Mat depth must be UInt16",
                              "Mat must have exactly one channel");
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        mat->value.at<uint16_t>(static_cast<int>(row),
                                static_cast<int>(column)) = value;
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_get_int16(const opencv_core_mat_handle *mat, int32_t row,
                          int32_t column, int16_t *out_value) {
    clear_error();

    if (out_value == nullptr) {
        return invalid_argument("out_value must not be null");
    }

    *out_value = 0;

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        const opencv_core_status status =
            validate_typed_at(mat->value, row, column, CV_16S, 1,
                              "Mat depth must be Int16",
                              "Mat must have exactly one channel");
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        *out_value =
            mat->value.at<int16_t>(static_cast<int>(row),
                                   static_cast<int>(column));
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_set_int16(opencv_core_mat_handle *mat, int32_t row,
                          int32_t column, int16_t value) {
    clear_error();

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        const opencv_core_status status =
            validate_typed_at(mat->value, row, column, CV_16S, 1,
                              "Mat depth must be Int16",
                              "Mat must have exactly one channel");
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        mat->value.at<int16_t>(static_cast<int>(row),
                               static_cast<int>(column)) = value;
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

static_assert(sizeof(int) == sizeof(int32_t),
              "CV_32S Int32 accessors require 32-bit int");

opencv_core_status
opencv_core_mat_get_int32(const opencv_core_mat_handle *mat, int32_t row,
                          int32_t column, int32_t *out_value) {
    clear_error();

    if (out_value == nullptr) {
        return invalid_argument("out_value must not be null");
    }

    *out_value = 0;

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        const opencv_core_status status =
            validate_typed_at(mat->value, row, column, CV_32S, 1,
                              "Mat depth must be Int32",
                              "Mat must have exactly one channel");
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        *out_value = static_cast<int32_t>(
            mat->value.at<int>(static_cast<int>(row),
                               static_cast<int>(column)));
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_set_int32(opencv_core_mat_handle *mat, int32_t row,
                          int32_t column, int32_t value) {
    clear_error();

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        const opencv_core_status status =
            validate_typed_at(mat->value, row, column, CV_32S, 1,
                              "Mat depth must be Int32",
                              "Mat must have exactly one channel");
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        mat->value.at<int>(static_cast<int>(row), static_cast<int>(column)) =
            static_cast<int>(value);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_get_float32(const opencv_core_mat_handle *mat, int32_t row,
                            int32_t column, float *out_value) {
    clear_error();

    if (out_value == nullptr) {
        return invalid_argument("out_value must not be null");
    }

    *out_value = 0.0F;

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        const opencv_core_status status =
            validate_typed_at(mat->value, row, column, CV_32F, 1,
                              "Mat depth must be Float32",
                              "Mat must have exactly one channel");
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        *out_value = mat->value.at<float>(static_cast<int>(row),
                                          static_cast<int>(column));
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_classify_float32(const opencv_core_mat_handle *mat,
                                 int32_t row, int32_t column,
                                 int32_t *out_classification) {
    clear_error();

    if (out_classification == nullptr) {
        return invalid_argument("out_classification must not be null");
    }

    *out_classification = OPENCV_CORE_FLOAT32_FINITE;

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        const opencv_core_status status =
            validate_typed_at(mat->value, row, column, CV_32F, 1,
                              "Mat depth must be Float32",
                              "Mat must have exactly one channel");
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        const float value = mat->value.at<float>(static_cast<int>(row),
                                                  static_cast<int>(column));
        if (std::isnan(value)) {
            *out_classification = OPENCV_CORE_FLOAT32_NOT_A_NUMBER;
        } else if (std::isinf(value)) {
            *out_classification = value > 0.0F
                                      ? OPENCV_CORE_FLOAT32_POSITIVE_INFINITY
                                      : OPENCV_CORE_FLOAT32_NEGATIVE_INFINITY;
        }
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_set_float32(opencv_core_mat_handle *mat, int32_t row,
                            int32_t column, float value) {
    clear_error();

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        const opencv_core_status status =
            validate_typed_at(mat->value, row, column, CV_32F, 1,
                              "Mat depth must be Float32",
                              "Mat must have exactly one channel");
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        mat->value.at<float>(static_cast<int>(row),
                             static_cast<int>(column)) = value;
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_get_float64(const opencv_core_mat_handle *mat, int32_t row,
                            int32_t column, double *out_value) {
    clear_error();

    if (out_value == nullptr) {
        return invalid_argument("out_value must not be null");
    }

    *out_value = 0.0;

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        const opencv_core_status status =
            validate_typed_at(mat->value, row, column, CV_64F, 1,
                              "Mat depth must be Float64",
                              "Mat must have exactly one channel");
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        *out_value = mat->value.at<double>(static_cast<int>(row),
                                           static_cast<int>(column));
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_classify_float64(const opencv_core_mat_handle *mat,
                                 int32_t row, int32_t column,
                                 int32_t *out_classification) {
    clear_error();

    if (out_classification == nullptr) {
        return invalid_argument("out_classification must not be null");
    }

    *out_classification = OPENCV_CORE_FLOAT64_FINITE;

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        const opencv_core_status status =
            validate_typed_at(mat->value, row, column, CV_64F, 1,
                              "Mat depth must be Float64",
                              "Mat must have exactly one channel");
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        const double value = mat->value.at<double>(static_cast<int>(row),
                                                   static_cast<int>(column));
        if (std::isnan(value)) {
            *out_classification = OPENCV_CORE_FLOAT64_NOT_A_NUMBER;
        } else if (std::isinf(value)) {
            *out_classification = value > 0.0
                                      ? OPENCV_CORE_FLOAT64_POSITIVE_INFINITY
                                      : OPENCV_CORE_FLOAT64_NEGATIVE_INFINITY;
        }
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_set_float64(opencv_core_mat_handle *mat, int32_t row,
                            int32_t column, double value) {
    clear_error();

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        const opencv_core_status status =
            validate_typed_at(mat->value, row, column, CV_64F, 1,
                              "Mat depth must be Float64",
                              "Mat must have exactly one channel");
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        mat->value.at<double>(static_cast<int>(row),
                              static_cast<int>(column)) = value;
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_get_float16(const opencv_core_mat_handle *mat, int32_t row,
                            int32_t column, uint16_t *out_value) {
    clear_error();

    if (out_value == nullptr) {
        return invalid_argument("out_value must not be null");
    }

    *out_value = 0;

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        const opencv_core_status status =
            validate_typed_at(mat->value, row, column, CV_16F, 1,
                              "Mat depth must be Float16",
                              "Mat must have exactly one channel");
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        const opencv_core_float16_storage value =
            mat->value.at<opencv_core_float16_storage>(
                static_cast<int>(row), static_cast<int>(column));
        *out_value = float16_bits_from_storage(value);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_set_float16(opencv_core_mat_handle *mat, int32_t row,
                            int32_t column, uint16_t value) {
    clear_error();

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        const opencv_core_status status =
            validate_typed_at(mat->value, row, column, CV_16F, 1,
                              "Mat depth must be Float16",
                              "Mat must have exactly one channel");
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        mat->value.at<opencv_core_float16_storage>(
            static_cast<int>(row), static_cast<int>(column)) =
            float16_storage_from_bits(value);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_get_uint8_nd(const opencv_core_mat_handle *mat, int32_t ndims,
                             const int32_t *indices, uint8_t *out_value) {
    clear_error();

    if (out_value == nullptr) {
        return invalid_argument("out_value must not be null");
    }

    *out_value = 0;

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        int opencv_indices[maximum_mat_dimensions];
        const opencv_core_status status =
            prepare_nd_typed_at(mat->value, ndims, indices, opencv_indices,
                                sizeof(uint8_t));
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        *out_value = mat->value.at<uint8_t>(opencv_indices);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_set_uint8_nd(opencv_core_mat_handle *mat, int32_t ndims,
                             const int32_t *indices, uint8_t value) {
    clear_error();

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        int opencv_indices[maximum_mat_dimensions];
        const opencv_core_status status =
            prepare_nd_typed_at(mat->value, ndims, indices, opencv_indices,
                                sizeof(uint8_t));
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        mat->value.at<uint8_t>(opencv_indices) = value;
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_get_int8_nd(const opencv_core_mat_handle *mat, int32_t ndims,
                            const int32_t *indices, int8_t *out_value) {
    clear_error();

    if (out_value == nullptr) {
        return invalid_argument("out_value must not be null");
    }

    *out_value = 0;

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        int opencv_indices[maximum_mat_dimensions];
        const opencv_core_status status =
            prepare_nd_typed_at(mat->value, ndims, indices, opencv_indices,
                                sizeof(int8_t));
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        *out_value = mat->value.at<int8_t>(opencv_indices);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_set_int8_nd(opencv_core_mat_handle *mat, int32_t ndims,
                            const int32_t *indices, int8_t value) {
    clear_error();

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        int opencv_indices[maximum_mat_dimensions];
        const opencv_core_status status =
            prepare_nd_typed_at(mat->value, ndims, indices, opencv_indices,
                                sizeof(int8_t));
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        mat->value.at<int8_t>(opencv_indices) = value;
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_get_uint16_nd(const opencv_core_mat_handle *mat, int32_t ndims,
                              const int32_t *indices, uint16_t *out_value) {
    clear_error();

    if (out_value == nullptr) {
        return invalid_argument("out_value must not be null");
    }

    *out_value = 0;

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        int opencv_indices[maximum_mat_dimensions];
        const opencv_core_status status =
            prepare_nd_typed_at(mat->value, ndims, indices, opencv_indices,
                                sizeof(uint16_t));
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        *out_value = mat->value.at<uint16_t>(opencv_indices);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_set_uint16_nd(opencv_core_mat_handle *mat, int32_t ndims,
                              const int32_t *indices, uint16_t value) {
    clear_error();

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        int opencv_indices[maximum_mat_dimensions];
        const opencv_core_status status =
            prepare_nd_typed_at(mat->value, ndims, indices, opencv_indices,
                                sizeof(uint16_t));
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        mat->value.at<uint16_t>(opencv_indices) = value;
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_get_int16_nd(const opencv_core_mat_handle *mat, int32_t ndims,
                             const int32_t *indices, int16_t *out_value) {
    clear_error();

    if (out_value == nullptr) {
        return invalid_argument("out_value must not be null");
    }

    *out_value = 0;

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        int opencv_indices[maximum_mat_dimensions];
        const opencv_core_status status =
            prepare_nd_typed_at(mat->value, ndims, indices, opencv_indices,
                                sizeof(int16_t));
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        *out_value = mat->value.at<int16_t>(opencv_indices);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_set_int16_nd(opencv_core_mat_handle *mat, int32_t ndims,
                             const int32_t *indices, int16_t value) {
    clear_error();

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        int opencv_indices[maximum_mat_dimensions];
        const opencv_core_status status =
            prepare_nd_typed_at(mat->value, ndims, indices, opencv_indices,
                                sizeof(int16_t));
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        mat->value.at<int16_t>(opencv_indices) = value;
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_get_int32_nd(const opencv_core_mat_handle *mat, int32_t ndims,
                             const int32_t *indices, int32_t *out_value) {
    clear_error();

    if (out_value == nullptr) {
        return invalid_argument("out_value must not be null");
    }

    *out_value = 0;

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        int opencv_indices[maximum_mat_dimensions];
        const opencv_core_status status =
            prepare_nd_typed_at(mat->value, ndims, indices, opencv_indices,
                                sizeof(int32_t));
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        *out_value =
            static_cast<int32_t>(mat->value.at<int>(opencv_indices));
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_set_int32_nd(opencv_core_mat_handle *mat, int32_t ndims,
                             const int32_t *indices, int32_t value) {
    clear_error();

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        int opencv_indices[maximum_mat_dimensions];
        const opencv_core_status status =
            prepare_nd_typed_at(mat->value, ndims, indices, opencv_indices,
                                sizeof(int32_t));
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        mat->value.at<int>(opencv_indices) = static_cast<int>(value);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_get_float32_nd(const opencv_core_mat_handle *mat,
                               int32_t ndims, const int32_t *indices,
                               float *out_value) {
    clear_error();

    if (out_value == nullptr) {
        return invalid_argument("out_value must not be null");
    }

    *out_value = 0.0F;

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        int opencv_indices[maximum_mat_dimensions];
        const opencv_core_status status =
            prepare_nd_typed_at(mat->value, ndims, indices, opencv_indices,
                                sizeof(float));
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        *out_value = mat->value.at<float>(opencv_indices);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_set_float32_nd(opencv_core_mat_handle *mat, int32_t ndims,
                               const int32_t *indices, float value) {
    clear_error();

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        int opencv_indices[maximum_mat_dimensions];
        const opencv_core_status status =
            prepare_nd_typed_at(mat->value, ndims, indices, opencv_indices,
                                sizeof(float));
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        mat->value.at<float>(opencv_indices) = value;
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_get_float64_nd(const opencv_core_mat_handle *mat,
                               int32_t ndims, const int32_t *indices,
                               double *out_value) {
    clear_error();

    if (out_value == nullptr) {
        return invalid_argument("out_value must not be null");
    }

    *out_value = 0.0;

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        int opencv_indices[maximum_mat_dimensions];
        const opencv_core_status status =
            prepare_nd_typed_at(mat->value, ndims, indices, opencv_indices,
                                sizeof(double));
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        *out_value = mat->value.at<double>(opencv_indices);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_set_float64_nd(opencv_core_mat_handle *mat, int32_t ndims,
                               const int32_t *indices, double value) {
    clear_error();

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        int opencv_indices[maximum_mat_dimensions];
        const opencv_core_status status =
            prepare_nd_typed_at(mat->value, ndims, indices, opencv_indices,
                                sizeof(double));
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        mat->value.at<double>(opencv_indices) = value;
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_get_float16_nd(const opencv_core_mat_handle *mat,
                               int32_t ndims, const int32_t *indices,
                               uint16_t *out_value) {
    clear_error();

    if (out_value == nullptr) {
        return invalid_argument("out_value must not be null");
    }

    *out_value = 0;

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        int opencv_indices[maximum_mat_dimensions];
        const opencv_core_status status =
            prepare_nd_typed_at(mat->value, ndims, indices, opencv_indices,
                                sizeof(opencv_core_float16_storage));
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        const opencv_core_float16_storage value =
            mat->value.at<opencv_core_float16_storage>(opencv_indices);
        *out_value = float16_bits_from_storage(value);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_set_float16_nd(opencv_core_mat_handle *mat, int32_t ndims,
                               const int32_t *indices, uint16_t value) {
    clear_error();

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        int opencv_indices[maximum_mat_dimensions];
        const opencv_core_status status =
            prepare_nd_typed_at(mat->value, ndims, indices, opencv_indices,
                                sizeof(opencv_core_float16_storage));
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        mat->value.at<opencv_core_float16_storage>(opencv_indices) =
            float16_storage_from_bits(value);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}


opencv_core_status
opencv_core_mat_read_uint8_row(const opencv_core_mat_handle *mat, int32_t row,
                               uint8_t *data, uint64_t element_count) {
    clear_error();
 
    if (data == nullptr && element_count != 0) {
        return invalid_argument("data must not be null when element_count is nonzero");
    }
 
    try {
        const uint8_t *row_data = nullptr;
        std::size_t byte_count = 0;
        const opencv_core_status status =
            prepare_row(mat, row, element_count, CV_8U,
                        "Mat depth must be UInt8", row_data, byte_count);
        if (status != OPENCV_CORE_OK) {
            return status;
        }
 
        if (byte_count != 0) {
            std::memcpy(data, row_data, byte_count);
        }
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}
 
opencv_core_status
opencv_core_mat_write_uint8_row(opencv_core_mat_handle *mat, int32_t row,
                                const uint8_t *data, uint64_t element_count) {
    clear_error();
 
    if (data == nullptr && element_count != 0) {
        return invalid_argument("data must not be null when element_count is nonzero");
    }
 
    try {
        const uint8_t *row_data = nullptr;
        std::size_t byte_count = 0;
        const opencv_core_status status =
            prepare_row(mat, row, element_count, CV_8U,
                        "Mat depth must be UInt8", row_data, byte_count);
        if (status != OPENCV_CORE_OK) {
            return status;
        }
 
        if (byte_count != 0) {
            std::memcpy(const_cast<uint8_t *>(row_data), data, byte_count);
        }
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}
 
opencv_core_status
opencv_core_mat_read_int8_row(const opencv_core_mat_handle *mat, int32_t row,
                              int8_t *data, uint64_t element_count) {
    clear_error();

    if (data == nullptr && element_count != 0) {
        return invalid_argument(
            "data must not be null when element_count is nonzero");
    }

    try {
        const int8_t *row_data = nullptr;
        std::size_t byte_count = 0;
        const opencv_core_status status =
            prepare_row(mat, row, element_count, CV_8S,
                        "Mat depth must be Int8", row_data, byte_count);
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        if (byte_count != 0) {
            std::memcpy(data, row_data, byte_count);
        }
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_write_int8_row(opencv_core_mat_handle *mat, int32_t row,
                               const int8_t *data, uint64_t element_count) {
    clear_error();

    if (data == nullptr && element_count != 0) {
        return invalid_argument(
            "data must not be null when element_count is nonzero");
    }

    try {
        const int8_t *row_data = nullptr;
        std::size_t byte_count = 0;
        const opencv_core_status status =
            prepare_row(mat, row, element_count, CV_8S,
                        "Mat depth must be Int8", row_data, byte_count);
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        if (byte_count != 0) {
            std::memcpy(const_cast<int8_t *>(row_data), data, byte_count);
        }
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_read_uint16_row(const opencv_core_mat_handle *mat, int32_t row,
                                uint16_t *data, uint64_t element_count) {
    clear_error();

    if (data == nullptr && element_count != 0) {
        return invalid_argument(
            "data must not be null when element_count is nonzero");
    }

    try {
        const uint16_t *row_data = nullptr;
        std::size_t byte_count = 0;
        const opencv_core_status status =
            prepare_row(mat, row, element_count, CV_16U,
                        "Mat depth must be UInt16", row_data, byte_count);
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        if (byte_count != 0) {
            std::memcpy(data, row_data, byte_count);
        }
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_write_uint16_row(opencv_core_mat_handle *mat, int32_t row,
                                 const uint16_t *data, uint64_t element_count) {
    clear_error();

    if (data == nullptr && element_count != 0) {
        return invalid_argument(
            "data must not be null when element_count is nonzero");
    }

    try {
        const uint16_t *row_data = nullptr;
        std::size_t byte_count = 0;
        const opencv_core_status status =
            prepare_row(mat, row, element_count, CV_16U,
                        "Mat depth must be UInt16", row_data, byte_count);
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        if (byte_count != 0) {
            std::memcpy(const_cast<uint16_t *>(row_data), data, byte_count);
        }
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_read_int16_row(const opencv_core_mat_handle *mat, int32_t row,
                               int16_t *data, uint64_t element_count) {
    clear_error();

    if (data == nullptr && element_count != 0) {
        return invalid_argument(
            "data must not be null when element_count is nonzero");
    }

    try {
        const int16_t *row_data = nullptr;
        std::size_t byte_count = 0;
        const opencv_core_status status =
            prepare_row(mat, row, element_count, CV_16S,
                        "Mat depth must be Int16", row_data, byte_count);
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        if (byte_count != 0) {
            std::memcpy(data, row_data, byte_count);
        }
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_write_int16_row(opencv_core_mat_handle *mat, int32_t row,
                                const int16_t *data, uint64_t element_count) {
    clear_error();

    if (data == nullptr && element_count != 0) {
        return invalid_argument(
            "data must not be null when element_count is nonzero");
    }

    try {
        const int16_t *row_data = nullptr;
        std::size_t byte_count = 0;
        const opencv_core_status status =
            prepare_row(mat, row, element_count, CV_16S,
                        "Mat depth must be Int16", row_data, byte_count);
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        if (byte_count != 0) {
            std::memcpy(const_cast<int16_t *>(row_data), data, byte_count);
        }
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_read_int32_row(const opencv_core_mat_handle *mat, int32_t row,
                               int32_t *data, uint64_t element_count) {
    clear_error();

    if (data == nullptr && element_count != 0) {
        return invalid_argument(
            "data must not be null when element_count is nonzero");
    }

    try {
        const int32_t *row_data = nullptr;
        std::size_t byte_count = 0;
        const opencv_core_status status =
            prepare_row(mat, row, element_count, CV_32S,
                        "Mat depth must be Int32", row_data, byte_count);
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        if (byte_count != 0) {
            std::memcpy(data, row_data, byte_count);
        }
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_write_int32_row(opencv_core_mat_handle *mat, int32_t row,
                                const int32_t *data, uint64_t element_count) {
    clear_error();

    if (data == nullptr && element_count != 0) {
        return invalid_argument(
            "data must not be null when element_count is nonzero");
    }

    try {
        const int32_t *row_data = nullptr;
        std::size_t byte_count = 0;
        const opencv_core_status status =
            prepare_row(mat, row, element_count, CV_32S,
                        "Mat depth must be Int32", row_data, byte_count);
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        if (byte_count != 0) {
            std::memcpy(const_cast<int32_t *>(row_data), data, byte_count);
        }
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_read_float32_row(const opencv_core_mat_handle *mat,
                                 int32_t row, float *data,
                                 uint64_t element_count) {
    clear_error();
 
    if (data == nullptr && element_count != 0) {
        return invalid_argument("data must not be null when element_count is nonzero");
    }
 
    try {
        const float *row_data = nullptr;
        std::size_t byte_count = 0;
        const opencv_core_status status =
            prepare_row(mat, row, element_count, CV_32F,
                        "Mat depth must be Float32", row_data, byte_count);
        if (status != OPENCV_CORE_OK) {
            return status;
        }
 
        if (byte_count != 0) {
            std::memcpy(data, row_data, byte_count);
        }
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}
 
opencv_core_status
opencv_core_mat_write_float32_row(opencv_core_mat_handle *mat, int32_t row,
                                  const float *data, uint64_t element_count) {
    clear_error();
 
    if (data == nullptr && element_count != 0) {
        return invalid_argument("data must not be null when element_count is nonzero");
    }
 
    try {
        const float *row_data = nullptr;
        std::size_t byte_count = 0;
        const opencv_core_status status =
            prepare_row(mat, row, element_count, CV_32F,
                        "Mat depth must be Float32", row_data, byte_count);
        if (status != OPENCV_CORE_OK) {
            return status;
        }
 
        if (byte_count != 0) {
            std::memcpy(const_cast<float *>(row_data), data, byte_count);
        }
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_borrow_row_data(opencv_core_mat_handle *mat, int32_t row,
                                void **out_data, uint64_t *out_byte_count) {
    clear_error();

    if (out_data != nullptr) {
        *out_data = nullptr;
    }
    if (out_byte_count != nullptr) {
        *out_byte_count = 0;
    }

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    if (out_data == nullptr) {
        return invalid_argument("out_data must not be null");
    }

    if (out_byte_count == nullptr) {
        return invalid_argument("out_byte_count must not be null");
    }

    if (row < 0) {
        return invalid_argument("row must not be negative");
    }

    try {
        // ABI safety: the shim itself forms a row pointer and reports
        // columns * elemSize() bytes. A non-2-D Mat, a missing data
        // pointer, or an out-of-range row would make that pointer
        // arithmetic undefined.
        if (mat->value.dims != 2) {
            return invalid_argument("Mat must be two-dimensional");
        }

        if (row >= mat->value.rows) {
            return invalid_argument("row is outside Mat bounds");
        }

        if (mat->value.data == nullptr) {
            return invalid_argument("Mat has no row storage");
        }

        const size_t columns = static_cast<size_t>(mat->value.cols);
        const size_t element_size = mat->value.elemSize();
        size_t logical_row_bytes = 0;
        if (!checked_size_mul(columns, element_size, &logical_row_bytes)) {
            return invalid_argument(
                "row byte count exceeds the native size range");
        }

        uint64_t abi_byte_count = 0;
        if (!size_to_abi(logical_row_bytes, abi_byte_count)) {
            return invalid_argument("row byte count exceeds the C ABI size range");
        }

        *out_data = mat->value.ptr(static_cast<int>(row));
        *out_byte_count = abi_byte_count;
        return OPENCV_CORE_OK;
    } catch (...) {
        *out_data = nullptr;
        *out_byte_count = 0;
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_borrow_contiguous_data(opencv_core_mat_handle *mat,
                                       void **out_data,
                                       uint64_t *out_byte_count) {
    clear_error();

    if (out_data != nullptr) {
        *out_data = nullptr;
    }
    if (out_byte_count != nullptr) {
        *out_byte_count = 0;
    }

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    if (out_data == nullptr) {
        return invalid_argument("out_data must not be null");
    }

    if (out_byte_count == nullptr) {
        return invalid_argument("out_byte_count must not be null");
    }

    try {
        const cv::Mat &value = mat->value;

        // ABI safety: the shim itself reads size.p[0 .. dims - 1]. A
        // dimension count outside OpenCV's 0 .. 32 domain would index past
        // the header's size array.
        if (value.dims < 0 || value.dims > maximum_mat_dimensions) {
            return invalid_argument("Mat dimension count is invalid");
        }

        // A default Mat has zero dimensions and zero logical elements;
        // size.p must not be interpreted as an extent list.
        if (value.dims == 0) {
            return OPENCV_CORE_OK;
        }

        size_t element_count = 1;
        for (int axis = 0; axis < value.dims; ++axis) {
            const int extent = value.size.p[axis];
            // ABI safety: a negative extent converted to size_t would wrap
            // into a huge byte count that the caller would overlay.
            if (extent < 0) {
                return invalid_argument("Mat extent must not be negative");
            }
            if (!checked_size_mul(element_count, static_cast<size_t>(extent),
                                  &element_count)) {
                return invalid_argument(
                    "Mat element count exceeds the native size range");
            }
        }

        // No logical storage exists; never report or invent an address.
        if (element_count == 0) {
            return OPENCV_CORE_OK;
        }

        // ABI safety: the reported byte count asserts that
        // element_count * elemSize() bytes starting at data are exactly
        // the Mat's elements. That only holds for continuous storage; for
        // a gapped N-D Slice or 2-D Region the span would include gap
        // bytes and could extend past the end of the allocation.
        if (!value.isContinuous()) {
            return invalid_argument("Mat must be continuous");
        }

        // ABI safety: a nonempty overlay needs a real storage address.
        if (value.data == nullptr) {
            return invalid_argument("Mat has no storage");
        }

        size_t logical_bytes = 0;
        if (!checked_size_mul(element_count, value.elemSize(),
                              &logical_bytes)) {
            return invalid_argument(
                "Mat byte count exceeds the native size range");
        }

        uint64_t abi_byte_count = 0;
        if (!size_to_abi(logical_bytes, abi_byte_count)) {
            return invalid_argument(
                "Mat byte count exceeds the C ABI size range");
        }

        *out_data = static_cast<void *>(value.data);
        *out_byte_count = abi_byte_count;
        return OPENCV_CORE_OK;
    } catch (...) {
        *out_data = nullptr;
        *out_byte_count = 0;
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_read_uint8_vec3_row(const opencv_core_mat_handle *mat,
                                    int32_t row, uint8_t *data,
                                    uint64_t element_count) {
    clear_error();

    if (data == nullptr && element_count != 0) {
        return invalid_argument(
            "data must not be null when element_count is nonzero");
    }

    try {
        const cv::Vec<uint8_t, 3> *row_data = nullptr;
        const opencv_core_status status =
            prepare_vector_row(mat, row, element_count, CV_8U,
                               "Mat depth must be UInt8",
                               "Mat must have exactly three channels", row_data);
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        for (std::size_t column = 0;
             column < static_cast<std::size_t>(element_count); ++column) {
            const std::size_t offset = column * 3;
            data[offset] = row_data[column][0];
            data[offset + 1] = row_data[column][1];
            data[offset + 2] = row_data[column][2];
        }
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_write_uint8_vec3_row(opencv_core_mat_handle *mat, int32_t row,
                                     const uint8_t *data,
                                     uint64_t element_count) {
    clear_error();

    if (data == nullptr && element_count != 0) {
        return invalid_argument(
            "data must not be null when element_count is nonzero");
    }

    try {
        const cv::Vec<uint8_t, 3> *const_row_data = nullptr;
        const opencv_core_status status =
            prepare_vector_row(mat, row, element_count, CV_8U,
                               "Mat depth must be UInt8",
                               "Mat must have exactly three channels", const_row_data);
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        cv::Vec<uint8_t, 3> *const row_data =
            const_cast<cv::Vec<uint8_t, 3> *>(const_row_data);
        for (std::size_t column = 0;
             column < static_cast<std::size_t>(element_count); ++column) {
            const std::size_t offset = column * 3;
            assign_vec(row_data[column],
                       cv::Vec<uint8_t, 3>(data[offset], data[offset + 1],
                                           data[offset + 2]));
        }
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_read_uint16_vec3_row(const opencv_core_mat_handle *mat,
                                     int32_t row, uint16_t *data,
                                     uint64_t element_count) {
    clear_error();
    if (data == nullptr && element_count != 0)
        return invalid_argument(
            "data must not be null when element_count is nonzero");
    try {
        const cv::Vec<uint16_t, 3> *row_data = nullptr;
        const auto status = prepare_vector_row(
            mat, row, element_count, CV_16U, "Mat depth must be UInt16",
            "Mat must have exactly three channels", row_data);
        if (status != OPENCV_CORE_OK)
            return status;
        for (std::size_t column = 0;
             column < static_cast<std::size_t>(element_count); ++column) {
            const std::size_t offset = column * 3;
            data[offset] = row_data[column][0];
            data[offset + 1] = row_data[column][1];
            data[offset + 2] = row_data[column][2];
        }
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_read_int32_vec3_row(const opencv_core_mat_handle *mat,
                                    int32_t row, int32_t *data,
                                    uint64_t element_count) {
    clear_error();
    if (data == nullptr && element_count != 0)
        return invalid_argument("data must not be null when element_count is nonzero");
    try {
        const cv::Vec<int, 3> *row_data = nullptr;
        // ABI safety: the helper checks layout, row bounds and scalar-count arithmetic before indexing.
        const auto status = prepare_vector_row(
            mat, row, element_count, CV_32S, "Mat depth must be Int32",
            "Mat must have exactly three channels", row_data);
        if (status != OPENCV_CORE_OK) return status;
        for (std::size_t column = 0;
             column < static_cast<std::size_t>(element_count); ++column)
            for (std::size_t component = 0; component < 3; ++component)
                data[column * 3 + component] =
                    static_cast<int32_t>(row_data[column][component]);
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status
opencv_core_mat_write_int32_vec3_row(opencv_core_mat_handle *mat,
                                     int32_t row, const int32_t *data,
                                     uint64_t element_count) {
    clear_error();
    if (data == nullptr && element_count != 0)
        return invalid_argument("data must not be null when element_count is nonzero");
    try {
        const cv::Vec<int, 3> *const_row_data = nullptr;
        // ABI safety: the helper checks layout, row bounds and scalar-count arithmetic before indexing.
        const auto status = prepare_vector_row(
            mat, row, element_count, CV_32S, "Mat depth must be Int32",
            "Mat must have exactly three channels", const_row_data);
        if (status != OPENCV_CORE_OK) return status;
        auto *row_data = const_cast<cv::Vec<int, 3> *>(const_row_data);
        for (std::size_t column = 0;
             column < static_cast<std::size_t>(element_count); ++column)
            assign_vec(row_data[column],
                       cv::Vec<int, 3>(static_cast<int>(data[column * 3]),
                                       static_cast<int>(data[column * 3 + 1]),
                                       static_cast<int>(data[column * 3 + 2])));
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status
opencv_core_mat_read_int16_vec3_row(const opencv_core_mat_handle *mat,
                                    int32_t row, int16_t *data,
                                    uint64_t element_count) {
    clear_error();
    if (data == nullptr && element_count != 0)
        return invalid_argument("data must not be null when element_count is nonzero");
    try {
        const cv::Vec<short, 3> *row_data = nullptr;
        // ABI safety: prepare_vector_row checks typed storage and buffer arithmetic before indexing.
        const auto status = prepare_vector_row(
            mat, row, element_count, CV_16S, "Mat depth must be Int16",
            "Mat must have exactly three channels", row_data);
        if (status != OPENCV_CORE_OK) return status;
        for (std::size_t column = 0;
             column < static_cast<std::size_t>(element_count); ++column) {
            const std::size_t offset = column * 3;
            data[offset] = row_data[column][0];
            data[offset + 1] = row_data[column][1];
            data[offset + 2] = row_data[column][2];
        }
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status
opencv_core_mat_write_int16_vec3_row(opencv_core_mat_handle *mat,
                                     int32_t row, const int16_t *data,
                                     uint64_t element_count) {
    clear_error();
    if (data == nullptr && element_count != 0)
        return invalid_argument("data must not be null when element_count is nonzero");
    try {
        const cv::Vec<short, 3> *const_row_data = nullptr;
        // ABI safety: prepare_vector_row checks typed storage and buffer arithmetic before indexing.
        const auto status = prepare_vector_row(
            mat, row, element_count, CV_16S, "Mat depth must be Int16",
            "Mat must have exactly three channels", const_row_data);
        if (status != OPENCV_CORE_OK) return status;
        auto *row_data = const_cast<cv::Vec<short, 3> *>(const_row_data);
        for (std::size_t column = 0;
             column < static_cast<std::size_t>(element_count); ++column) {
            const std::size_t offset = column * 3;
            assign_vec(row_data[column], cv::Vec<short, 3>(
                data[offset], data[offset + 1], data[offset + 2]));
        }
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status
opencv_core_mat_write_uint16_vec3_row(opencv_core_mat_handle *mat, int32_t row,
                                      const uint16_t *data,
                                      uint64_t element_count) {
    clear_error();
    if (data == nullptr && element_count != 0)
        return invalid_argument(
            "data must not be null when element_count is nonzero");
    try {
        const cv::Vec<uint16_t, 3> *const_row_data = nullptr;
        const auto status = prepare_vector_row(
            mat, row, element_count, CV_16U, "Mat depth must be UInt16",
            "Mat must have exactly three channels", const_row_data);
        if (status != OPENCV_CORE_OK)
            return status;
        auto *row_data = const_cast<cv::Vec<uint16_t, 3> *>(const_row_data);
        for (std::size_t column = 0;
             column < static_cast<std::size_t>(element_count); ++column) {
            const std::size_t offset = column * 3;
            assign_vec(row_data[column],
                       cv::Vec<uint16_t, 3>(data[offset], data[offset + 1],
                                            data[offset + 2]));
        }
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_read_float32_vec3_row(const opencv_core_mat_handle *mat,
                                      int32_t row, float *data,
                                      uint64_t element_count) {
    clear_error();

    if (data == nullptr && element_count != 0) {
        return invalid_argument(
            "data must not be null when element_count is nonzero");
    }

    try {
        const cv::Vec<float, 3> *row_data = nullptr;
        const opencv_core_status status =
            prepare_vector_row(mat, row, element_count, CV_32F,
                               "Mat depth must be Float32",
                               "Mat must have exactly three channels", row_data);
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        for (std::size_t column = 0;
             column < static_cast<std::size_t>(element_count); ++column) {
            const std::size_t offset = column * 3;
            data[offset] = row_data[column][0];
            data[offset + 1] = row_data[column][1];
            data[offset + 2] = row_data[column][2];
        }
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_write_float32_vec3_row(opencv_core_mat_handle *mat,
                                       int32_t row, const float *data,
                                       uint64_t element_count) {
    clear_error();

    if (data == nullptr && element_count != 0) {
        return invalid_argument(
            "data must not be null when element_count is nonzero");
    }

    try {
        const cv::Vec<float, 3> *const_row_data = nullptr;
        const opencv_core_status status =
            prepare_vector_row(mat, row, element_count, CV_32F,
                               "Mat depth must be Float32",
                               "Mat must have exactly three channels", const_row_data);
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        cv::Vec<float, 3> *const row_data =
            const_cast<cv::Vec<float, 3> *>(const_row_data);
        for (std::size_t column = 0;
             column < static_cast<std::size_t>(element_count); ++column) {
            const std::size_t offset = column * 3;
            assign_vec(row_data[column],
                       cv::Vec<float, 3>(data[offset], data[offset + 1],
                                         data[offset + 2]));
        }
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_read_float64_vec3_row(const opencv_core_mat_handle *mat,
                                      int32_t row, double *data,
                                      uint64_t element_count) {
    clear_error();
    if (data == nullptr && element_count != 0) {
        return invalid_argument("data must not be null when element_count is nonzero");
    }
    try {
        const cv::Vec<double, 3> *row_data = nullptr;
        const opencv_core_status status = prepare_vector_row(
            mat, row, element_count, CV_64F, "Mat depth must be Float64",
            "Mat must have exactly three channels", row_data);
        if (status != OPENCV_CORE_OK) {
            return status;
        }
        for (std::size_t column = 0;
             column < static_cast<std::size_t>(element_count); ++column) {
            const std::size_t offset = column * 3;
            data[offset] = row_data[column][0];
            data[offset + 1] = row_data[column][1];
            data[offset + 2] = row_data[column][2];
        }
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_write_float64_vec3_row(opencv_core_mat_handle *mat,
                                       int32_t row, const double *data,
                                       uint64_t element_count) {
    clear_error();
    if (data == nullptr && element_count != 0) {
        return invalid_argument("data must not be null when element_count is nonzero");
    }
    try {
        const cv::Vec<double, 3> *const_row_data = nullptr;
        const opencv_core_status status = prepare_vector_row(
            mat, row, element_count, CV_64F, "Mat depth must be Float64",
            "Mat must have exactly three channels", const_row_data);
        if (status != OPENCV_CORE_OK) {
            return status;
        }
        cv::Vec<double, 3> *row_data =
            const_cast<cv::Vec<double, 3> *>(const_row_data);
        for (std::size_t column = 0;
             column < static_cast<std::size_t>(element_count); ++column) {
            const std::size_t offset = column * 3;
            assign_vec(row_data[column],
                       cv::Vec<double, 3>(data[offset], data[offset + 1],
                                          data[offset + 2]));
        }
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_read_float16_vec3_row(const opencv_core_mat_handle *mat,
                                      int32_t row, uint16_t *data,
                                      uint64_t element_count) {
    clear_error();

    if (data == nullptr && element_count != 0) {
        return invalid_argument(
            "data must not be null when element_count is nonzero");
    }

    try {
        const uint8_t *row_data = nullptr;
        std::size_t byte_count = 0;
        const opencv_core_status status = prepare_float16_vec3_row(
            mat, row, element_count, row_data, byte_count);
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        if (byte_count != 0) {
            std::memcpy(data, row_data, byte_count);
        }
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_write_float16_vec3_row(opencv_core_mat_handle *mat,
                                       int32_t row, const uint16_t *data,
                                       uint64_t element_count) {
    clear_error();

    if (data == nullptr && element_count != 0) {
        return invalid_argument(
            "data must not be null when element_count is nonzero");
    }

    try {
        const uint8_t *row_data = nullptr;
        std::size_t byte_count = 0;
        const opencv_core_status status = prepare_float16_vec3_row(
            mat, row, element_count, row_data, byte_count);
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        if (byte_count != 0) {
            std::memcpy(const_cast<uint8_t *>(row_data), data, byte_count);
        }
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_get_float16_vec2(const opencv_core_mat_handle *mat,
                                 int32_t row, int32_t column,
                                 opencv_core_float16_vec2 *out_value) {
    return float16_vector_get(mat, row, column, out_value);
}

opencv_core_status
opencv_core_mat_set_float16_vec2(opencv_core_mat_handle *mat, int32_t row,
                                 int32_t column,
                                 const opencv_core_float16_vec2 *value) {
    return float16_vector_set(mat, row, column, value);
}

opencv_core_status
opencv_core_mat_get_float16_vec2_nd(const opencv_core_mat_handle *mat,
                                    int32_t ndims, const int32_t *indices,
                                    opencv_core_float16_vec2 *out_value) {
    return float16_vector_get_nd(mat, ndims, indices, out_value);
}

opencv_core_status
opencv_core_mat_set_float16_vec2_nd(opencv_core_mat_handle *mat,
                                    int32_t ndims, const int32_t *indices,
                                    const opencv_core_float16_vec2 *value) {
    return float16_vector_set_nd(mat, ndims, indices, value);
}

opencv_core_status
opencv_core_mat_read_float16_vec2_row(const opencv_core_mat_handle *mat,
                                      int32_t row, uint16_t *data,
                                      uint64_t element_count) {
    return float16_vector_copy_row<opencv_core_float16_vec2>(
        mat, row, false, data, nullptr, element_count);
}

opencv_core_status
opencv_core_mat_write_float16_vec2_row(opencv_core_mat_handle *mat,
                                       int32_t row, const uint16_t *data,
                                       uint64_t element_count) {
    return float16_vector_copy_row<opencv_core_float16_vec2>(
        mat, row, true, nullptr, data, element_count);
}

opencv_core_status
opencv_core_mat_get_float16_vec4(const opencv_core_mat_handle *mat,
                                 int32_t row, int32_t column,
                                 opencv_core_float16_vec4 *out_value) {
    return float16_vector_get(mat, row, column, out_value);
}

opencv_core_status
opencv_core_mat_set_float16_vec4(opencv_core_mat_handle *mat, int32_t row,
                                 int32_t column,
                                 const opencv_core_float16_vec4 *value) {
    return float16_vector_set(mat, row, column, value);
}

opencv_core_status
opencv_core_mat_get_float16_vec4_nd(const opencv_core_mat_handle *mat,
                                    int32_t ndims, const int32_t *indices,
                                    opencv_core_float16_vec4 *out_value) {
    return float16_vector_get_nd(mat, ndims, indices, out_value);
}

opencv_core_status
opencv_core_mat_set_float16_vec4_nd(opencv_core_mat_handle *mat,
                                    int32_t ndims, const int32_t *indices,
                                    const opencv_core_float16_vec4 *value) {
    return float16_vector_set_nd(mat, ndims, indices, value);
}

opencv_core_status
opencv_core_mat_read_float16_vec4_row(const opencv_core_mat_handle *mat,
                                      int32_t row, uint16_t *data,
                                      uint64_t element_count) {
    return float16_vector_copy_row<opencv_core_float16_vec4>(
        mat, row, false, data, nullptr, element_count);
}

opencv_core_status
opencv_core_mat_write_float16_vec4_row(opencv_core_mat_handle *mat,
                                       int32_t row, const uint16_t *data,
                                       uint64_t element_count) {
    return float16_vector_copy_row<opencv_core_float16_vec4>(
        mat, row, true, nullptr, data, element_count);
}

opencv_core_status
opencv_core_mat_get_uint8_vec3(const opencv_core_mat_handle *mat, int32_t row,
                               int32_t column,
                               opencv_core_uint8_vec3 *out_value) {
    clear_error();

    if (out_value == nullptr) {
        return invalid_argument("out_value must not be null");
    }

    *out_value = {0, 0, 0};

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        const opencv_core_status status =
            validate_typed_at(mat->value, row, column, CV_8U, 3,
                              "Mat depth must be UInt8",
                              "Mat must have exactly three channels");
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        *out_value = from_opencv_vec3(
            mat->value.at<cv::Vec<uint8_t, 3>>(static_cast<int>(row),
                                                static_cast<int>(column)));
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_set_uint8_vec3(opencv_core_mat_handle *mat, int32_t row,
                               int32_t column,
                               const opencv_core_uint8_vec3 *value) {
    clear_error();

    if (value == nullptr) {
        return invalid_argument("value must not be null");
    }

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        const opencv_core_status status =
            validate_typed_at(mat->value, row, column, CV_8U, 3,
                              "Mat depth must be UInt8",
                              "Mat must have exactly three channels");
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        assign_vec(mat->value.at<cv::Vec<uint8_t, 3>>(static_cast<int>(row),
                                                      static_cast<int>(column)),
                   to_opencv_vec3(*value));
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

#define OPENCV_CORE_DEFINE_VEC2(name, native_scalar, abi_scalar, depth, message) \
opencv_core_status opencv_core_mat_get_##name##_vec2(                         \
    const opencv_core_mat_handle *mat, int32_t row, int32_t col,               \
    opencv_core_##name##_vec2 *out) {                                          \
    return vec2_get<native_scalar>(mat, row, col, out, depth, message);        \
}                                                                              \
opencv_core_status opencv_core_mat_set_##name##_vec2(                         \
    opencv_core_mat_handle *mat, int32_t row, int32_t col,                     \
    const opencv_core_##name##_vec2 *value) {                                  \
    return vec2_set<native_scalar>(mat, row, col, value, depth, message);      \
}                                                                              \
opencv_core_status opencv_core_mat_get_##name##_vec2_nd(                      \
    const opencv_core_mat_handle *mat, int32_t ndims, const int32_t *indices,  \
    opencv_core_##name##_vec2 *out) {                                          \
    return vec2_get_nd<native_scalar>(mat, ndims, indices, out, depth, message); \
}                                                                              \
opencv_core_status opencv_core_mat_set_##name##_vec2_nd(                      \
    opencv_core_mat_handle *mat, int32_t ndims, const int32_t *indices,        \
    const opencv_core_##name##_vec2 *value) {                                  \
    return vec2_set_nd<native_scalar>(mat, ndims, indices, value, depth, message); \
}                                                                              \
opencv_core_status opencv_core_mat_read_##name##_vec2_row(                    \
    const opencv_core_mat_handle *mat, int32_t row, abi_scalar *data,          \
    uint64_t count) {                                                          \
    return vec2_row<native_scalar, abi_scalar>(mat, row, data, count, depth, message, false); \
}                                                                              \
opencv_core_status opencv_core_mat_write_##name##_vec2_row(                   \
    opencv_core_mat_handle *mat, int32_t row, const abi_scalar *data,          \
    uint64_t count) {                                                          \
    return vec2_row<native_scalar, abi_scalar>(mat, row, const_cast<abi_scalar *>(data), count, depth, \
                    message, true);                                            \
}

OPENCV_CORE_DEFINE_VEC2(float32, float, float, CV_32F, "Mat depth must be Float32")
OPENCV_CORE_DEFINE_VEC2(float64, double, double, CV_64F, "Mat depth must be Float64")
OPENCV_CORE_DEFINE_VEC2(uint8, uint8_t, uint8_t, CV_8U, "Mat depth must be UInt8")
OPENCV_CORE_DEFINE_VEC2(uint16, uint16_t, uint16_t, CV_16U, "Mat depth must be UInt16")
OPENCV_CORE_DEFINE_VEC2(int16, short, int16_t, CV_16S, "Mat depth must be Int16")
OPENCV_CORE_DEFINE_VEC2(int32, int, int32_t, CV_32S, "Mat depth must be Int32")
// Native schar storage, int8_t ABI rows: vec2_row<schar, int8_t> converts
// each component explicitly and never reinterprets int8_t as schar storage.
OPENCV_CORE_DEFINE_VEC2(int8, schar, int8_t, CV_8S, "Mat depth must be Int8")
#undef OPENCV_CORE_DEFINE_VEC2

extern "C++" {
template <typename T, typename Abi>
opencv_core_status vec4_get(const opencv_core_mat_handle *mat, int32_t row,
                            int32_t column, Abi *out, int depth,
                            const char *message) {
    clear_error();
    if (out == nullptr) return invalid_argument("out_value must not be null");
    *out = {0, 0, 0, 0};
    if (mat == nullptr) return invalid_argument("Mat handle must not be null");
    try {
        const auto status = validate_typed_at(
            mat->value, row, column, depth, 4, message,
            "Mat must have exactly four channels");
        if (status != OPENCV_CORE_OK) return status;
        // ABI safety: at<T> dereferences an unchecked typed element address.
        if (mat->value.data == nullptr ||
            mat->value.elemSize() != sizeof(cv::Vec<T, 4>))
            return invalid_argument("Mat has no matching Vec4 storage");
        const auto &v = mat->value.at<cv::Vec<T, 4>>(row, column);
        *out = {v[0], v[1], v[2], v[3]};
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

template <typename T, typename Abi>
opencv_core_status vec4_set(opencv_core_mat_handle *mat, int32_t row,
                            int32_t column, const Abi *value, int depth,
                            const char *message) {
    clear_error();
    if (value == nullptr) return invalid_argument("value must not be null");
    if (mat == nullptr) return invalid_argument("Mat handle must not be null");
    try {
        const auto status = validate_typed_at(
            mat->value, row, column, depth, 4, message,
            "Mat must have exactly four channels");
        if (status != OPENCV_CORE_OK) return status;
        // ABI safety: at<T> dereferences an unchecked typed element address.
        if (mat->value.data == nullptr ||
            mat->value.elemSize() != sizeof(cv::Vec<T, 4>))
            return invalid_argument("Mat has no matching Vec4 storage");
        assign_vec(mat->value.at<cv::Vec<T, 4>>(row, column),
                   cv::Vec<T, 4>(value->component_0, value->component_1,
                                 value->component_2, value->component_3));
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

template <typename T, typename Abi>
opencv_core_status vec4_get_nd(const opencv_core_mat_handle *mat, int32_t ndims,
                               const int32_t *indices, Abi *out, int depth,
                               const char *message) {
    clear_error();
    if (out == nullptr) return invalid_argument("out_value must not be null");
    *out = {0, 0, 0, 0};
    if (mat == nullptr) return invalid_argument("Mat handle must not be null");
    try {
        int converted[maximum_mat_dimensions];
        const auto status = prepare_nd_vector_at(
            mat->value, ndims, indices, converted, depth, 4,
            sizeof(cv::Vec<T, 4>), message,
            "Mat must have exactly four channels");
        if (status != OPENCV_CORE_OK) return status;
        const auto &v = mat->value.at<cv::Vec<T, 4>>(converted);
        *out = {v[0], v[1], v[2], v[3]};
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

template <typename T, typename Abi>
opencv_core_status vec4_set_nd(opencv_core_mat_handle *mat, int32_t ndims,
                               const int32_t *indices, const Abi *value,
                               int depth, const char *message) {
    clear_error();
    if (value == nullptr) return invalid_argument("value must not be null");
    if (mat == nullptr) return invalid_argument("Mat handle must not be null");
    try {
        int converted[maximum_mat_dimensions];
        const auto status = prepare_nd_vector_at(
            mat->value, ndims, indices, converted, depth, 4,
            sizeof(cv::Vec<T, 4>), message,
            "Mat must have exactly four channels");
        if (status != OPENCV_CORE_OK) return status;
        assign_vec(mat->value.at<cv::Vec<T, 4>>(converted),
                   cv::Vec<T, 4>(value->component_0, value->component_1,
                                 value->component_2, value->component_3));
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

template <typename NativeT, typename AbiT>
opencv_core_status vec4_row(const opencv_core_mat_handle *mat, int32_t row,
                            AbiT *data, uint64_t count, int depth,
                            const char *message, bool write) {
    clear_error();
    if (data == nullptr && count != 0)
        return invalid_argument("row data must not be null");
    try {
        const cv::Vec<NativeT, 4> *values = nullptr;
        const auto status = prepare_vector_row(
            mat, row, count, depth, message,
            "Mat must have exactly four channels", values);
        if (status != OPENCV_CORE_OK) return status;
        // ABI safety: caller-buffer indexing must fit native byte arithmetic.
        if (count > std::numeric_limits<std::size_t>::max() /
                        (4 * sizeof(AbiT)))
            return invalid_argument("row scalar count exceeds native size");
        for (std::size_t column = 0; column < static_cast<std::size_t>(count);
             ++column) {
            for (std::size_t component = 0; component < 4; ++component) {
                if (write)
                    const_cast<cv::Vec<NativeT, 4> *>(values)[column][component] =
                        static_cast<NativeT>(data[column * 4 + component]);
                else
                    data[column * 4 + component] =
                        static_cast<AbiT>(values[column][component]);
            }
        }
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}
} // extern "C++"

#define OPENCV_CORE_DEFINE_VEC4(name, native_scalar, abi_scalar, depth, message) \
    opencv_core_status opencv_core_mat_get_##name##_vec4(                     \
        const opencv_core_mat_handle *mat, int32_t row, int32_t column,        \
        opencv_core_##name##_vec4 *out) {                                      \
        return vec4_get<native_scalar>(mat, row, column, out, depth, message); \
    }                                                                         \
    opencv_core_status opencv_core_mat_set_##name##_vec4(                     \
        opencv_core_mat_handle *mat, int32_t row, int32_t column,              \
        const opencv_core_##name##_vec4 *value) {                              \
        return vec4_set<native_scalar>(mat, row, column, value, depth, message); \
    }                                                                         \
    opencv_core_status opencv_core_mat_get_##name##_vec4_nd(                  \
        const opencv_core_mat_handle *mat, int32_t ndims,                      \
        const int32_t *indices, opencv_core_##name##_vec4 *out) {              \
        return vec4_get_nd<native_scalar>(mat, ndims, indices, out, depth, message); \
    }                                                                         \
    opencv_core_status opencv_core_mat_set_##name##_vec4_nd(                  \
        opencv_core_mat_handle *mat, int32_t ndims, const int32_t *indices,    \
        const opencv_core_##name##_vec4 *value) {                              \
        return vec4_set_nd<native_scalar>(mat, ndims, indices, value, depth, message);\
    }                                                                         \
    opencv_core_status opencv_core_mat_read_##name##_vec4_row(                \
        const opencv_core_mat_handle *mat, int32_t row, abi_scalar *data,      \
        uint64_t count) {                                                      \
        return vec4_row<native_scalar, abi_scalar>(mat, row, data, count, depth, message, false); \
    }                                                                         \
    opencv_core_status opencv_core_mat_write_##name##_vec4_row(               \
        opencv_core_mat_handle *mat, int32_t row, const abi_scalar *data,      \
        uint64_t count) {                                                      \
        return vec4_row<native_scalar, abi_scalar>(mat, row, const_cast<abi_scalar *>(data), count, depth, \
                        message, true);                                        \
    }

OPENCV_CORE_DEFINE_VEC4(uint8, uint8_t, uint8_t, CV_8U, "Mat depth must be UInt8")
OPENCV_CORE_DEFINE_VEC4(uint16, uint16_t, uint16_t, CV_16U, "Mat depth must be UInt16")
OPENCV_CORE_DEFINE_VEC4(int16, short, int16_t, CV_16S, "Mat depth must be Int16")
OPENCV_CORE_DEFINE_VEC4(int32, int, int32_t, CV_32S, "Mat depth must be Int32")
OPENCV_CORE_DEFINE_VEC4(float32, float, float, CV_32F, "Mat depth must be Float32")
OPENCV_CORE_DEFINE_VEC4(float64, double, double, CV_64F, "Mat depth must be Float64")
// Native schar storage, int8_t ABI rows: vec4_row<schar, int8_t>.
OPENCV_CORE_DEFINE_VEC4(int8, schar, int8_t, CV_8S, "Mat depth must be Int8")
#undef OPENCV_CORE_DEFINE_VEC4

opencv_core_status
opencv_core_mat_get_int8_vec3(const opencv_core_mat_handle *mat, int32_t row,
                              int32_t column, opencv_core_int8_vec3 *out_value) {
    clear_error();
    if (out_value == nullptr) return invalid_argument("out_value must not be null");
    *out_value = {0, 0, 0};
    if (mat == nullptr) return invalid_argument("Mat handle must not be null");
    try {
        // ABI safety: Mat::at forms a typed pointer without release-build bounds checks.
        const auto status = validate_typed_at(
            mat->value, row, column, CV_8S, 3, "Mat depth must be Int8",
            "Mat must have exactly three channels");
        if (status != OPENCV_CORE_OK) return status;
        // ABI safety: reading a full native vector requires matching element storage.
        if (mat->value.data == nullptr ||
            mat->value.elemSize() != sizeof(cv::Vec<schar, 3>))
            return invalid_argument("Mat has no matching Int8 Vec3 storage");
        *out_value = from_opencv_vec3(mat->value.at<cv::Vec<schar, 3>>(row, column));
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status
opencv_core_mat_set_int8_vec3(opencv_core_mat_handle *mat, int32_t row,
                              int32_t column, const opencv_core_int8_vec3 *value) {
    clear_error();
    if (value == nullptr) return invalid_argument("value must not be null");
    if (mat == nullptr) return invalid_argument("Mat handle must not be null");
    try {
        // ABI safety: Mat::at forms a typed pointer without release-build bounds checks.
        const auto status = validate_typed_at(
            mat->value, row, column, CV_8S, 3, "Mat depth must be Int8",
            "Mat must have exactly three channels");
        if (status != OPENCV_CORE_OK) return status;
        // ABI safety: writing a full native vector requires matching element storage.
        if (mat->value.data == nullptr ||
            mat->value.elemSize() != sizeof(cv::Vec<schar, 3>))
            return invalid_argument("Mat has no matching Int8 Vec3 storage");
        assign_vec(mat->value.at<cv::Vec<schar, 3>>(row, column), to_opencv_vec3(*value));
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status
opencv_core_mat_get_int8_vec3_nd(const opencv_core_mat_handle *mat,
                                 int32_t ndims, const int32_t *indices,
                                 opencv_core_int8_vec3 *out_value) {
    clear_error();
    if (out_value == nullptr) return invalid_argument("out_value must not be null");
    *out_value = {0, 0, 0};
    if (mat == nullptr) return invalid_argument("Mat handle must not be null");
    try {
        int converted[maximum_mat_dimensions];
        // ABI safety: check indices and exact storage before native typed access.
        const auto status = prepare_nd_vector_at(
            mat->value, ndims, indices, converted, CV_8S, 3,
            sizeof(cv::Vec<schar, 3>), "Mat depth must be Int8",
            "Mat must have exactly three channels");
        if (status != OPENCV_CORE_OK) return status;
        *out_value = from_opencv_vec3(mat->value.at<cv::Vec<schar, 3>>(converted));
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status
opencv_core_mat_set_int8_vec3_nd(opencv_core_mat_handle *mat, int32_t ndims,
                                 const int32_t *indices,
                                 const opencv_core_int8_vec3 *value) {
    clear_error();
    if (value == nullptr) return invalid_argument("value must not be null");
    if (mat == nullptr) return invalid_argument("Mat handle must not be null");
    try {
        int converted[maximum_mat_dimensions];
        // ABI safety: check indices and exact storage before native typed access.
        const auto status = prepare_nd_vector_at(
            mat->value, ndims, indices, converted, CV_8S, 3,
            sizeof(cv::Vec<schar, 3>), "Mat depth must be Int8",
            "Mat must have exactly three channels");
        if (status != OPENCV_CORE_OK) return status;
        assign_vec(mat->value.at<cv::Vec<schar, 3>>(converted), to_opencv_vec3(*value));
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status
opencv_core_mat_read_int8_vec3_row(const opencv_core_mat_handle *mat,
                                   int32_t row, int8_t *data,
                                   uint64_t element_count) {
    clear_error();
    if (data == nullptr && element_count != 0)
        return invalid_argument("data must not be null when element_count is nonzero");
    try {
        const cv::Vec<schar, 3> *row_data = nullptr;
        // ABI safety: the helper checks layout, row bounds and scalar-count arithmetic before indexing.
        const auto status = prepare_vector_row(
            mat, row, element_count, CV_8S, "Mat depth must be Int8",
            "Mat must have exactly three channels", row_data);
        if (status != OPENCV_CORE_OK) return status;
        // The int8_t buffer is never aliased as cv::Vec<schar, 3>; each
        // component is converted explicitly.
        for (std::size_t column = 0;
             column < static_cast<std::size_t>(element_count); ++column)
            for (std::size_t component = 0; component < 3; ++component)
                data[column * 3 + component] =
                    static_cast<int8_t>(row_data[column][component]);
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status
opencv_core_mat_write_int8_vec3_row(opencv_core_mat_handle *mat, int32_t row,
                                    const int8_t *data,
                                    uint64_t element_count) {
    clear_error();
    if (data == nullptr && element_count != 0)
        return invalid_argument("data must not be null when element_count is nonzero");
    try {
        const cv::Vec<schar, 3> *const_row_data = nullptr;
        // ABI safety: the helper checks layout, row bounds and scalar-count arithmetic before indexing.
        const auto status = prepare_vector_row(
            mat, row, element_count, CV_8S, "Mat depth must be Int8",
            "Mat must have exactly three channels", const_row_data);
        if (status != OPENCV_CORE_OK) return status;
        auto *row_data = const_cast<cv::Vec<schar, 3> *>(const_row_data);
        for (std::size_t column = 0;
             column < static_cast<std::size_t>(element_count); ++column)
            assign_vec(row_data[column],
                       cv::Vec<schar, 3>(static_cast<schar>(data[column * 3]),
                                         static_cast<schar>(data[column * 3 + 1]),
                                         static_cast<schar>(data[column * 3 + 2])));
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status
opencv_core_mat_get_int32_vec3(const opencv_core_mat_handle *mat, int32_t row,
                               int32_t column, opencv_core_int32_vec3 *out_value) {
    clear_error();
    if (out_value == nullptr) return invalid_argument("out_value must not be null");
    *out_value = {0, 0, 0};
    if (mat == nullptr) return invalid_argument("Mat handle must not be null");
    try {
        // ABI safety: Mat::at forms a typed pointer without release-build bounds checks.
        const auto status = validate_typed_at(
            mat->value, row, column, CV_32S, 3, "Mat depth must be Int32",
            "Mat must have exactly three channels");
        if (status != OPENCV_CORE_OK) return status;
        // ABI safety: reading a full native vector requires matching element storage.
        if (mat->value.data == nullptr ||
            mat->value.elemSize() != sizeof(cv::Vec<int, 3>))
            return invalid_argument("Mat has no matching Int32 Vec3 storage");
        *out_value = from_opencv_vec3(mat->value.at<cv::Vec<int, 3>>(row, column));
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status
opencv_core_mat_set_int32_vec3(opencv_core_mat_handle *mat, int32_t row,
                               int32_t column, const opencv_core_int32_vec3 *value) {
    clear_error();
    if (value == nullptr) return invalid_argument("value must not be null");
    if (mat == nullptr) return invalid_argument("Mat handle must not be null");
    try {
        // ABI safety: Mat::at forms a typed pointer without release-build bounds checks.
        const auto status = validate_typed_at(
            mat->value, row, column, CV_32S, 3, "Mat depth must be Int32",
            "Mat must have exactly three channels");
        if (status != OPENCV_CORE_OK) return status;
        // ABI safety: writing a full native vector requires matching element storage.
        if (mat->value.data == nullptr ||
            mat->value.elemSize() != sizeof(cv::Vec<int, 3>))
            return invalid_argument("Mat has no matching Int32 Vec3 storage");
        assign_vec(mat->value.at<cv::Vec<int, 3>>(row, column), to_opencv_vec3(*value));
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status
opencv_core_mat_get_uint16_vec3(const opencv_core_mat_handle *mat, int32_t row,
                                int32_t column,
                                opencv_core_uint16_vec3 *out_value) {
    clear_error();
    if (out_value == nullptr)
        return invalid_argument("out_value must not be null");
    *out_value = {0, 0, 0};
    if (mat == nullptr)
        return invalid_argument("Mat handle must not be null");
    try {
        const auto status = validate_typed_at(
            mat->value, row, column, CV_16U, 3, "Mat depth must be UInt16",
            "Mat must have exactly three channels");
        if (status != OPENCV_CORE_OK)
            return status;
        *out_value =
            from_opencv_vec3(mat->value.at<cv::Vec<uint16_t, 3>>(row, column));
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_get_int16_vec3(const opencv_core_mat_handle *mat, int32_t row,
                               int32_t column,
                               opencv_core_int16_vec3 *out_value) {
    clear_error();
    if (out_value == nullptr) return invalid_argument("out_value must not be null");
    *out_value = {0, 0, 0};
    if (mat == nullptr) return invalid_argument("Mat handle must not be null");
    try {
        // ABI safety: Mat::at dereferences a typed address without release-build bounds checks.
        const auto status = validate_typed_at(
            mat->value, row, column, CV_16S, 3, "Mat depth must be Int16",
            "Mat must have exactly three channels");
        if (status != OPENCV_CORE_OK) return status;
        // ABI safety: a full typed pixel must exist before dereferencing it.
        if (mat->value.data == nullptr || mat->value.elemSize() != sizeof(cv::Vec<short, 3>))
            return invalid_argument("Mat has no matching Int16 Vec3 storage");
        *out_value = from_opencv_vec3(mat->value.at<cv::Vec<short, 3>>(row, column));
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status
opencv_core_mat_set_int16_vec3(opencv_core_mat_handle *mat, int32_t row,
                               int32_t column,
                               const opencv_core_int16_vec3 *value) {
    clear_error();
    if (value == nullptr) return invalid_argument("value must not be null");
    if (mat == nullptr) return invalid_argument("Mat handle must not be null");
    try {
        // ABI safety: Mat::at forms an unchecked typed address in release builds.
        const auto status = validate_typed_at(
            mat->value, row, column, CV_16S, 3, "Mat depth must be Int16",
            "Mat must have exactly three channels");
        if (status != OPENCV_CORE_OK) return status;
        // ABI safety: the typed assignment writes a complete pixel.
        if (mat->value.data == nullptr || mat->value.elemSize() != sizeof(cv::Vec<short, 3>))
            return invalid_argument("Mat has no matching Int16 Vec3 storage");
        assign_vec(mat->value.at<cv::Vec<short, 3>>(row, column), to_opencv_vec3(*value));
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status
opencv_core_mat_set_uint16_vec3(opencv_core_mat_handle *mat, int32_t row,
                                int32_t column,
                                const opencv_core_uint16_vec3 *value) {
    clear_error();
    if (value == nullptr)
        return invalid_argument("value must not be null");
    if (mat == nullptr)
        return invalid_argument("Mat handle must not be null");
    try {
        const auto status = validate_typed_at(
            mat->value, row, column, CV_16U, 3, "Mat depth must be UInt16",
            "Mat must have exactly three channels");
        if (status != OPENCV_CORE_OK)
            return status;
        assign_vec(mat->value.at<cv::Vec<uint16_t, 3>>(row, column),
                   to_opencv_vec3(*value));
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_get_float32_vec3(const opencv_core_mat_handle *mat,
                                 int32_t row, int32_t column,
                                 opencv_core_float32_vec3 *out_value) {
    clear_error();

    if (out_value == nullptr) {
        return invalid_argument("out_value must not be null");
    }

    *out_value = {0.0F, 0.0F, 0.0F};

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        const opencv_core_status status =
            validate_typed_at(mat->value, row, column, CV_32F, 3,
                              "Mat depth must be Float32",
                              "Mat must have exactly three channels");
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        *out_value = from_opencv_vec3(
            mat->value.at<cv::Vec<float, 3>>(static_cast<int>(row),
                                              static_cast<int>(column)));
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_set_float32_vec3(opencv_core_mat_handle *mat, int32_t row,
                                 int32_t column,
                                 const opencv_core_float32_vec3 *value) {
    clear_error();

    if (value == nullptr) {
        return invalid_argument("value must not be null");
    }

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        const opencv_core_status status =
            validate_typed_at(mat->value, row, column, CV_32F, 3,
                              "Mat depth must be Float32",
                              "Mat must have exactly three channels");
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        assign_vec(mat->value.at<cv::Vec<float, 3>>(static_cast<int>(row),
                                                    static_cast<int>(column)),
                   to_opencv_vec3(*value));
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_get_float64_vec3(const opencv_core_mat_handle *mat,
                                 int32_t row, int32_t column,
                                 opencv_core_float64_vec3 *out_value) {
    clear_error();
    if (out_value == nullptr) {
        return invalid_argument("out_value must not be null");
    }
    *out_value = {0.0, 0.0, 0.0};
    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }
    try {
        const opencv_core_status status = validate_typed_at(
            mat->value, row, column, CV_64F, 3, "Mat depth must be Float64",
            "Mat must have exactly three channels");
        if (status != OPENCV_CORE_OK) {
            return status;
        }
        // ABI safety: at<T> dereferences native storage without validating
        // the element size or checking that its base pointer exists.
        if (mat->value.elemSize() != sizeof(cv::Vec<double, 3>) ||
            mat->value.data == nullptr) {
            return invalid_argument("Mat has no matching Float64 Vec3 storage");
        }
        *out_value = from_opencv_vec3(
            mat->value.at<cv::Vec<double, 3>>(row, column));
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_set_float64_vec3(opencv_core_mat_handle *mat,
                                 int32_t row, int32_t column,
                                 const opencv_core_float64_vec3 *value) {
    clear_error();
    if (value == nullptr) {
        return invalid_argument("value must not be null");
    }
    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }
    try {
        const opencv_core_status status = validate_typed_at(
            mat->value, row, column, CV_64F, 3, "Mat depth must be Float64",
            "Mat must have exactly three channels");
        if (status != OPENCV_CORE_OK) {
            return status;
        }
        // ABI safety: at<T> forms an unchecked typed reference into storage.
        if (mat->value.elemSize() != sizeof(cv::Vec<double, 3>) ||
            mat->value.data == nullptr) {
            return invalid_argument("Mat has no matching Float64 Vec3 storage");
        }
        assign_vec(mat->value.at<cv::Vec<double, 3>>(row, column),
                   to_opencv_vec3(*value));
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

static_assert(sizeof(opencv_core_float16_vec3) == 6,
              "opencv_core_float16_vec3 must be packed 6-byte ABI storage");
static_assert(offsetof(opencv_core_float16_vec3, component_0) == 0,
              "opencv_core_float16_vec3 component_0 must start at offset 0");
static_assert(offsetof(opencv_core_float16_vec3, component_1) == 2,
              "opencv_core_float16_vec3 component_1 must start at offset 2");
static_assert(offsetof(opencv_core_float16_vec3, component_2) == 4,
              "opencv_core_float16_vec3 component_2 must start at offset 4");

opencv_core_status
opencv_core_mat_get_float16_vec3(const opencv_core_mat_handle *mat,
                                 int32_t row, int32_t column,
                                 opencv_core_float16_vec3 *out_value) {
    clear_error();

    if (out_value == nullptr) {
        return invalid_argument("out_value must not be null");
    }

    *out_value = {0, 0, 0};

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        const opencv_core_status status =
            validate_typed_at(mat->value, row, column, CV_16F, 3,
                              "Mat depth must be Float16",
                              "Mat must have exactly three channels");
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        // ABI safety: Mat::ptr(row) plus column * elemSize() addresses
        // six bytes of native CV_16FC3 storage. OpenCV's public half
        // C++ type name is not used; memcpy copies exact binary16 bits.
        if (mat->value.elemSize1() != 2 || mat->value.elemSize() != 6) {
            return invalid_argument(
                "Mat element size does not match a Float16 Vec3 pixel");
        }

        const unsigned char *const pixel =
            mat->value.ptr(static_cast<int>(row)) +
            static_cast<std::size_t>(column) * mat->value.elemSize();
        std::memcpy(&out_value->component_0, pixel + 0, 2);
        std::memcpy(&out_value->component_1, pixel + 2, 2);
        std::memcpy(&out_value->component_2, pixel + 4, 2);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_set_float16_vec3(opencv_core_mat_handle *mat, int32_t row,
                                 int32_t column,
                                 const opencv_core_float16_vec3 *value) {
    clear_error();

    if (value == nullptr) {
        return invalid_argument("value must not be null");
    }

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        const opencv_core_status status =
            validate_typed_at(mat->value, row, column, CV_16F, 3,
                              "Mat depth must be Float16",
                              "Mat must have exactly three channels");
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        // ABI safety: the shim writes six bytes at ptr(row) +
        // column * elemSize(). An 8-byte store would overwrite the next
        // pixel or padding; OpenCV half C++ types are not used.
        if (mat->value.elemSize1() != 2 || mat->value.elemSize() != 6) {
            return invalid_argument(
                "Mat element size does not match a Float16 Vec3 pixel");
        }

        unsigned char *const pixel =
            mat->value.ptr(static_cast<int>(row)) +
            static_cast<std::size_t>(column) * mat->value.elemSize();
        std::memcpy(pixel + 0, &value->component_0, 2);
        std::memcpy(pixel + 2, &value->component_1, 2);
        std::memcpy(pixel + 4, &value->component_2, 2);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_get_uint8_vec3_nd(const opencv_core_mat_handle *mat,
                                  int32_t ndims, const int32_t *indices,
                                  opencv_core_uint8_vec3 *out_value) {
    clear_error();

    if (out_value == nullptr) {
        return invalid_argument("out_value must not be null");
    }

    *out_value = {0, 0, 0};

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        int opencv_indices[maximum_mat_dimensions];
        const opencv_core_status status = prepare_nd_vector_at(
            mat->value, ndims, indices, opencv_indices, CV_8U, 3,
            sizeof(cv::Vec<uint8_t, 3>), "Mat depth must be UInt8",
            "Mat must have exactly three channels");
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        *out_value = from_opencv_vec3(
            mat->value.at<cv::Vec<uint8_t, 3>>(opencv_indices));
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_set_uint8_vec3_nd(opencv_core_mat_handle *mat, int32_t ndims,
                                  const int32_t *indices,
                                  const opencv_core_uint8_vec3 *value) {
    clear_error();

    if (value == nullptr) {
        return invalid_argument("value must not be null");
    }

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        int opencv_indices[maximum_mat_dimensions];
        const opencv_core_status status = prepare_nd_vector_at(
            mat->value, ndims, indices, opencv_indices, CV_8U, 3,
            sizeof(cv::Vec<uint8_t, 3>), "Mat depth must be UInt8",
            "Mat must have exactly three channels");
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        assign_vec(mat->value.at<cv::Vec<uint8_t, 3>>(opencv_indices),
                   to_opencv_vec3(*value));
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_get_uint16_vec3_nd(const opencv_core_mat_handle *mat,
                                   int32_t ndims, const int32_t *indices,
                                   opencv_core_uint16_vec3 *out_value) {
    clear_error();
    if (out_value == nullptr)
        return invalid_argument("out_value must not be null");
    *out_value = {0, 0, 0};
    if (mat == nullptr)
        return invalid_argument("Mat handle must not be null");
    try {
        int converted[maximum_mat_dimensions];
        const auto status = prepare_nd_vector_at(
            mat->value, ndims, indices, converted, CV_16U, 3,
            sizeof(cv::Vec<uint16_t, 3>), "Mat depth must be UInt16",
            "Mat must have exactly three channels");
        if (status != OPENCV_CORE_OK)
            return status;
        *out_value =
            from_opencv_vec3(mat->value.at<cv::Vec<uint16_t, 3>>(converted));
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_get_int32_vec3_nd(const opencv_core_mat_handle *mat,
                                  int32_t ndims, const int32_t *indices,
                                  opencv_core_int32_vec3 *out_value) {
    clear_error();
    if (out_value == nullptr) return invalid_argument("out_value must not be null");
    *out_value = {0, 0, 0};
    if (mat == nullptr) return invalid_argument("Mat handle must not be null");
    try {
        int converted[maximum_mat_dimensions];
        // ABI safety: check indices and exact storage before native typed access.
        const auto status = prepare_nd_vector_at(
            mat->value, ndims, indices, converted, CV_32S, 3,
            sizeof(cv::Vec<int, 3>), "Mat depth must be Int32",
            "Mat must have exactly three channels");
        if (status != OPENCV_CORE_OK) return status;
        *out_value = from_opencv_vec3(mat->value.at<cv::Vec<int, 3>>(converted));
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status
opencv_core_mat_set_int32_vec3_nd(opencv_core_mat_handle *mat,
                                  int32_t ndims, const int32_t *indices,
                                  const opencv_core_int32_vec3 *value) {
    clear_error();
    if (value == nullptr) return invalid_argument("value must not be null");
    if (mat == nullptr) return invalid_argument("Mat handle must not be null");
    try {
        int converted[maximum_mat_dimensions];
        // ABI safety: check indices and exact storage before native typed access.
        const auto status = prepare_nd_vector_at(
            mat->value, ndims, indices, converted, CV_32S, 3,
            sizeof(cv::Vec<int, 3>), "Mat depth must be Int32",
            "Mat must have exactly three channels");
        if (status != OPENCV_CORE_OK) return status;
        assign_vec(mat->value.at<cv::Vec<int, 3>>(converted), to_opencv_vec3(*value));
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status
opencv_core_mat_get_int16_vec3_nd(const opencv_core_mat_handle *mat,
                                  int32_t ndims, const int32_t *indices,
                                  opencv_core_int16_vec3 *out_value) {
    clear_error();
    if (out_value == nullptr) return invalid_argument("out_value must not be null");
    *out_value = {0, 0, 0};
    if (mat == nullptr) return invalid_argument("Mat handle must not be null");
    try {
        int converted[maximum_mat_dimensions];
        // ABI safety: validate index count, coordinates and exact typed storage before ptr formation.
        const auto status = prepare_nd_vector_at(
            mat->value, ndims, indices, converted, CV_16S, 3,
            sizeof(cv::Vec<short, 3>), "Mat depth must be Int16",
            "Mat must have exactly three channels");
        if (status != OPENCV_CORE_OK) return status;
        *out_value = from_opencv_vec3(mat->value.at<cv::Vec<short, 3>>(converted));
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status
opencv_core_mat_set_int16_vec3_nd(opencv_core_mat_handle *mat, int32_t ndims,
                                  const int32_t *indices,
                                  const opencv_core_int16_vec3 *value) {
    clear_error();
    if (value == nullptr) return invalid_argument("value must not be null");
    if (mat == nullptr) return invalid_argument("Mat handle must not be null");
    try {
        int converted[maximum_mat_dimensions];
        // ABI safety: validate index count, coordinates and exact typed storage before ptr formation.
        const auto status = prepare_nd_vector_at(
            mat->value, ndims, indices, converted, CV_16S, 3,
            sizeof(cv::Vec<short, 3>), "Mat depth must be Int16",
            "Mat must have exactly three channels");
        if (status != OPENCV_CORE_OK) return status;
        assign_vec(mat->value.at<cv::Vec<short, 3>>(converted), to_opencv_vec3(*value));
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status
opencv_core_mat_set_uint16_vec3_nd(opencv_core_mat_handle *mat, int32_t ndims,
                                   const int32_t *indices,
                                   const opencv_core_uint16_vec3 *value) {
    clear_error();
    if (value == nullptr)
        return invalid_argument("value must not be null");
    if (mat == nullptr)
        return invalid_argument("Mat handle must not be null");
    try {
        int converted[maximum_mat_dimensions];
        const auto status = prepare_nd_vector_at(
            mat->value, ndims, indices, converted, CV_16U, 3,
            sizeof(cv::Vec<uint16_t, 3>), "Mat depth must be UInt16",
            "Mat must have exactly three channels");
        if (status != OPENCV_CORE_OK)
            return status;
        assign_vec(mat->value.at<cv::Vec<uint16_t, 3>>(converted),
                   to_opencv_vec3(*value));
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_get_float32_vec3_nd(const opencv_core_mat_handle *mat,
                                    int32_t ndims, const int32_t *indices,
                                    opencv_core_float32_vec3 *out_value) {
    clear_error();

    if (out_value == nullptr) {
        return invalid_argument("out_value must not be null");
    }

    *out_value = {0.0F, 0.0F, 0.0F};

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        int opencv_indices[maximum_mat_dimensions];
        const opencv_core_status status = prepare_nd_vector_at(
            mat->value, ndims, indices, opencv_indices, CV_32F, 3,
            sizeof(cv::Vec<float, 3>), "Mat depth must be Float32",
            "Mat must have exactly three channels");
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        *out_value = from_opencv_vec3(
            mat->value.at<cv::Vec<float, 3>>(opencv_indices));
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_set_float32_vec3_nd(opencv_core_mat_handle *mat,
                                    int32_t ndims, const int32_t *indices,
                                    const opencv_core_float32_vec3 *value) {
    clear_error();

    if (value == nullptr) {
        return invalid_argument("value must not be null");
    }

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        int opencv_indices[maximum_mat_dimensions];
        const opencv_core_status status = prepare_nd_vector_at(
            mat->value, ndims, indices, opencv_indices, CV_32F, 3,
            sizeof(cv::Vec<float, 3>), "Mat depth must be Float32",
            "Mat must have exactly three channels");
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        assign_vec(mat->value.at<cv::Vec<float, 3>>(opencv_indices),
                   to_opencv_vec3(*value));
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_get_float64_vec3_nd(const opencv_core_mat_handle *mat,
                                    int32_t ndims, const int32_t *indices,
                                    opencv_core_float64_vec3 *out_value) {
    clear_error();
    if (out_value == nullptr) {
        return invalid_argument("out_value must not be null");
    }
    *out_value = {0.0, 0.0, 0.0};
    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }
    try {
        int opencv_indices[maximum_mat_dimensions];
        const opencv_core_status status = prepare_nd_vector_at(
            mat->value, ndims, indices, opencv_indices, CV_64F, 3,
            sizeof(cv::Vec<double, 3>), "Mat depth must be Float64",
            "Mat must have exactly three channels");
        if (status != OPENCV_CORE_OK) {
            return status;
        }
        *out_value = from_opencv_vec3(
            mat->value.at<cv::Vec<double, 3>>(opencv_indices));
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_set_float64_vec3_nd(opencv_core_mat_handle *mat,
                                    int32_t ndims, const int32_t *indices,
                                    const opencv_core_float64_vec3 *value) {
    clear_error();
    if (value == nullptr) {
        return invalid_argument("value must not be null");
    }
    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }
    try {
        int opencv_indices[maximum_mat_dimensions];
        const opencv_core_status status = prepare_nd_vector_at(
            mat->value, ndims, indices, opencv_indices, CV_64F, 3,
            sizeof(cv::Vec<double, 3>), "Mat depth must be Float64",
            "Mat must have exactly three channels");
        if (status != OPENCV_CORE_OK) {
            return status;
        }
        assign_vec(mat->value.at<cv::Vec<double, 3>>(opencv_indices),
                   to_opencv_vec3(*value));
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_get_float16_vec3_nd(const opencv_core_mat_handle *mat,
                                    int32_t ndims, const int32_t *indices,
                                    opencv_core_float16_vec3 *out_value) {
    clear_error();

    if (out_value == nullptr) {
        return invalid_argument("out_value must not be null");
    }

    *out_value = {0, 0, 0};

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        int opencv_indices[maximum_mat_dimensions];
        const opencv_core_status status = prepare_nd_vector_at(
            mat->value, ndims, indices, opencv_indices, CV_16F, 3,
            6, "Mat depth must be Float16",
            "Mat must have exactly three channels");
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        // ABI safety: Mat::ptr(const int*) addresses one native CV_16FC3
        // pixel. Exactly six bytes are copied so a padded half C++ object
        // cannot widen the store or canonicalise binary16 bits.
        if (mat->value.elemSize1() != 2 || mat->value.elemSize() != 6) {
            return invalid_argument(
                "Mat element size does not match a Float16 Vec3 pixel");
        }

        const unsigned char *const pixel = mat->value.ptr(opencv_indices);
        std::memcpy(&out_value->component_0, pixel + 0, 2);
        std::memcpy(&out_value->component_1, pixel + 2, 2);
        std::memcpy(&out_value->component_2, pixel + 4, 2);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_set_float16_vec3_nd(opencv_core_mat_handle *mat,
                                    int32_t ndims, const int32_t *indices,
                                    const opencv_core_float16_vec3 *value) {
    clear_error();

    if (value == nullptr) {
        return invalid_argument("value must not be null");
    }

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        int opencv_indices[maximum_mat_dimensions];
        const opencv_core_status status = prepare_nd_vector_at(
            mat->value, ndims, indices, opencv_indices, CV_16F, 3,
            6, "Mat depth must be Float16",
            "Mat must have exactly three channels");
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        // ABI safety: the shim writes exactly six bytes at the N-D pixel.
        // An 8-byte store would overwrite the next element or padding.
        if (mat->value.elemSize1() != 2 || mat->value.elemSize() != 6) {
            return invalid_argument(
                "Mat element size does not match a Float16 Vec3 pixel");
        }

        unsigned char *const pixel = mat->value.ptr(opencv_indices);
        std::memcpy(pixel + 0, &value->component_0, 2);
        std::memcpy(pixel + 2, &value->component_1, 2);
        std::memcpy(pixel + 4, &value->component_2, 2);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_set_to(opencv_core_mat_handle *mat,
                       const opencv_core_scalar *value) {
    clear_error();

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    if (value == nullptr) {
        return invalid_argument("Scalar value must not be null");
    }

    try {
        mat->value.setTo(to_opencv_scalar(*value));
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

namespace {

opencv_core_status fill_uniform_impl(opencv_core_mat_handle *destination,
                                     const opencv_core_scalar *lower_bound,
                                     const opencv_core_scalar *upper_bound,
                                     cv::RNG &rng) {
    // ABI safety: RNG::fill asserts before writing an empty Mat.
    if (destination->value.empty()) {
        return invalid_argument("destination Mat must not be empty");
    }
    // ABI safety review: OpenCV 4.10 NAryMatIterator only folds dimensions
    // while the resulting plane size remains representable as int.
    // RNG::fill later narrows it.size to int, but the iterator already
    // bounds that value. No total-element limit is required here.
    rng.fill(destination->value, cv::RNG::UNIFORM,
             to_opencv_scalar(*lower_bound), to_opencv_scalar(*upper_bound));
    return OPENCV_CORE_OK;
}

opencv_core_status fill_normal_impl(
    opencv_core_mat_handle *destination, const opencv_core_scalar *mean,
    const opencv_core_scalar *standard_deviation, cv::RNG &rng) {
    // TODO: Audit OpenCV 4.10 randn_0_1_32f's INT_MIN/std::abs path before
    // expanding normal-generation API surface.
    // ABI safety: RNG::fill asserts before writing an empty Mat.
    if (destination->value.empty()) {
        return invalid_argument("destination Mat must not be empty");
    }
    // ABI safety review: OpenCV 4.10 NAryMatIterator only folds dimensions
    // while the resulting plane size remains representable as int.
    // RNG::fill later narrows it.size to int, but the iterator already
    // bounds that value. No total-element limit is required here.
    rng.fill(destination->value, cv::RNG::NORMAL, to_opencv_scalar(*mean),
             to_opencv_scalar(*standard_deviation));
    return OPENCV_CORE_OK;
}

opencv_core_status shuffle_impl(opencv_core_mat_handle *destination,
                                cv::RNG &rng) {
    const cv::Mat &mat = destination->value;
    // ABI safety: OpenCV randShuffle_ evaluates rng % total(), so an empty
    // Mat would perform a modulo by zero.
    if (mat.empty()) {
        return invalid_argument("destination Mat must not be empty");
    }
    // ABI safety: randShuffle_'s non-continuous path asserts dims <= 2
    // before using rows and cols for its address calculations.
    if (mat.dims != 2) {
        return invalid_argument("destination Mat must be two-dimensional");
    }
    // ABI safety: restricting to a row or column vector ensures total() is
    // nonzero and no greater than INT_MAX before randShuffle_ narrows it to
    // unsigned and uses it as a modulo divisor.
    if (mat.rows != 1 && mat.cols != 1) {
        return invalid_argument("destination Mat must be a row or column vector");
    }

    const size_t element_size = mat.elemSize();
    // ABI safety: OpenCV indexes a fixed 32-entry dispatch table by
    // elemSize() and asserts that the selected function is non-null.
    switch (element_size) {
    case 1:
    case 2:
    case 3:
    case 4:
    case 6:
    case 8:
    case 12:
    case 16:
    case 24:
    case 32:
        break;
    default:
        return invalid_argument(
            "destination Mat element size is not supported by randShuffle");
    }

    cv::randShuffle(destination->value, 1.0, &rng);
    return OPENCV_CORE_OK;
}

} // namespace

opencv_core_status opencv_core_set_rng_seed(int32_t seed) {
    clear_error();

    try {
        cv::setRNGSeed(seed);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status opencv_core_rng_next(uint64_t *rng_state,
                                        uint32_t *out_value) {
    clear_error();

    if (out_value == nullptr) {
        return invalid_argument("out_value must not be null");
    }
    *out_value = 0;

    if (rng_state == nullptr) {
        return invalid_argument("RNG state must not be null");
    }

    try {
        cv::RNG rng(*rng_state);
        const uint32_t result = static_cast<uint32_t>(rng.next());
        const uint64_t final_state = rng.state;
        *out_value = result;
        *rng_state = final_state;
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status opencv_core_rng_uniform_double(uint64_t *rng_state,
                                                  double lower_bound,
                                                  double upper_bound,
                                                  double *out_value) {
    clear_error();

    if (out_value == nullptr) {
        return invalid_argument("out_value must not be null");
    }
    *out_value = 0.0;

    if (rng_state == nullptr) {
        return invalid_argument("RNG state must not be null");
    }

    if (!std::isfinite(lower_bound) || !std::isfinite(upper_bound)) {
        return invalid_argument("uniform bounds must be finite");
    }
    if (lower_bound > upper_bound) {
        return invalid_argument("uniform lower bound must not exceed upper bound");
    }
    // ABI safety: RNG::uniform evaluates upper_bound - lower_bound; reject
    // the overflow case before OpenCV performs that floating-point operation.
    if (lower_bound < 0.0 && upper_bound > 0.0 &&
        upper_bound > DBL_MAX + lower_bound) {
        return invalid_argument("uniform bound width must be finite");
    }

    try {
        cv::RNG rng(*rng_state);
        const double result = rng.uniform(lower_bound, upper_bound);
        const uint64_t final_state = rng.state;
        *out_value = result;
        *rng_state = final_state;
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_fill_uniform(opencv_core_mat_handle *destination,
                             const opencv_core_scalar *lower_bound,
                             const opencv_core_scalar *upper_bound) {
    clear_error();

    if (destination == nullptr || lower_bound == nullptr || upper_bound == nullptr) {
        return invalid_argument(
            "destination Mat and scalar bounds must not be null");
    }

    try {
        return fill_uniform_impl(destination, lower_bound, upper_bound, cv::theRNG());
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_fill_uniform_rng(opencv_core_mat_handle *destination,
                                 const opencv_core_scalar *lower_bound,
                                 const opencv_core_scalar *upper_bound,
                                 uint64_t *rng_state) {
    clear_error();

    if (destination == nullptr || lower_bound == nullptr || upper_bound == nullptr ||
        rng_state == nullptr) {
        return invalid_argument("destination Mat, scalar bounds, and RNG state must not be null");
    }

    try {
        cv::RNG rng(*rng_state);
        const opencv_core_status status =
            fill_uniform_impl(destination, lower_bound, upper_bound, rng);
        if (status != OPENCV_CORE_OK) {
            return status;
        }
        *rng_state = rng.state;
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_fill_normal(opencv_core_mat_handle *destination,
                            const opencv_core_scalar *mean,
                            const opencv_core_scalar *standard_deviation) {
    clear_error();

    if (destination == nullptr || mean == nullptr || standard_deviation == nullptr) {
        return invalid_argument(
            "destination Mat and normal-distribution scalars must not be null");
    }

    try {
        return fill_normal_impl(destination, mean, standard_deviation, cv::theRNG());
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_fill_normal_rng(opencv_core_mat_handle *destination,
                                const opencv_core_scalar *mean,
                                const opencv_core_scalar *standard_deviation,
                                uint64_t *rng_state) {
    clear_error();

    if (destination == nullptr || mean == nullptr || standard_deviation == nullptr ||
        rng_state == nullptr) {
        return invalid_argument(
            "destination Mat, normal-distribution scalars, and RNG state must not be null");
    }

    try {
        cv::RNG rng(*rng_state);
        const opencv_core_status status =
            fill_normal_impl(destination, mean, standard_deviation, rng);
        if (status != OPENCV_CORE_OK) {
            return status;
        }
        *rng_state = rng.state;
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_shuffle(opencv_core_mat_handle *destination) {
    clear_error();

    if (destination == nullptr) {
        return invalid_argument("destination Mat handle must not be null");
    }

    try {
        return shuffle_impl(destination, cv::theRNG());
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_shuffle_rng(opencv_core_mat_handle *destination,
                            uint64_t *rng_state) {
    clear_error();

    if (destination == nullptr || rng_state == nullptr) {
        return invalid_argument("destination Mat and RNG state must not be null");
    }

    try {
        cv::RNG rng(*rng_state);
        const opencv_core_status status = shuffle_impl(destination, rng);
        if (status != OPENCV_CORE_OK) {
            return status;
        }
        *rng_state = rng.state;
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_set_to_masked(opencv_core_mat_handle *mat,
                              const opencv_core_scalar *value,
                              const opencv_core_mat_handle *mask) {
    clear_error();

    if (mat == nullptr || mask == nullptr) {
        return invalid_argument("Mat and mask handles must not be null");
    }

    if (value == nullptr) {
        return invalid_argument("Scalar value must not be null");
    }

    try {
        mat->value.setTo(to_opencv_scalar(*value), mask->value);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_sum(const opencv_core_mat_handle *mat,
                    opencv_core_scalar *out_sum) {
    clear_error();

    if (out_sum == nullptr) {
        return invalid_argument("out_sum must not be null");
    }

    *out_sum = {0.0, 0.0, 0.0, 0.0};

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        *out_sum = from_opencv_scalar(cv::sum(mat->value));
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_trace(const opencv_core_mat_handle *mat,
                      opencv_core_scalar *out_trace) {
    clear_error();

    if (out_trace == nullptr) {
        return invalid_argument("out_trace must not be null");
    }

    *out_trace = {0.0, 0.0, 0.0, 0.0};

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        // ABI safety: OpenCV 5 cv::trace extracts the main diagonal through
        // Mat::diag(), which asserts dims == 2. A default-constructed
        // cv::Mat() has dims == 0, so that path aborts instead of returning
        // an exception. The Ada contract accepts this empty case as a zero
        // Scalar. Returning here keeps the abort off the ABI path without
        // changing default Mat construction.
        if (mat->value.empty()) {
            return OPENCV_CORE_OK;
        }

        *out_trace = from_opencv_scalar(cv::trace(mat->value));
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_determinant(const opencv_core_mat_handle *source,
                            double *out_determinant) {
    clear_error();

    if (out_determinant == nullptr) {
        return invalid_argument("out_determinant must not be null");
    }

    *out_determinant = 0.0;

    if (source == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        *out_determinant = cv::determinant(source->value);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_dot_product(const opencv_core_mat_handle *left,
                            const opencv_core_mat_handle *right,
                            double *out_value) {
    clear_error();

    if (out_value != nullptr) {
        *out_value = 0.0;
    }

    if (left == nullptr || right == nullptr || out_value == nullptr) {
        return invalid_argument("dot product requires non-null handles and output");
    }

    try {
        *out_value = left->value.dot(right->value);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_read_float64_row(const opencv_core_mat_handle *mat,
                                 int32_t row, double *data,
                                 uint64_t element_count) {
    clear_error();

    if (data == nullptr && element_count != 0) {
        return invalid_argument(
            "data must not be null when element_count is nonzero");
    }

    try {
        const double *row_data = nullptr;
        std::size_t byte_count = 0;
        const opencv_core_status status =
            prepare_row(mat, row, element_count, CV_64F,
                        "Mat depth must be Float64", row_data, byte_count);
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        if (byte_count != 0) {
            std::memcpy(data, row_data, byte_count);
        }
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_write_float64_row(opencv_core_mat_handle *mat, int32_t row,
                                  const double *data,
                                  uint64_t element_count) {
    clear_error();

    if (data == nullptr && element_count != 0) {
        return invalid_argument(
            "data must not be null when element_count is nonzero");
    }

    try {
        const double *row_data = nullptr;
        std::size_t byte_count = 0;
        const opencv_core_status status =
            prepare_row(mat, row, element_count, CV_64F,
                        "Mat depth must be Float64", row_data, byte_count);
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        if (byte_count != 0) {
            std::memcpy(const_cast<double *>(row_data), data, byte_count);
        }
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_read_float16_row(const opencv_core_mat_handle *mat,
                                 int32_t row, uint16_t *data,
                                 uint64_t element_count) {
    clear_error();

    if (data == nullptr && element_count != 0) {
        return invalid_argument(
            "data must not be null when element_count is nonzero");
    }

    try {
        const uint8_t *row_data = nullptr;
        std::size_t byte_count = 0;
        const opencv_core_status status =
            prepare_float16_row(mat, row, element_count, row_data, byte_count);
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        if (byte_count != 0) {
            std::memcpy(data, row_data, byte_count);
        }
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_write_float16_row(opencv_core_mat_handle *mat, int32_t row,
                                  const uint16_t *data,
                                  uint64_t element_count) {
    clear_error();

    if (data == nullptr && element_count != 0) {
        return invalid_argument(
            "data must not be null when element_count is nonzero");
    }

    try {
        const uint8_t *row_data = nullptr;
        std::size_t byte_count = 0;
        const opencv_core_status status =
            prepare_float16_row(mat, row, element_count, row_data, byte_count);
        if (status != OPENCV_CORE_OK) {
            return status;
        }

        if (byte_count != 0) {
            std::memcpy(const_cast<uint8_t *>(row_data), data, byte_count);
        }
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_mahalanobis_distance(
    const opencv_core_mat_handle *left,
    const opencv_core_mat_handle *right,
    const opencv_core_mat_handle *inverse_covariance,
    double *out_value) {
    clear_error();

    if (out_value != nullptr) {
        *out_value = 0.0;
    }

    if (left == nullptr || right == nullptr ||
        inverse_covariance == nullptr || out_value == nullptr) {
        return invalid_argument(
            "Mahalanobis distance requires non-null handles and output");
    }

    try {
        *out_value = cv::Mahalanobis(left->value, right->value,
                                     inverse_covariance->value);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_cross_product(const opencv_core_mat_handle *left,
                              const opencv_core_mat_handle *right,
                              opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat != nullptr) {
        *out_mat = nullptr;
    }

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    if (left == nullptr || right == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        const cv::Mat &A = left->value;
        const cv::Mat &B = right->value;

        // ABI safety: OpenCV 4.10 Mat::cross writes only three CV_32F or
        // CV_64F scalars. Other depths that pass its shape assertion leave
        // the allocated result uninitialized.
        if (A.depth() != CV_32F && A.depth() != CV_64F) {
            return invalid_argument(
                "cross product requires Float32 or Float64 vectors");
        }

        // ABI safety: OpenCV 4.10 Mat::cross accepts rows == 3 && cols == 1
        // without constraining channels, then writes only three scalars into
        // a same-type result. Extra channels in a 3x1 multi-channel Mat
        // would remain uninitialized.
        if (A.rows == 3 && A.cols == 1 && A.channels() != 1) {
            return invalid_argument(
                "cross product of a 3x1 Mat requires a single channel");
        }

        cv::Mat product = A.cross(B);

        std::unique_ptr<opencv_core_mat_handle> result_handle(
            new opencv_core_mat_handle(product));
        *out_mat = result_handle.release();
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_invert(const opencv_core_mat_handle *source,
                       uint8_t *out_invertible,
                       opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_invertible != nullptr) {
        *out_invertible = UINT8_C(0);
    }

    if (out_mat != nullptr) {
        *out_mat = nullptr;
    }

    if (out_invertible == nullptr || out_mat == nullptr) {
        return invalid_argument("invert output pointers must not be null");
    }

    if (source == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        cv::Mat inverse;
        const double result =
            cv::invert(source->value, inverse, cv::DECOMP_LU);

        if (result == 0.0) {
            return OPENCV_CORE_OK;
        }

        std::unique_ptr<opencv_core_mat_handle> inverse_handle(
            new opencv_core_mat_handle(inverse));
        *out_mat = inverse_handle.release();
        *out_invertible = UINT8_C(1);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_solve(const opencv_core_mat_handle *coefficients,
                      const opencv_core_mat_handle *right_hand_side,
                      uint8_t *out_solved,
                      opencv_core_mat_handle **out_solution) {
    clear_error();

    if (out_solved != nullptr) {
        *out_solved = UINT8_C(0);
    }

    if (out_solution != nullptr) {
        *out_solution = nullptr;
    }

    if (out_solved == nullptr || out_solution == nullptr) {
        return invalid_argument("solve output pointers must not be null");
    }

    if (coefficients == nullptr || right_hand_side == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        cv::Mat solution;
        const bool solved = cv::solve(coefficients->value,
                                      right_hand_side->value, solution,
                                      cv::DECOMP_LU);

        if (!solved) {
            return OPENCV_CORE_OK;
        }

        std::unique_ptr<opencv_core_mat_handle> solution_handle(
            new opencv_core_mat_handle(solution));
        *out_solution = solution_handle.release();
        *out_solved = UINT8_C(1);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_solve_least_squares(
    const opencv_core_mat_handle *coefficients,
    const opencv_core_mat_handle *right_hand_side,
    opencv_core_mat_handle **out_solution) {
    clear_error();

    if (out_solution != nullptr) {
        *out_solution = nullptr;
    }
    if (out_solution == nullptr) {
        return invalid_argument("solve least-squares output pointer must not be null");
    }
    if (coefficients == nullptr || right_hand_side == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        const cv::Mat &a = coefficients->value;
        const cv::Mat &b = right_hand_side->value;

        // ABI safety: OpenCV 4.10 cv::solve DECOMP_SVD passes B to
        // SVBkSb with m = A.rows. SVBkSbImpl_ then reads m RHS rows;
        // a shorter B would cause reads beyond its row range.
        if (b.rows != a.rows) {
            return invalid_argument(
                "right-hand side must have the same number of rows as coefficients");
        }

        // ABI safety: OpenCV 4.10 SVBkSbImpl_ clears the packed solution with
        // x[i * ldx + j], where ldx is B.cols. N * K must fit signed int
        // before that index expression is evaluated.
        if (a.cols > 0 && b.cols > 0 &&
            int32_product_exceeds_max(a.cols, b.cols)) {
            return invalid_argument(
                "SVD least-squares solution index N * K exceeds INT_MAX");
        }

        // ABI safety: OpenCV 4.10 cv::solve DECOMP_SVD constructs its
        // AutoBuffer with unchecked size_t products and sums, including the
        // signed-int expression n * 5. A wrapped allocation can leave its
        // internal Mat headers backed by undersized storage.
        if (!solve_svd_workspace_fits_size_t(a.rows, a.cols, b.cols,
                                             a.elemSize())) {
            return invalid_argument(
                "SVD least-squares workspace exceeds safe arithmetic limits");
        }

        // ABI safety: OpenCV 4.10 converts its aligned internal SVD strides
        // and the external RHS step from size_t to int in SVBkSb. A narrowed
        // stride, or b[j * ldb] overflowing for a one-column RHS, can make
        // back substitution address unrelated or out-of-bounds storage.
        if (!solve_svd_strides_fit_int(a.rows, a.cols, b.cols, a.elemSize(),
                                       b.step)) {
            return invalid_argument(
                "SVD least-squares stride exceeds signed-index limits");
        }

        cv::Mat solution;
        if (!cv::solve(a, b, solution, cv::DECOMP_SVD)) {
            return invalid_argument(
                "OpenCV SVD least-squares solve returned false");
        }

        std::unique_ptr<opencv_core_mat_handle> solution_handle(
            new opencv_core_mat_handle(solution));
        *out_solution = solution_handle.release();
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_solve_linear_program(
    const opencv_core_mat_handle *objective,
    const opencv_core_mat_handle *constraints,
    double constraint_tolerance,
    int32_t *out_lp_status,
    opencv_core_mat_handle **out_solution) {
    clear_error();

    if (out_lp_status != nullptr) {
        *out_lp_status = OPENCV_CORE_LP_INFEASIBLE;
    }
    if (out_solution != nullptr) {
        *out_solution = nullptr;
    }
    if (objective == nullptr || constraints == nullptr ||
        out_lp_status == nullptr || out_solution == nullptr) {
        return invalid_argument(
            "linear program requires Mat handles and non-null output pointers");
    }

    try {
        const cv::Mat &c = objective->value;
        const cv::Mat &a_and_b = constraints->value;
        const int n = c.rows == 1 ? c.cols : c.rows;
        const int64_t n64 = static_cast<int64_t>(n);
        const int64_t m64 = static_cast<int64_t>(a_and_b.rows);
        const int64_t int_max = std::numeric_limits<int>::max();

        // ABI safety: OpenCV 4.10 initialize_simplex writes B[0] and scans a
        // constraint row before any OpenCV assertion can establish rows > 0.
        if (a_and_b.rows < 1) {
            return invalid_argument("linear program requires at least one constraint row");
        }

        // ABI safety: OpenCV 4.10 constructs bigC with N + 1 columns and bigB
        // with Constraints.cols + 1 = N + 2 columns using signed int arithmetic.
        if (n64 < 1 || n64 > int_max - 2) {
            return invalid_argument("linear program variable count exceeds safe limits");
        }

        // ABI safety: OpenCV 4.10 initialize_simplex evaluates c.cols + b.rows
        // as signed int for indexToRow.resize; overflow can create an undersized
        // vector subsequently indexed by simplex variable identifiers.
        if (n64 + 1 + m64 > int_max) {
            return invalid_argument("linear program N + 1 + M exceeds INT_MAX");
        }

        // ABI safety: OpenCV 4.10 allocates bigB as M x (N + 2) doubles and
        // bigC and z as N + 1 and N doubles. A wrapped size_t product could
        // produce undersized workspace before simplex indexing begins.
        if (!solve_lp_workspace_fits_size_t(n, a_and_b.rows)) {
            return invalid_argument("linear program workspace exceeds size_t");
        }

        // OpenCV 4.10's final feasibility check multiplies the original
        // constraints by its Float64 candidate z. Convert both inputs first so
        // all documented Float32/Float64 combinations have a Float64 check.
        cv::Mat objective64;
        cv::Mat constraints64;
        c.convertTo(objective64, CV_64FC1);
        a_and_b.convertTo(constraints64, CV_64FC1);
        cv::Mat solution;
#if CV_VERSION_MAJOR > 4 || (CV_VERSION_MAJOR == 4 && CV_VERSION_MINOR >= 8)
        const int native_status =
            cv::solveLP(objective64, constraints64, solution,
                        constraint_tolerance);
#else
        // OpenCV 4.6 has only the 3-argument solveLP and no caller-visible
        // constraint tolerance. The Ada default 1e-12 is the later 3-argument
        // OpenCV default; 4.6 uses exact (zero-slack) comparisons internally.
        // Accept the default and exact-zero requests, but do not pretend a
        // custom nonzero tolerance is honored.
        if (constraint_tolerance != 0.0 &&
            constraint_tolerance != 1e-12) {
            return invalid_argument(
                "constraint_tolerance other than 0 or the 1e-12 default is "
                "not supported by this OpenCV version");
        }
        const int native_status =
            cv::solveLP(objective64, constraints64, solution);
#endif
        switch (native_status) {
        case cv::SOLVELP_SINGLE:
        case cv::SOLVELP_MULTI: {
            std::unique_ptr<opencv_core_mat_handle> solution_handle(
                new opencv_core_mat_handle(solution));
            *out_solution = solution_handle.release();
            *out_lp_status = native_status == cv::SOLVELP_SINGLE
                                 ? OPENCV_CORE_LP_UNIQUE
                                 : OPENCV_CORE_LP_MULTIPLE;
            return OPENCV_CORE_OK;
        }
        case cv::SOLVELP_UNBOUNDED:
            *out_lp_status = OPENCV_CORE_LP_UNBOUNDED;
            return OPENCV_CORE_OK;
        case cv::SOLVELP_UNFEASIBLE:
            *out_lp_status = OPENCV_CORE_LP_INFEASIBLE;
            return OPENCV_CORE_OK;
#if CV_VERSION_MAJOR > 4 || (CV_VERSION_MAJOR == 4 && CV_VERSION_MINOR >= 8)
        case cv::SOLVELP_LOST:
            *out_lp_status = OPENCV_CORE_LP_NUMERICAL_LOSS;
            return OPENCV_CORE_OK;
#endif
        default:
            return invalid_argument("OpenCV solveLP returned an unknown result");
        }
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_solve_cubic(const opencv_core_mat_handle *coefficients,
                            int32_t *out_root_count,
                            opencv_core_mat_handle **out_roots) {
    clear_error();

    if (out_root_count != nullptr) {
        *out_root_count = 0;
    }
    if (out_roots != nullptr) {
        *out_roots = nullptr;
    }

    if (coefficients == nullptr || out_root_count == nullptr ||
        out_roots == nullptr) {
        return invalid_argument(
            "solve cubic requires a Mat handle and non-null output pointers");
    }

    try {
        cv::Mat roots;
        const int root_count = cv::solveCubic(coefficients->value, roots);

        if (root_count > 0) {
            std::unique_ptr<opencv_core_mat_handle> roots_handle(
                new opencv_core_mat_handle(roots));
            *out_roots = roots_handle.release();
        }

        *out_root_count = root_count;
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_solve_poly_effective_degree(
    const opencv_core_mat_handle *coefficients, int32_t *out_degree,
    uint8_t *out_has_leading_coefficient) {
    clear_error();

    if (out_degree != nullptr) {
        *out_degree = 0;
    }
    if (out_has_leading_coefficient != nullptr) {
        *out_has_leading_coefficient = UINT8_C(0);
    }

    if (coefficients == nullptr || out_degree == nullptr ||
        out_has_leading_coefficient == nullptr) {
        return invalid_argument(
            "solve polynomial effective degree requires a Mat handle and output pointers");
    }

    // ABI safety: solve_poly_effective_degree indexes the converted vector by
    // degree, so non-vector or more-than-two-channel input could otherwise
    // perform out-of-bounds access before OpenCV validates it.
    if (coefficients->value.rows <= 0 || coefficients->value.cols <= 0 ||
        (coefficients->value.rows != 1 && coefficients->value.cols != 1) ||
        coefficients->value.channels() > 2) {
        return invalid_argument(
            "solve polynomial effective degree requires a non-empty one- or two-channel vector");
    }

    try {
        bool has_leading_coefficient = false;
        *out_degree = solve_poly_effective_degree(
            coefficients->value, &has_leading_coefficient);
        *out_has_leading_coefficient = has_leading_coefficient ? UINT8_C(1) : UINT8_C(0);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_solve_poly(const opencv_core_mat_handle *coefficients,
                           int32_t maximum_iterations,
                           opencv_core_mat_handle **out_roots,
                           double *out_maximum_correction) {
    clear_error();

    if (out_roots != nullptr) {
        *out_roots = nullptr;
    }
    if (out_maximum_correction != nullptr) {
        *out_maximum_correction = 0.0;
    }

    if (coefficients == nullptr || out_roots == nullptr ||
        out_maximum_correction == nullptr) {
        return invalid_argument(
            "solve polynomial requires a Mat handle and non-null output pointers");
    }

    const int rows = coefficients->value.rows;
    const int columns = coefficients->value.cols;
    if ((rows == 1 || columns == 1) && rows >= 0 && columns >= 0) {
        const int degree = rows == 1 ? columns - 1 : rows - 1;
        // ABI safety: cv::solvePoly evaluates n * 2 + 2 as signed int for
        // its AutoBuffer size before conversion to an allocation size.
        if (degree > (std::numeric_limits<int>::max() - 2) / 2) {
            return invalid_argument(
                "coefficient vector degree exceeds solvePoly's safe range");
        }
    }

    try {
        cv::Mat roots;
        const double maximum_correction =
            cv::solvePoly(coefficients->value, roots, maximum_iterations);
        const int effective_degree =
            solve_poly_effective_degree(
                coefficients->value, nullptr);
        std::unique_ptr<opencv_core_mat_handle> roots_handle(
            new opencv_core_mat_handle(
                effective_degree == roots.rows
                    ? roots
                    : roots.rowRange(0, effective_degree).clone()));
        *out_roots = roots_handle.release();
        *out_maximum_correction = maximum_correction;
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_matrix_multiply(const opencv_core_mat_handle *left,
                                const opencv_core_mat_handle *right,
                                opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat != nullptr) {
        *out_mat = nullptr;
    }

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    if (left == nullptr || right == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        cv::Mat result;
        cv::gemm(left->value, right->value, 1.0, cv::noArray(), 0.0, result, 0);

        std::unique_ptr<opencv_core_mat_handle> result_handle(
            new opencv_core_mat_handle(result));
        *out_mat = result_handle.release();
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_matrix_multiply_add(const opencv_core_mat_handle *left,
                                    const opencv_core_mat_handle *right,
                                    const opencv_core_mat_handle *addend,
                                    double product_scale,
                                    double addend_scale,
                                    opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat != nullptr) {
        *out_mat = nullptr;
    }

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    if (left == nullptr || right == nullptr || addend == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        cv::Mat result;
        cv::gemm(left->value, right->value, product_scale, addend->value,
                 addend_scale, result, 0);

        std::unique_ptr<opencv_core_mat_handle> result_handle(
            new opencv_core_mat_handle(result));
        *out_mat = result_handle.release();
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_transposed_product(const opencv_core_mat_handle *source,
                                   uint8_t order, double scale,
                                   int32_t output_depth,
                                   opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat != nullptr) {
        *out_mat = nullptr;
    }

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    if (source == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        bool a_t_a;
        switch (order) {
        case OPENCV_CORE_TRANSPOSED_PRODUCT_TRANSPOSE_TIMES_SELF:
            a_t_a = true;
            break;
        case OPENCV_CORE_TRANSPOSED_PRODUCT_SELF_TIMES_TRANSPOSE:
            a_t_a = false;
            break;
        default:
            return invalid_argument(
                "transposed product order is not a supported identifier");
        }

        int requested_dtype = -1;
        if (output_depth != OPENCV_CORE_DEFAULT_OUTPUT_DEPTH &&
            !to_opencv_depth(output_depth, requested_dtype)) {
            return invalid_argument(
                "output depth is not a supported depth identifier");
        }

        cv::Mat result;
        cv::mulTransposed(source->value, result, a_t_a, cv::noArray(), scale,
                          requested_dtype);

        std::unique_ptr<opencv_core_mat_handle> result_handle(
            new opencv_core_mat_handle(result));
        *out_mat = result_handle.release();
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_transposed_product_with_delta(
    const opencv_core_mat_handle *source, const opencv_core_mat_handle *delta,
    uint8_t order, double scale, int32_t output_depth,
    opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat != nullptr) {
        *out_mat = nullptr;
    }

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    if (source == nullptr || delta == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        bool a_t_a;
        switch (order) {
        case OPENCV_CORE_TRANSPOSED_PRODUCT_TRANSPOSE_TIMES_SELF:
            a_t_a = true;
            break;
        case OPENCV_CORE_TRANSPOSED_PRODUCT_SELF_TIMES_TRANSPOSE:
            a_t_a = false;
            break;
        default:
            return invalid_argument(
                "transposed product order is not a supported identifier");
        }

        int requested_dtype = -1;
        if (output_depth != OPENCV_CORE_DEFAULT_OUTPUT_DEPTH &&
            !to_opencv_depth(output_depth, requested_dtype)) {
            return invalid_argument(
                "output depth is not a supported depth identifier");
        }

        cv::Mat result;
        cv::mulTransposed(source->value, result, a_t_a, delta->value, scale,
                          requested_dtype);

        std::unique_ptr<opencv_core_mat_handle> result_handle(
            new opencv_core_mat_handle(result));
        *out_mat = result_handle.release();
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_covariance(const opencv_core_mat_handle *source,
                           int32_t orientation, int32_t scaling,
                           opencv_core_mat_handle **out_covariance,
                           opencv_core_mat_handle **out_mean) {
    clear_error();

    if (out_covariance != nullptr) {
        *out_covariance = nullptr;
    }
    if (out_mean != nullptr) {
        *out_mean = nullptr;
    }

    if (out_covariance == nullptr || out_mean == nullptr) {
        return invalid_argument("output Mat handles must not be null");
    }

    if (out_covariance == out_mean) {
        return invalid_argument("output Mat handle pointers must be distinct");
    }

    if (source == nullptr) {
        return invalid_argument("source Mat handle must not be null");
    }

    int flags = cv::COVAR_NORMAL;
    switch (orientation) {
    case OPENCV_CORE_SAMPLE_ORIENTATION_ROWS:
        flags |= cv::COVAR_ROWS;
        break;
    case OPENCV_CORE_SAMPLE_ORIENTATION_COLUMNS:
        flags |= cv::COVAR_COLS;
        break;
    default:
        return invalid_argument(
            "sample orientation is not a supported identifier");
    }

    switch (scaling) {
    case OPENCV_CORE_COVARIANCE_SCALING_UNSCALED:
        break;
    case OPENCV_CORE_COVARIANCE_SCALING_BY_SAMPLE_COUNT:
        flags |= cv::COVAR_SCALE;
        break;
    default:
        return invalid_argument(
            "covariance scaling is not a supported identifier");
    }

    try {
        cv::Mat covariance;
        cv::Mat mean;
        const int ctype = source->value.depth();
        cv::calcCovarMatrix(source->value, covariance, mean, flags, ctype);

        std::unique_ptr<opencv_core_mat_handle> covariance_handle(
            new opencv_core_mat_handle(covariance));
        std::unique_ptr<opencv_core_mat_handle> mean_handle(
            new opencv_core_mat_handle(mean));

        *out_covariance = covariance_handle.release();
        *out_mean = mean_handle.release();
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_eigen_decomposition(
    const opencv_core_mat_handle *source,
    opencv_core_mat_handle **out_eigenvalues,
    opencv_core_mat_handle **out_eigenvectors) {
    clear_error();

    if (out_eigenvalues != nullptr) {
        *out_eigenvalues = nullptr;
    }
    if (out_eigenvectors != nullptr) {
        *out_eigenvectors = nullptr;
    }

    if (out_eigenvalues == nullptr || out_eigenvectors == nullptr) {
        return invalid_argument("output Mat handles must not be null");
    }

    if (out_eigenvalues == out_eigenvectors) {
        return invalid_argument("output Mat handle pointers must be distinct");
    }

    if (source == nullptr) {
        return invalid_argument("source Mat handle must not be null");
    }

    try {
        // ABI safety: OpenCV 4.10's non-Eigen Jacobi backend computes
        // maxIters = n*n*30 using signed int. Reject dimensions that would
        // overflow before the backend can safely complete or fail.
        // 8460 is the largest n such that n*n*30 still fits in INT_MAX.
        if (source->value.rows > 8460) {
            return invalid_argument(
                "eigen source dimension would overflow OpenCV 4.10 Jacobi maxIters");
        }

        cv::Mat eigenvalues;
        cv::Mat eigenvectors;
        const bool ok = cv::eigen(source->value, eigenvalues, eigenvectors);
        if (!ok) {
            set_error("eigen decomposition did not succeed");
            return OPENCV_CORE_ERROR_OPENCV;
        }

        std::unique_ptr<opencv_core_mat_handle> eigenvalues_handle(
            new opencv_core_mat_handle(eigenvalues));
        std::unique_ptr<opencv_core_mat_handle> eigenvectors_handle(
            new opencv_core_mat_handle(eigenvectors));

        *out_eigenvalues = eigenvalues_handle.release();
        *out_eigenvectors = eigenvectors_handle.release();
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_non_symmetric_eigen_decomposition(
    const opencv_core_mat_handle *source,
    opencv_core_mat_handle **out_eigenvalues,
    opencv_core_mat_handle **out_eigenvectors) {
    clear_error();

    if (out_eigenvalues != nullptr) {
        *out_eigenvalues = nullptr;
    }
    if (out_eigenvectors != nullptr) {
        *out_eigenvectors = nullptr;
    }

    if (out_eigenvalues == nullptr || out_eigenvectors == nullptr) {
        return invalid_argument("output Mat handles must not be null");
    }

    if (out_eigenvalues == out_eigenvectors) {
        return invalid_argument("output Mat handle pointers must be distinct");
    }

    if (source == nullptr) {
        return invalid_argument("source Mat handle must not be null");
    }

    try {
        // ABI safety: OpenCV 4.10's general eigensolver computes
        // max_iters_count = 1000 * n using signed int before it can report
        // non-convergence. n <= INT_MAX / 1000 is required to prevent that
        // internal signed overflow.
        if (source->value.rows > std::numeric_limits<int>::max() / 1000) {
            return invalid_argument(
                "non-symmetric eigen source dimension would overflow OpenCV 4.10 iteration limit");
        }

        cv::Mat eigenvalues;
        cv::Mat eigenvectors;
        cv::eigenNonSymmetric(source->value, eigenvalues, eigenvectors);

        std::unique_ptr<opencv_core_mat_handle> eigenvalues_handle(
            new opencv_core_mat_handle(eigenvalues));
        std::unique_ptr<opencv_core_mat_handle> eigenvectors_handle(
            new opencv_core_mat_handle(eigenvectors));

        *out_eigenvalues = eigenvalues_handle.release();
        *out_eigenvectors = eigenvectors_handle.release();
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_principal_component_analysis(
    const opencv_core_mat_handle *source, int32_t orientation,
    int32_t max_components, opencv_core_mat_handle **out_mean,
    opencv_core_mat_handle **out_eigenvalues,
    opencv_core_mat_handle **out_eigenvectors) {
    clear_error();

    if (out_mean != nullptr) {
        *out_mean = nullptr;
    }
    if (out_eigenvalues != nullptr) {
        *out_eigenvalues = nullptr;
    }
    if (out_eigenvectors != nullptr) {
        *out_eigenvectors = nullptr;
    }

    if (out_mean == nullptr || out_eigenvalues == nullptr ||
        out_eigenvectors == nullptr) {
        return invalid_argument("output Mat handles must not be null");
    }

    if (out_mean == out_eigenvalues || out_mean == out_eigenvectors ||
        out_eigenvalues == out_eigenvectors) {
        return invalid_argument("output Mat handle pointers must be distinct");
    }

    if (source == nullptr) {
        return invalid_argument("source Mat handle must not be null");
    }

    int flags = 0;
    int sample_count = 0;
    int feature_count = 0;
    switch (orientation) {
    case OPENCV_CORE_SAMPLE_ORIENTATION_ROWS:
        flags = cv::PCA::DATA_AS_ROW;
        sample_count = source->value.rows;
        feature_count = source->value.cols;
        break;
    case OPENCV_CORE_SAMPLE_ORIENTATION_COLUMNS:
        flags = cv::PCA::DATA_AS_COL;
        sample_count = source->value.cols;
        feature_count = source->value.rows;
        break;
    default:
        return invalid_argument(
            "sample orientation is not a supported identifier");
    }

    if (max_components < 0) {
        return invalid_argument("max_components must not be negative");
    }

    try {
        // ABI safety: OpenCV 4.10 PCA calls cv::eigen on a
        // min(sample_count, feature_count)-square covariance matrix. The
        // non-Eigen Jacobi backend computes maxIters = n*n*30 using signed
        // int, so reject dimensions above 8460 before that overflow occurs.
        const int available_components =
            std::min(sample_count, feature_count);
        if (available_components > 8460) {
            return invalid_argument(
                "PCA component-space dimension would overflow OpenCV 4.10 "
                "Jacobi maxIters");
        }

        cv::PCA pca;
        pca(source->value, cv::Mat(), flags, max_components);

        std::unique_ptr<opencv_core_mat_handle> mean_handle(
            new opencv_core_mat_handle(pca.mean));
        std::unique_ptr<opencv_core_mat_handle> eigenvalues_handle(
            new opencv_core_mat_handle(pca.eigenvalues));
        std::unique_ptr<opencv_core_mat_handle> eigenvectors_handle(
            new opencv_core_mat_handle(pca.eigenvectors));

        *out_mean = mean_handle.release();
        *out_eigenvalues = eigenvalues_handle.release();
        *out_eigenvectors = eigenvectors_handle.release();
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_linear_discriminant_analysis(
    const opencv_core_mat_handle *samples,
    const opencv_core_mat_handle *labels, int32_t components,
    opencv_core_mat_handle **out_eigenvalues,
    opencv_core_mat_handle **out_eigenvectors) {
    clear_error();

    if (out_eigenvalues != nullptr) {
        *out_eigenvalues = nullptr;
    }
    if (out_eigenvectors != nullptr) {
        *out_eigenvectors = nullptr;
    }
    if (out_eigenvalues == nullptr || out_eigenvectors == nullptr) {
        return invalid_argument("LDA output Mat handles must not be null");
    }
    if (out_eigenvalues == out_eigenvectors) {
        return invalid_argument(
            "LDA output Mat handle pointers must be distinct");
    }
    if (samples == nullptr || labels == nullptr) {
        return invalid_argument("LDA sample and label Mat handles must not be null");
    }
    if (components < 0) {
        return invalid_argument("LDA components must not be negative");
    }

    try {
        const cv::Mat &sample_mat = samples->value;
        const cv::Mat &label_mat = labels->value;
        const int sample_count = sample_mat.rows;

        // ABI safety: OpenCV 4.10 reads every label with tmp.at<int>(i)
        // before validating its type. A non-CV_32SC1 Mat would therefore be
        // interpreted with the wrong element width.
        if (label_mat.type() != CV_32SC1 ||
            (label_mat.rows != 1 && label_mat.cols != 1) ||
            label_mat.total() != static_cast<size_t>(sample_count)) {
            return invalid_argument(
                "LDA labels must be an Int32 C1 row or column vector with one label per sample");
        }

        // ABI safety: OpenCV 4.10's EigenvalueDecomposition can use either
        // max_iters_count = 1000 * n in its nonsymmetric path or the symmetric
        // cv::eigen fallback, whose Jacobi backend computes n*n*30 with signed
        // int. 8460 is the largest safe Jacobi dimension and also makes
        // 1000*n safe before either path can run.
        if (sample_mat.cols > maximum_jacobi_dimension) {
            return invalid_argument(
                "LDA feature count exceeds OpenCV 4.10 eigensolver safety limit");
        }

        std::set<int> classes;
        for (int row = 0; row < sample_count; ++row) {
            classes.insert(label_mat.rows == 1 ? label_mat.at<int>(0, row)
                                               : label_mat.at<int>(row, 0));
        }
        const int class_count = static_cast<int>(classes.size());
        if (class_count < 2) {
            return invalid_argument("LDA requires at least two distinct labels");
        }

        const int maximum_components =
            std::min(class_count - 1, sample_mat.cols);
        const int retained_components =
            components == 0 ? maximum_components : static_cast<int>(components);
        if (retained_components < 1 || retained_components > maximum_components) {
            return invalid_argument(
                "LDA components must not exceed min(class count - 1, feature count)");
        }

        // LDA centers its working data in place. Cloning preserves borrowed
        // Float64 inputs as well as Float32 inputs converted by OpenCV.
        cv::Mat working_samples = sample_mat.clone();
        cv::LDA lda(retained_components);
        lda.compute(working_samples, label_mat);

        cv::Mat eigenvalues = lda.eigenvalues().t();
        eigenvalues = eigenvalues.clone();
        cv::Mat eigenvectors = lda.eigenvectors().clone();
        std::unique_ptr<opencv_core_mat_handle> eigenvalues_handle(
            new opencv_core_mat_handle(eigenvalues));
        std::unique_ptr<opencv_core_mat_handle> eigenvectors_handle(
            new opencv_core_mat_handle(eigenvectors));

        *out_eigenvalues = eigenvalues_handle.release();
        *out_eigenvectors = eigenvectors_handle.release();
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_lda_project(const opencv_core_mat_handle *source,
                            const opencv_core_mat_handle *eigenvectors,
                            opencv_core_mat_handle **out_result) {
    clear_error();

    if (out_result != nullptr) {
        *out_result = nullptr;
    }
    if (source == nullptr || eigenvectors == nullptr || out_result == nullptr) {
        return invalid_argument("LDA projection Mat handles must not be null");
    }

    const cv::Mat &source_mat = source->value;
    const cv::Mat &basis_mat = eigenvectors->value;
    // ABI safety: cv::LDA::subspaceProject converts to W.type() then enters
    // cv::gemm. Reject malformed raw operands before that internal GEMM path
    // can interpret incompatible element widths or dimensions.
    if (basis_mat.type() != CV_64FC1 || basis_mat.rows < 1 ||
        basis_mat.cols < 1 || basis_mat.cols > basis_mat.rows) {
        return invalid_argument("LDA eigenvectors must be Float64 C1 D x K with 1 <= K <= D");
    }
    if ((source_mat.type() != CV_32FC1 && source_mat.type() != CV_64FC1) ||
        source_mat.rows < 1 || source_mat.cols != basis_mat.rows) {
        return invalid_argument("LDA projection source must be Float32 or Float64 C1 N x D");
    }

    try {
        cv::Mat result =
            cv::LDA::subspaceProject(basis_mat, cv::Mat(), source_mat);
        std::unique_ptr<opencv_core_mat_handle> result_handle(
            new opencv_core_mat_handle(result));
        *out_result = result_handle.release();
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_lda_reconstruct(const opencv_core_mat_handle *coordinates,
                                const opencv_core_mat_handle *eigenvectors,
                                opencv_core_mat_handle **out_result) {
    clear_error();

    if (out_result != nullptr) {
        *out_result = nullptr;
    }
    if (coordinates == nullptr || eigenvectors == nullptr || out_result == nullptr) {
        return invalid_argument("LDA reconstruction Mat handles must not be null");
    }

    const cv::Mat &coordinate_mat = coordinates->value;
    const cv::Mat &basis_mat = eigenvectors->value;
    // ABI safety: cv::LDA::subspaceReconstruct converts to W.type() then
    // enters cv::gemm with GEMM_2_T. Reject malformed raw operands before that
    // internal GEMM path can interpret incompatible element widths or dimensions.
    if (basis_mat.type() != CV_64FC1 || basis_mat.rows < 1 ||
        basis_mat.cols < 1 || basis_mat.cols > basis_mat.rows) {
        return invalid_argument("LDA eigenvectors must be Float64 C1 D x K with 1 <= K <= D");
    }
    if ((coordinate_mat.type() != CV_32FC1 && coordinate_mat.type() != CV_64FC1) ||
        coordinate_mat.rows < 1 || coordinate_mat.cols != basis_mat.cols) {
        return invalid_argument("LDA coordinates must be Float32 or Float64 C1 N x K");
    }

    try {
        cv::Mat result =
            cv::LDA::subspaceReconstruct(basis_mat, cv::Mat(), coordinate_mat);
        std::unique_ptr<opencv_core_mat_handle> result_handle(
            new opencv_core_mat_handle(result));
        *out_result = result_handle.release();
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_principal_component_analysis_retained_variance(
    const opencv_core_mat_handle *source, int32_t orientation,
    double retained_variance, opencv_core_mat_handle **out_mean,
    opencv_core_mat_handle **out_eigenvalues,
    opencv_core_mat_handle **out_eigenvectors) {
    clear_error();

    if (out_mean != nullptr) {
        *out_mean = nullptr;
    }
    if (out_eigenvalues != nullptr) {
        *out_eigenvalues = nullptr;
    }
    if (out_eigenvectors != nullptr) {
        *out_eigenvectors = nullptr;
    }

    if (out_mean == nullptr || out_eigenvalues == nullptr ||
        out_eigenvectors == nullptr) {
        return invalid_argument("output Mat handles must not be null");
    }

    if (out_mean == out_eigenvalues || out_mean == out_eigenvectors ||
        out_eigenvalues == out_eigenvectors) {
        return invalid_argument("output Mat handle pointers must be distinct");
    }

    if (source == nullptr) {
        return invalid_argument("source Mat handle must not be null");
    }

    int flags = 0;
    int sample_count = 0;
    int feature_count = 0;
    switch (orientation) {
    case OPENCV_CORE_SAMPLE_ORIENTATION_ROWS:
        flags = cv::PCA::DATA_AS_ROW;
        sample_count = source->value.rows;
        feature_count = source->value.cols;
        break;
    case OPENCV_CORE_SAMPLE_ORIENTATION_COLUMNS:
        flags = cv::PCA::DATA_AS_COL;
        sample_count = source->value.cols;
        feature_count = source->value.rows;
        break;
    default:
        return invalid_argument(
            "sample orientation is not a supported identifier");
    }

    try {
        // ABI safety: OpenCV 4.10 PCA calls cv::eigen on a
        // min(sample_count, feature_count)-square covariance matrix. The
        // non-Eigen Jacobi backend computes maxIters = n*n*30 using signed
        // int, so reject dimensions above 8460 before that overflow occurs.
        const int available_components =
            std::min(sample_count, feature_count);
        if (available_components > 8460) {
            return invalid_argument(
                "PCA component-space dimension would overflow OpenCV 4.10 "
                "Jacobi maxIters");
        }

        // retained_variance is already double so this selects
        // PCA::operator()(..., double retainedVariance), not the
        // integer maxComponents overload.
        cv::PCA pca;
        pca(source->value, cv::Mat(), flags, retained_variance);

        std::unique_ptr<opencv_core_mat_handle> mean_handle(
            new opencv_core_mat_handle(pca.mean));
        std::unique_ptr<opencv_core_mat_handle> eigenvalues_handle(
            new opencv_core_mat_handle(pca.eigenvalues));
        std::unique_ptr<opencv_core_mat_handle> eigenvectors_handle(
            new opencv_core_mat_handle(pca.eigenvectors));

        *out_mean = mean_handle.release();
        *out_eigenvalues = eigenvalues_handle.release();
        *out_eigenvectors = eigenvectors_handle.release();
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_pca_project(
    const opencv_core_mat_handle *source,
    const opencv_core_mat_handle *mean,
    const opencv_core_mat_handle *eigenvectors, int32_t orientation,
    opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat != nullptr) {
        *out_mat = nullptr;
    }

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    if (source == nullptr || mean == nullptr || eigenvectors == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    switch (orientation) {
    case OPENCV_CORE_SAMPLE_ORIENTATION_ROWS:
    case OPENCV_CORE_SAMPLE_ORIENTATION_COLUMNS:
        break;
    default:
        return invalid_argument(
            "sample orientation is not a supported identifier");
    }

    try {
        cv::PCA pca;
        cv::Mat result;
        if (orientation == OPENCV_CORE_SAMPLE_ORIENTATION_ROWS) {
            pca.mean = mean->value;
            pca.eigenvectors = eigenvectors->value;
            result = pca.project(source->value);
        } else {
            // OpenCV 4.10 PCA::project chooses its multiplication
            // branch with mean.rows == 1. A one-feature column mean
            // is 1x1, so native inference is ambiguous. Transpose the
            // column layout into the row-oriented path instead.
            pca.mean = mean->value.t();
            pca.eigenvectors = eigenvectors->value;
            result = pca.project(source->value.t()).t();
        }

        std::unique_ptr<opencv_core_mat_handle> result_handle(
            new opencv_core_mat_handle(result));
        *out_mat = result_handle.release();
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_pca_back_project(
    const opencv_core_mat_handle *source,
    const opencv_core_mat_handle *mean,
    const opencv_core_mat_handle *eigenvectors, int32_t orientation,
    opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat != nullptr) {
        *out_mat = nullptr;
    }

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    if (source == nullptr || mean == nullptr || eigenvectors == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    switch (orientation) {
    case OPENCV_CORE_SAMPLE_ORIENTATION_ROWS:
    case OPENCV_CORE_SAMPLE_ORIENTATION_COLUMNS:
        break;
    default:
        return invalid_argument(
            "sample orientation is not a supported identifier");
    }

    try {
        cv::PCA pca;
        cv::Mat result;
        if (orientation == OPENCV_CORE_SAMPLE_ORIENTATION_ROWS) {
            pca.mean = mean->value;
            pca.eigenvectors = eigenvectors->value;
            result = pca.backProject(source->value);
        } else {
            // OpenCV 4.10 PCA::backProject also branches on
            // mean.rows == 1, so a 1x1 column mean is ambiguous.
            // Transpose into the row-oriented path instead.
            pca.mean = mean->value.t();
            pca.eigenvectors = eigenvectors->value;
            result = pca.backProject(source->value.t()).t();
        }

        std::unique_ptr<opencv_core_mat_handle> result_handle(
            new opencv_core_mat_handle(result));
        *out_mat = result_handle.release();
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_singular_value_decomposition(
    const opencv_core_mat_handle *source,
    opencv_core_mat_handle **out_singular_values,
    opencv_core_mat_handle **out_u,
    opencv_core_mat_handle **out_v_transpose) {
    clear_error();

    if (out_singular_values != nullptr) {
        *out_singular_values = nullptr;
    }
    if (out_u != nullptr) {
        *out_u = nullptr;
    }
    if (out_v_transpose != nullptr) {
        *out_v_transpose = nullptr;
    }

    if (out_singular_values == nullptr || out_u == nullptr ||
        out_v_transpose == nullptr) {
        return invalid_argument("output Mat handles must not be null");
    }

    if (out_singular_values == out_u ||
        out_singular_values == out_v_transpose ||
        out_u == out_v_transpose) {
        return invalid_argument("output Mat handle pointers must be distinct");
    }

    if (source == nullptr) {
        return invalid_argument("source Mat handle must not be null");
    }

    try {
        cv::Mat singular_values;
        cv::Mat u;
        cv::Mat v_transpose;
        cv::SVD::compute(source->value, singular_values, u, v_transpose, 0);

        std::unique_ptr<opencv_core_mat_handle> singular_values_handle(
            new opencv_core_mat_handle(singular_values));
        std::unique_ptr<opencv_core_mat_handle> u_handle(
            new opencv_core_mat_handle(u));
        std::unique_ptr<opencv_core_mat_handle> v_transpose_handle(
            new opencv_core_mat_handle(v_transpose));

        *out_singular_values = singular_values_handle.release();
        *out_u = u_handle.release();
        *out_v_transpose = v_transpose_handle.release();
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_svd_back_substitute(
    const opencv_core_mat_handle *singular_values,
    const opencv_core_mat_handle *u,
    const opencv_core_mat_handle *v_transpose,
    const opencv_core_mat_handle *right_hand_side,
    opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat != nullptr) {
        *out_mat = nullptr;
    }

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    if (singular_values == nullptr || u == nullptr ||
        v_transpose == nullptr || right_hand_side == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    const cv::Mat &w = singular_values->value;
    const cv::Mat &left = u->value;
    const cv::Mat &vt = v_transpose->value;
    const cv::Mat &rhs = right_hand_side->value;

    // ABI safety: OpenCV 4.10 SVBkSbImpl_ zeros the destination with
    // x[i * ldx + j] using signed int index arithmetic. The wrapper
    // destination is newly allocated and packed, so ldx equals the
    // RHS column count K. Valid Mat dimensions are each at most
    // INT_MAX, but N * K can still overflow int before OpenCV writes
    // the solution.
    if (vt.cols > 0 && rhs.cols > 0 &&
        int32_product_exceeds_max(vt.cols, rhs.cols)) {
        return invalid_argument(
            "SVD back substitution destination index N * K exceeds INT_MAX");
    }

    const size_t elem_size = left.elemSize();
    const size_t u_ld =
        elem_size == 0 ? 0 : left.step / elem_size;
    // ABI safety: OpenCV 4.10 SVBkSbImpl_ indexes left singular
    // vectors as u[j * udelta1]. For compact U (uT = false), udelta1
    // is (int)(u.step / sizeof(element)). A packed U row has stride
    // R, and a Region can have a still-larger parent stride, so
    // U.rows * that stride can overflow int.
    if (u_ld > static_cast<size_t>(std::numeric_limits<int32_t>::max()) ||
        (left.rows > 0 && u_ld > 0 &&
         int32_product_exceeds_max(left.rows, static_cast<int32_t>(u_ld)))) {
        return invalid_argument(
            "SVD back substitution U index exceeds INT_MAX");
    }

    const size_t w_elem_size = w.elemSize();
    const size_t w_inc =
        w.rows == 1
            ? 1
            : (w_elem_size == 0 ? 0 : w.step / w_elem_size);
    const int32_t nm = left.rows < vt.cols ? left.rows : vt.cols;
    // ABI safety: OpenCV 4.10 SVBkSbImpl_ reads singular values as
    // w[i * incw]. A compact packed column has incw = 1, but a
    // Region can inherit a parent row stride whose product with R
    // overflows int.
    if (w_inc > static_cast<size_t>(std::numeric_limits<int32_t>::max()) ||
        (nm > 0 && w_inc > 0 &&
         int32_product_exceeds_max(nm, static_cast<int32_t>(w_inc)))) {
        return invalid_argument(
            "SVD back substitution W index exceeds INT_MAX");
    }

    const size_t rhs_element_size = rhs.elemSize();
    const size_t rhs_ld =
        rhs_element_size == 0 ? 0 : rhs.step / rhs_element_size;
    // ABI safety: OpenCV 4.10 SVBkSb converts bstep / sizeof(T) from
    // size_t to int ldb. A non-contiguous Region can inherit a parent
    // row stride larger than INT_MAX even when logical Rows/Columns
    // are individually valid. For a single-column RHS, SVBkSbImpl_
    // then evaluates b[j * ldb] with signed int multiplication, so
    // M * rhs_ld must also fit int. Multi-column RHS uses MatrAXPY,
    // which advances the RHS pointer incrementally by ldb rather than
    // forming that product.
    if (rhs_ld > static_cast<size_t>(std::numeric_limits<int32_t>::max()) ||
        (rhs.cols == 1 && left.rows > 0 && rhs_ld > 0 &&
         int32_product_exceeds_max(left.rows,
                                   static_cast<int32_t>(rhs_ld)))) {
        return invalid_argument(
            "SVD back substitution RHS index exceeds INT_MAX");
    }

    const size_t vt_element_size = vt.elemSize();
    const size_t vt_ld =
        vt_element_size == 0 ? 0 : vt.step / vt_element_size;
    // ABI safety: OpenCV 4.10 SVBkSb converts vstep / sizeof(T) from
    // size_t to int ldv. This API calls SVBkSb with vT = true, so
    // vdelta0 = ldv and the outer loop advances the V pointer by that
    // converted stride. An inherited Region stride can exceed INT_MAX
    // even when the logical V_Transpose dimensions are individually
    // valid. The loop does not form a signed R * ldv product.
    if (vt_ld > static_cast<size_t>(std::numeric_limits<int32_t>::max())) {
        return invalid_argument(
            "SVD back substitution V_Transpose stride exceeds INT_MAX");
    }

    try {
        cv::Mat result;
        cv::SVD::backSubst(w, left, vt, rhs, result);

        std::unique_ptr<opencv_core_mat_handle> result_handle(
            new opencv_core_mat_handle(result));
        *out_mat = result_handle.release();
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_pseudo_inverse(
    const opencv_core_mat_handle *source,
    opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat != nullptr) {
        *out_mat = nullptr;
    }

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    if (source == nullptr) {
        return invalid_argument("source Mat handle must not be null");
    }

    const cv::Mat &src = source->value;
    // ABI safety: OpenCV 4.10 empty-RHS SVD::backSubst creates an
    // N x M packed destination and zeros it with x[i * ldx + j]
    // using signed int index arithmetic and ldx = M. That product
    // is N * M. Compact U is later indexed as u[j * udelta1] with
    // udelta1 = R = min(M, N), so M * R <= M * N. Rejecting
    // M * N > INT_MAX therefore also bounds the compact U span.
    if (src.rows > 0 && src.cols > 0 &&
        int32_product_exceeds_max(src.rows, src.cols)) {
        return invalid_argument(
            "pseudoinverse destination index N * M exceeds INT_MAX");
    }

    try {
        cv::Mat singular_values;
        cv::Mat u;
        cv::Mat v_transpose;
        cv::Mat result;
        cv::SVD::compute(src, singular_values, u, v_transpose, 0);
        cv::SVD::backSubst(singular_values, u, v_transpose, cv::Mat(), result);

        std::unique_ptr<opencv_core_mat_handle> result_handle(
            new opencv_core_mat_handle(result));
        *out_mat = result_handle.release();
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_reciprocal_condition_number(
    const opencv_core_mat_handle *source,
    double *out_value) {
    clear_error();

    if (out_value != nullptr) {
        *out_value = 0.0;
    }

    if (out_value == nullptr) {
        return invalid_argument("out_value must not be null");
    }

    if (source == nullptr) {
        return invalid_argument("source Mat handle must not be null");
    }

    try {
        cv::Mat singular_values;
        cv::SVD::compute(source->value, singular_values, cv::SVD::NO_UV);

        // ABI safety: this function indexes W[0] and W[R-1] after
        // SVD::compute. OpenCV 4.10 _SVDcompute accepts a typed empty
        // CV_32F/CV_64F Mat and copies an empty W, so those accesses
        // would be out of bounds if R == 0.
        if (singular_values.rows < 1) {
            return OPENCV_CORE_OK;
        }

        const int rank = singular_values.rows;
        double sigma_max = 0.0;
        double sigma_min = 0.0;
        if (singular_values.type() == CV_32F) {
            sigma_max = static_cast<double>(singular_values.at<float>(0, 0));
            sigma_min =
                static_cast<double>(singular_values.at<float>(rank - 1, 0));
        } else {
            sigma_max = singular_values.at<double>(0, 0);
            sigma_min = singular_values.at<double>(rank - 1, 0);
        }

        if (sigma_max == 0.0) {
            return OPENCV_CORE_OK;
        }

        *out_value = sigma_min / sigma_max;
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_svd_solve_zero(
    const opencv_core_mat_handle *source,
    opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat != nullptr) {
        *out_mat = nullptr;
    }

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    if (source == nullptr) {
        return invalid_argument("source Mat handle must not be null");
    }

    // ABI safety: OpenCV 4.10 _SVDcompute forms its temporary SVD buffer from
    // unchecked size_t products and sums. solveZ's wide/FULL_UV path includes
    // urows * astep, which can wrap before AutoBuffer allocation and leave
    // internal Mat headers backed by undersized storage. elemSize() may
    // assert/throw for malformed or empty raw Mats in OpenCV Debug builds, so
    // the complete backend-safety check remains inside this exception boundary.
    try {
        if (!svd_solve_zero_workspace_fits_size_t(
                source->value.rows,
                source->value.cols,
                source->value.elemSize())) {
            return invalid_argument(
                "SVD solve-zero workspace size exceeds the host size_t range");
        }

        cv::Mat result;
        cv::SVD::solveZ(source->value, result);

        std::unique_ptr<opencv_core_mat_handle> result_handle(
            new opencv_core_mat_handle(result));
        *out_mat = result_handle.release();
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_transform(const opencv_core_mat_handle *source,
                          const opencv_core_mat_handle *coefficients,
                          opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat != nullptr) {
        *out_mat = nullptr;
    }

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    if (source == nullptr || coefficients == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        cv::Mat result;
        cv::transform(source->value, result, coefficients->value);

        std::unique_ptr<opencv_core_mat_handle> result_handle(
            new opencv_core_mat_handle(result));
        *out_mat = result_handle.release();
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_perspective_transform(
    const opencv_core_mat_handle *source,
    const opencv_core_mat_handle *transform_matrix,
    opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat != nullptr) {
        *out_mat = nullptr;
    }

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    if (source == nullptr || transform_matrix == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        cv::Mat result;
        cv::perspectiveTransform(source->value, result, transform_matrix->value);

        std::unique_ptr<opencv_core_mat_handle> result_handle(
            new opencv_core_mat_handle(result));
        *out_mat = result_handle.release();
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_dft(const opencv_core_mat_handle *source,
                    int32_t transform_kind,
                    opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat != nullptr) {
        *out_mat = nullptr;
    }

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    if (source == nullptr) {
        return invalid_argument("source Mat handle must not be null");
    }

    int flags = 0;
    switch (transform_kind) {
    case OPENCV_CORE_DFT_FORWARD_COMPLEX:
        if (source->value.channels() == 1) {
            flags = cv::DFT_COMPLEX_OUTPUT;
        }
        break;
    case OPENCV_CORE_DFT_INVERSE_COMPLEX:
        flags = cv::DFT_INVERSE | cv::DFT_SCALE;
        break;
    case OPENCV_CORE_DFT_INVERSE_REAL:
        flags = cv::DFT_INVERSE | cv::DFT_SCALE | cv::DFT_REAL_OUTPUT;
        break;
    case OPENCV_CORE_DFT_ROWS_FORWARD_COMPLEX:
        flags = cv::DFT_ROWS;
        if (source->value.channels() == 1) {
            flags |= cv::DFT_COMPLEX_OUTPUT;
        }
        break;
    case OPENCV_CORE_DFT_ROWS_INVERSE_COMPLEX:
        flags = cv::DFT_ROWS | cv::DFT_INVERSE | cv::DFT_SCALE;
        break;
    case OPENCV_CORE_DFT_ROWS_INVERSE_REAL:
        flags = cv::DFT_ROWS | cv::DFT_INVERSE | cv::DFT_SCALE |
                cv::DFT_REAL_OUTPUT;
        break;
    case OPENCV_CORE_DFT_FORWARD_PACKED:
        flags = 0;
        break;
    case OPENCV_CORE_DFT_INVERSE_PACKED:
        flags = cv::DFT_INVERSE | cv::DFT_SCALE | cv::DFT_REAL_OUTPUT;
        break;
    case OPENCV_CORE_DFT_ROWS_FORWARD_PACKED:
        flags = cv::DFT_ROWS;
        break;
    case OPENCV_CORE_DFT_ROWS_INVERSE_PACKED:
        flags = cv::DFT_ROWS | cv::DFT_INVERSE | cv::DFT_SCALE |
                cv::DFT_REAL_OUTPUT;
        break;
    default:
        return invalid_argument("transform_kind must be a known DFT kind");
    }

    const int depth = source->value.depth();
    if (depth == CV_32F || depth == CV_64F) {
        const int32_t rows = source->value.rows;
        const int32_t cols = source->value.cols;
        const int32_t complex_elem_size =
            depth == CV_32F ? static_cast<int32_t>(sizeof(float) * 2)
                            : static_cast<int32_t>(sizeof(double) * 2);
        // ABI safety: OpenCV 4.10 dxt.cpp performs DFT dimension,
        // count, and byte-size products in signed int, including
        // opt.n * count, width * height, len * rowCount,
        // opt.n * complex_elem_size, and len * elem_size.
        // Reject dimensions before those expressions can overflow.
        if (int32_product_exceeds_max(rows, cols) ||
            int32_product_exceeds_max(rows, complex_elem_size) ||
            int32_product_exceeds_max(cols, complex_elem_size)) {
            return invalid_argument(
                "DFT dimensions exceed OpenCV 4.10 signed-arithmetic "
                "safety limit");
        }
    }

    try {
        cv::Mat result;
        cv::dft(source->value, result, flags, 0);

        std::unique_ptr<opencv_core_mat_handle> result_handle(
            new opencv_core_mat_handle(result));
        *out_mat = result_handle.release();
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_dct(const opencv_core_mat_handle *source,
                    int32_t transform_kind,
                    opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat != nullptr) {
        *out_mat = nullptr;
    }

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    if (source == nullptr) {
        return invalid_argument("source Mat handle must not be null");
    }

    int flags = 0;
    switch (transform_kind) {
    case OPENCV_CORE_DCT_FORWARD:
        flags = 0;
        break;
    case OPENCV_CORE_DCT_INVERSE:
        flags = cv::DCT_INVERSE;
        break;
    case OPENCV_CORE_DCT_ROWS_FORWARD:
        flags = cv::DCT_ROWS;
        break;
    case OPENCV_CORE_DCT_ROWS_INVERSE:
        flags = cv::DCT_ROWS | cv::DCT_INVERSE;
        break;
    default:
        return invalid_argument("transform_kind must be a known DCT kind");
    }

    const int depth = source->value.depth();
    if (depth == CV_32F || depth == CV_64F) {
        const int32_t rows = source->value.rows;
        const int32_t cols = source->value.cols;
        const int32_t complex_elem_size =
            depth == CV_32F ? static_cast<int32_t>(sizeof(float) * 2)
                            : static_cast<int32_t>(sizeof(double) * 2);
        // ABI safety: OpenCV 4.10 dxt.cpp computes DCT work-buffer
        // sizes such as len * complex_elem_size in signed int.
        // Reject transformed dimensions before those expressions
        // can overflow.
        if (int32_product_exceeds_max(rows, complex_elem_size) ||
            int32_product_exceeds_max(cols, complex_elem_size)) {
            return invalid_argument(
                "DCT dimensions exceed OpenCV 4.10 signed-arithmetic "
                "safety limit");
        }
    }

    if (depth == CV_32F) {
        const size_t source_step = source->value.step[0];
        // ABI safety: OpenCV 4.10's Float32 IPP DCT path
        // (ippiDCTFwd_32f_C1R / ippiDCTInv_32f_C1R in
        // ippi_DCT_32f and DctIPPLoop_Invoker) narrows Mat row
        // steps from size_t to int before invoking IPP. A
        // non-contiguous Region can keep a parent stride larger
        // than INT_MAX even when rows and columns are small.
        // Compare size_t to size_t so the check itself cannot
        // narrow or overflow.
        if (source_step >
            static_cast<size_t>(std::numeric_limits<int>::max())) {
            return invalid_argument(
                "Float32 DCT source row step exceeds OpenCV 4.10 "
                "IPP int range");
        }
    }

    try {
        cv::Mat result;
        cv::dct(source->value, result, flags);

        std::unique_ptr<opencv_core_mat_handle> result_handle(
            new opencv_core_mat_handle(result));
        *out_mat = result_handle.release();
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_get_optimal_dft_size(int32_t minimum_size, int32_t *out_size) {
    clear_error();

    if (out_size != nullptr) {
        *out_size = 0;
    }

    if (out_size == nullptr) {
        return invalid_argument("out_size must not be null");
    }

    // ABI safety: a raw C caller can pass a nonpositive length that Ada
    // Positive cannot express. Reject before OpenCV's lookup, which
    // would return 1 for 0 and -1 for negatives.
    if (minimum_size <= 0) {
        return invalid_argument("minimum_size must be positive");
    }

    try {
        const int result =
            cv::getOptimalDFTSize(static_cast<int>(minimum_size));
        if (result < 0) {
            return invalid_argument(
                "requested DFT size is too large for OpenCV 4.10");
        }

        *out_size = static_cast<int32_t>(result);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_multiply_spectra(const opencv_core_mat_handle *left,
                                 const opencv_core_mat_handle *right,
                                 int32_t representation,
                                 int32_t kind,
                                 opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat != nullptr) {
        *out_mat = nullptr;
    }

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    if (left == nullptr || right == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    int flags = 0;
    switch (representation) {
    case OPENCV_CORE_SPECTRUM_REPRESENTATION_FULL_COMPLEX:
    case OPENCV_CORE_SPECTRUM_REPRESENTATION_PACKED_CCS:
        break;
    case OPENCV_CORE_SPECTRUM_REPRESENTATION_PACKED_CCS_ROWS:
        flags = cv::DFT_ROWS;
        break;
    default:
        return invalid_argument(
            "representation must be a known spectrum representation");
    }

    bool conjugate_right = false;
    switch (kind) {
    case OPENCV_CORE_SPECTRUM_PRODUCT_ORDINARY:
        conjugate_right = false;
        break;
    case OPENCV_CORE_SPECTRUM_PRODUCT_CONJUGATE_RIGHT:
        conjugate_right = true;
        break;
    default:
        return invalid_argument("kind must be a known spectrum product kind");
    }

    try {
        cv::Mat result;
        cv::mulSpectrums(
            left->value, right->value, result, flags, conjugate_right);

        std::unique_ptr<opencv_core_mat_handle> result_handle(
            new opencv_core_mat_handle(result));
        *out_mat = result_handle.release();
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_mean(const opencv_core_mat_handle *mat,
                     opencv_core_scalar *out_mean) {
    clear_error();

    if (out_mean == nullptr) {
        return invalid_argument("out_mean must not be null");
    }

    *out_mean = {0.0, 0.0, 0.0, 0.0};

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        *out_mean = from_opencv_scalar(cv::mean(mat->value));
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_mean_masked(const opencv_core_mat_handle *mat,
                            const opencv_core_mat_handle *mask,
                            opencv_core_scalar *out_mean) {
    clear_error();

    if (out_mean == nullptr) {
        return invalid_argument("out_mean must not be null");
    }

    *out_mean = {0.0, 0.0, 0.0, 0.0};

    if (mat == nullptr || mask == nullptr) {
        return invalid_argument("Mat and mask handles must not be null");
    }

    try {
        *out_mean = from_opencv_scalar(cv::mean(mat->value, mask->value));
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_mean_std_dev(const opencv_core_mat_handle *mat,
                             opencv_core_scalar *out_mean,
                             opencv_core_scalar *out_standard_deviation) {
    clear_error();

    if (out_mean == nullptr || out_standard_deviation == nullptr) {
        return invalid_argument("mean and standard deviation outputs must not be null");
    }

    *out_mean = {0.0, 0.0, 0.0, 0.0};
    *out_standard_deviation = {0.0, 0.0, 0.0, 0.0};

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        cv::Scalar mean;
        cv::Scalar standard_deviation;
        cv::meanStdDev(mat->value, mean, standard_deviation);
        *out_mean = from_opencv_scalar(mean);
        *out_standard_deviation = from_opencv_scalar(standard_deviation);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_mean_std_dev_masked(
    const opencv_core_mat_handle *mat, const opencv_core_mat_handle *mask,
    opencv_core_scalar *out_mean, opencv_core_scalar *out_standard_deviation) {
    clear_error();

    if (out_mean == nullptr || out_standard_deviation == nullptr) {
        return invalid_argument("mean and standard deviation outputs must not be null");
    }

    *out_mean = {0.0, 0.0, 0.0, 0.0};
    *out_standard_deviation = {0.0, 0.0, 0.0, 0.0};

    if (mat == nullptr || mask == nullptr) {
        return invalid_argument("Mat and mask handles must not be null");
    }

    try {
        cv::Scalar mean;
        cv::Scalar standard_deviation;
        cv::meanStdDev(mat->value, mean, standard_deviation, mask->value);
        *out_mean = from_opencv_scalar(mean);
        *out_standard_deviation = from_opencv_scalar(standard_deviation);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_norm(const opencv_core_mat_handle *mat, int32_t norm_kind,
                     double *out_norm) {
    clear_error();

    if (out_norm == nullptr) {
        return invalid_argument("norm output pointer must not be null");
    }

    *out_norm = 0.0;

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    int opencv_norm = 0;
    if (!to_opencv_norm(norm_kind, opencv_norm)) {
        return invalid_argument("norm kind is not supported");
    }

    try {
        *out_norm = cv::norm(source_for_norm(mat->value), opencv_norm);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_norm_masked(const opencv_core_mat_handle *mat,
                            const opencv_core_mat_handle *mask,
                            int32_t norm_kind, double *out_norm) {
    clear_error();

    if (out_norm == nullptr) {
        return invalid_argument("norm output pointer must not be null");
    }

    *out_norm = 0.0;

    if (mat == nullptr || mask == nullptr) {
        return invalid_argument("Mat and mask handles must not be null");
    }

    int opencv_norm = 0;
    if (!to_opencv_norm(norm_kind, opencv_norm)) {
        return invalid_argument("norm kind is not supported");
    }

    try {
        *out_norm = cv::norm(source_for_norm(mat->value), opencv_norm,
                             mask->value);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

namespace {

static void norm_storage_preflight(const cv::Mat& source, uint64_t scalar_limit) {
    // ABI safety: native iterator lengths and len*channels use signed int;
    // bounding the product also leaves headroom for block-loop increments.
    uint64_t count = source.dims == 0 ? 0 : 1;
    for (int axis = 0; axis < source.dims; ++axis) {
        const auto extent = static_cast<uint64_t>(source.size[axis]);
        if (extent != 0 && count > scalar_limit / extent)
            CV_Error(cv::Error::StsOutOfRange, "norm element count exceeds native bound");
        count *= extent;
    }
    if (count > scalar_limit / static_cast<uint64_t>(source.channels()))
        CV_Error(cv::Error::StsOutOfRange, "norm scalar count exceeds native bound");
    // ABI safety: IPP narrows row strides to int before accessing storage.
    for (int axis = 0; axis < source.dims; ++axis) {
        if (source.step[axis] > static_cast<size_t>(INT32_MAX))
            CV_Error(cv::Error::StsOutOfRange, "norm stride exceeds native int");
    }
}

static void norm_numeric_preflight(const cv::Mat& source, bool pairwise) {
    // ABI safety: historical Float16 kernels construct undersized conversion
    // buffers for multichannel data; pairwise Int32 subtracts before widening.
    // Unary Int32 semantic exclusion belongs only to Ada.
    if (source.depth() == CV_16F || (pairwise && source.depth() == CV_32S))
        CV_Error(cv::Error::StsUnsupportedFormat, "unsafe portable norm depth");
    norm_storage_preflight(source, INT32_MAX / 8);
}

static void norm_mask_preflight(const cv::Mat& source,
                         const opencv_core_mat_handle* mask) {
    if (mask == nullptr) return;
    // ABI safety: OpenCV 5 HAL dispatch precedes generic mask checks and may
    // read mask bytes using source extents, causing out-of-bounds access.
    if (mask->value.type() != CV_8UC1 ||
        mask->value.dims != source.dims || mask->value.size != source.size)
        CV_Error(cv::Error::StsBadArg, "unsafe norm mask storage");
    norm_storage_preflight(mask->value, INT32_MAX / 8);
}

static int numeric_norm_selector(int32_t kind) {
    switch (kind) {
    case 1: return cv::NORM_L1;
    case 2: return cv::NORM_L2;
    case 3: return cv::NORM_INF;
    case 4: return cv::NORM_L2SQR;
    default: return -1;
    }
}

static void norm_pair_preflight(const cv::Mat& left, const cv::Mat& right) {
    // ABI safety: the empty short circuit must not publish a successful zero
    // for incompatible headers; native type/shape rejection would be bypassed.
    if (left.type() != right.type() || left.dims != right.dims ||
        left.size != right.size)
        CV_Error(cv::Error::StsUnmatchedSizes, "norm inputs must match");
}

} // namespace

opencv_core_status opencv_core_mat_numeric_norm(
    const opencv_core_mat_handle* source, const opencv_core_mat_handle* mask,
    int32_t kind, double* out_norm) {
    clear_error();
    if (out_norm == nullptr) return invalid_argument("norm output must not be null");
    *out_norm = 0;
    if (source == nullptr) return invalid_argument("norm source must not be null");
    if (kind != 4) return invalid_argument("unary numeric norm selector must be 4");
    try {
        norm_numeric_preflight(source->value, false);
        norm_mask_preflight(source->value, mask);
        // ABI safety: do not pass null empty storage into vendor HAL kernels.
        if (source->value.empty()) return OPENCV_CORE_OK;
        const double result = mask == nullptr
            ? cv::norm(source->value, cv::NORM_L2SQR)
            : cv::norm(source->value, cv::NORM_L2SQR, mask->value);
        *out_norm = result;
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status opencv_core_mat_difference_norm(
    const opencv_core_mat_handle* left, const opencv_core_mat_handle* right,
    const opencv_core_mat_handle* mask, int32_t kind, int32_t relative,
    double* out_norm) {
    clear_error();
    if (out_norm == nullptr) return invalid_argument("norm output must not be null");
    *out_norm = 0;
    if (left == nullptr || right == nullptr)
        return invalid_argument("norm inputs must not be null");
    int native_kind = numeric_norm_selector(kind);
    if (native_kind < 0 || (relative != 0 && relative != 1) ||
        (relative == 1 && kind == 4))
        return invalid_argument("invalid numerical norm selector");
    if (relative == 1) native_kind |= cv::NORM_RELATIVE;
    try {
        norm_numeric_preflight(left->value, true);
        norm_numeric_preflight(right->value, true);
        norm_mask_preflight(left->value, mask);
        // ABI safety: avoid null storage in vendor HAL, after header checks.
        if (left->value.empty()) {
            norm_pair_preflight(left->value, right->value);
            return OPENCV_CORE_OK;
        }
        const double result = mask == nullptr
            ? cv::norm(left->value, right->value, native_kind)
            : cv::norm(left->value, right->value, native_kind, mask->value);
        *out_norm = result;
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status opencv_core_mat_binary_norm(
    const opencv_core_mat_handle* source, int32_t cell_bits, double* out_norm) {
    clear_error();
    if (out_norm == nullptr) return invalid_argument("norm output must not be null");
    *out_norm = 0;
    if (source == nullptr) return invalid_argument("norm source must not be null");
    if (cell_bits != 1 && cell_bits != 2)
        return invalid_argument("binary cell selector must be 1 or 2");
    try {
        norm_storage_preflight(source->value, INT32_MAX / (cell_bits == 1 ? 8 : 4));
        // ABI safety: empty success must not bypass the native binary type
        // assertion, and null storage must not reach a vendor HAL kernel.
        if (source->value.empty()) {
            CV_Assert(source->value.type() == CV_8UC1);
            return OPENCV_CORE_OK;
        }
        *out_norm = cv::norm(source->value,
            cell_bits == 1 ? cv::NORM_HAMMING : cv::NORM_HAMMING2);
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status opencv_core_mat_binary_difference_norm(
    const opencv_core_mat_handle* left, const opencv_core_mat_handle* right,
    int32_t cell_bits, double* out_norm) {
    clear_error();
    if (out_norm == nullptr) return invalid_argument("norm output must not be null");
    *out_norm = 0;
    if (left == nullptr || right == nullptr)
        return invalid_argument("norm inputs must not be null");
    if (cell_bits != 1 && cell_bits != 2)
        return invalid_argument("binary cell selector must be 1 or 2");
    try {
        const uint64_t limit = INT32_MAX / (cell_bits == 1 ? 8 : 4);
        norm_storage_preflight(left->value, limit);
        norm_storage_preflight(right->value, limit);
        // ABI safety: empty output correctness and vendor null-storage access.
        if (left->value.empty()) {
            norm_pair_preflight(left->value, right->value);
            CV_Assert(left->value.type() == CV_8UC1);
            return OPENCV_CORE_OK;
        }
        *out_norm = cv::norm(left->value, right->value,
            cell_bits == 1 ? cv::NORM_HAMMING : cv::NORM_HAMMING2);
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}

opencv_core_status
opencv_core_mat_psnr(const opencv_core_mat_handle *left,
                     const opencv_core_mat_handle *right, double peak_value,
                     double *out_psnr) {
    clear_error();

    if (out_psnr == nullptr) {
        return invalid_argument("PSNR output pointer must not be null");
    }

    *out_psnr = 0.0;

    if (left == nullptr || right == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        *out_psnr = cv::PSNR(left->value, right->value, peak_value);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_min_max_loc(const opencv_core_mat_handle *mat,
                            double *out_minimum, double *out_maximum,
                            int32_t *out_minimum_x, int32_t *out_minimum_y,
                            int32_t *out_maximum_x, int32_t *out_maximum_y) {
    clear_error();

    if (out_minimum == nullptr || out_maximum == nullptr ||
        out_minimum_x == nullptr || out_minimum_y == nullptr ||
        out_maximum_x == nullptr || out_maximum_y == nullptr) {
        return invalid_argument("Min/max output pointers must not be null");
    }

    *out_minimum = 0.0;
    *out_maximum = 0.0;
    *out_minimum_x = 0;
    *out_minimum_y = 0;
    *out_maximum_x = 0;
    *out_maximum_y = 0;

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        // ABI safety: OpenCV 4.10 minMaxLoc does not initialize the location
        // outputs for an empty Mat, so a raw C ABI caller would receive
        // uninitialized coordinates.
        if (mat->value.empty()) {
            return invalid_argument("Mat must not be empty");
        }

        double minimum = 0.0;
        double maximum = 0.0;
        cv::Point minimum_location;
        cv::Point maximum_location;
        cv::minMaxLoc(mat->value, &minimum, &maximum, &minimum_location,
                      &maximum_location);

        *out_minimum = minimum;
        *out_maximum = maximum;
        *out_minimum_x = static_cast<int32_t>(minimum_location.x);
        *out_minimum_y = static_cast<int32_t>(minimum_location.y);
        *out_maximum_x = static_cast<int32_t>(maximum_location.x);
        *out_maximum_y = static_cast<int32_t>(maximum_location.y);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_min_max_loc_masked(
    const opencv_core_mat_handle *mat, const opencv_core_mat_handle *mask,
    double *out_minimum, double *out_maximum, int32_t *out_minimum_x,
    int32_t *out_minimum_y, int32_t *out_maximum_x, int32_t *out_maximum_y) {
    clear_error();

    if (out_minimum == nullptr || out_maximum == nullptr ||
        out_minimum_x == nullptr || out_minimum_y == nullptr ||
        out_maximum_x == nullptr || out_maximum_y == nullptr) {
        return invalid_argument("Min/max output pointers must not be null");
    }

    *out_minimum = 0.0;
    *out_maximum = 0.0;
    *out_minimum_x = 0;
    *out_minimum_y = 0;
    *out_maximum_x = 0;
    *out_maximum_y = 0;

    if (mat == nullptr || mask == nullptr) {
        return invalid_argument("Mat and mask handles must not be null");
    }

    try {
        // ABI safety: OpenCV 4.10 minMaxLoc does not initialize the location
        // outputs for an empty Mat, so a raw C ABI caller would receive
        // uninitialized coordinates.
        if (mat->value.empty()) {
            return invalid_argument("Mat must not be empty");
        }

        double minimum = 0.0;
        double maximum = 0.0;
        cv::Point minimum_location;
        cv::Point maximum_location;
        cv::minMaxLoc(mat->value, &minimum, &maximum, &minimum_location,
                      &maximum_location, mask->value);

        *out_minimum = minimum;
        *out_maximum = maximum;
        *out_minimum_x = static_cast<int32_t>(minimum_location.x);
        *out_minimum_y = static_cast<int32_t>(minimum_location.y);
        *out_maximum_x = static_cast<int32_t>(maximum_location.x);
        *out_maximum_y = static_cast<int32_t>(maximum_location.y);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

namespace {

opencv_core_status dense_min_max_indices(
    const opencv_core_mat_handle *source, const opencv_core_mat_handle *mask,
    bool masked, double *minimum, double *maximum, int32_t *minimum_indices,
    int32_t *maximum_indices, int32_t capacity, int32_t *dimensions,
    uint8_t *has_minimum, uint8_t *has_maximum) {
    clear_error();
    if (minimum != nullptr) *minimum = 0.0;
    if (maximum != nullptr) *maximum = 0.0;
    if (dimensions != nullptr) *dimensions = 0;
    if (has_minimum != nullptr) *has_minimum = 0;
    if (has_maximum != nullptr) *has_maximum = 0;
    const bool safe_capacity = capacity > 0 && capacity <= maximum_mat_dimensions;
    if (safe_capacity) {
        if (minimum_indices != nullptr)
            std::fill_n(minimum_indices, capacity, int32_t{0});
        if (maximum_indices != nullptr)
            std::fill_n(maximum_indices, capacity, int32_t{0});
    }
    if (!safe_capacity || minimum == nullptr || maximum == nullptr ||
        minimum_indices == nullptr || maximum_indices == nullptr ||
        dimensions == nullptr || has_minimum == nullptr || has_maximum == nullptr) {
        return invalid_argument("invalid dense extrema outputs or capacity");
    }
    if (source == nullptr || (masked && mask == nullptr)) {
        return invalid_argument("null dense extrema input handle");
    }
    try {
        cv::Mat src = source->value;
        const cv::Mat native_mask = masked ? mask->value : cv::Mat();
        const int dims = src.dims;
        // ABI safety: ofs2idx writes dims native ints into our scratch arrays.
        if (dims < 0 || dims > maximum_mat_dimensions || dims > capacity) {
            return invalid_argument("dense extrema coordinate capacity too small");
        }

#if CV_VERSION_MAJOR == 4 && CV_VERSION_MINOR == 10
        // ABI compatibility: 4.10 minmax.cpp:1527,1529 remaps zero-based
        // flattened HAL indices through one-based ofs2idx without +1,
        // shifting coordinates and making flattened index zero undefined.
        // That path also ignores mask strides. Force the correct iterator/IPP
        // fallback using only this local header; caller metadata and shared
        // storage remain unchanged, with no clone or post-hoc index correction.
        if (dims > 2 && src.isContinuous()) {
            src.flags &= ~cv::Mat::CONTINUOUS_FLAG;
        }
#endif

        bool flattened_hal = false;
#if CV_VERSION_MAJOR > 4 || (CV_VERSION_MAJOR == 4 && CV_VERSION_MINOR >= 10)
        flattened_hal = dims > 2 && src.isContinuous();
#if CV_VERSION_MAJOR >= 5
        flattened_hal = flattened_hal &&
                        (native_mask.empty() || native_mask.isContinuous());
#endif
#endif
        // ABI safety: reachable flattened HAL paths (5.0 dispatch.cpp:327)
        // narrow total() to int; the 4.10 path has been bypassed above. Negative
        // or truncated widths can reach backend pointer arithmetic unchecked.
        if (flattened_hal && src.total() > static_cast<size_t>(INT_MAX)) {
            return invalid_argument("dense extrema HAL length exceeds native int");
        }
        // ABI safety: HAL is called before NAryMatIterator's shape assertion;
        // it receives only source dimensions and a raw mask pointer. A smaller
        // mask would be read out of bounds in 2-D or an eligible flattened N-D
        // path (5.0 dispatch); 4.10 N-D now relies on the iterator assertion.
        if (!native_mask.empty() &&
            (dims <= 2 || flattened_hal) && src.size != native_mask.size) {
            return invalid_argument("unsafe dense extrema HAL mask size");
        }

        // Inspect exactly the native iterator layout, not a speculative total
        // limit: planes are already bounded to INT_MAX by iterator::init.
        struct Iterator : cv::NAryMatIterator {
            Iterator(const cv::Mat **arrays, uchar **ptrs)
                : cv::NAryMatIterator(arrays, ptrs) {}
            int index_depth() const { return iterdepth; }
        };
        const cv::Mat *arrays[] = {&src, &native_mask, nullptr};
        uchar *ptrs[2] = {};
        Iterator it(arrays, ptrs);
        // ABI safety: matrix_iterator.cpp:160 on 4.1/4.10/5.0 uses
        // int _idx = (int)idx when iterdepth != 1. Truncation changes the
        // subsequent raw data pointer, potentially outside the logical view.
        if (it.index_depth() > 1 && it.nplanes > 0 &&
            it.nplanes - 1 > static_cast<size_t>(INT_MAX)) {
            return invalid_argument("dense extrema plane index exceeds native int");
        }
        // ABI safety: native minMaxIdx uses size_t startidx = 1 followed by
        // startidx += planeSize. Reserve its one-based sentinel offset.
        if (src.total() == std::numeric_limits<size_t>::max()) {
            return invalid_argument("dense extrema one-based offset overflow");
        }
        // ABI safety: 4.x ipp_minMaxIdx narrows row steps and N-D plane byte
        // lengths to int; 5.0 hal/ipp/src/minmax_ipp.cpp:210 narrows steps.
        // These checks apply only to depths the IPP location selector accepts.
        if (cv::ipp::useIPP() &&
            (src.depth() == CV_8U || src.depth() == CV_16U || src.depth() == CV_32F)) {
            if (dims <= 2 &&
                (src.step[0] > static_cast<size_t>(INT_MAX) ||
                 (!native_mask.empty() &&
                  native_mask.step[0] > static_cast<size_t>(INT_MAX)))) {
                return invalid_argument("dense extrema IPP step exceeds native int");
            }
#if CV_VERSION_MAJOR < 5
            if (dims > 2 && it.size > static_cast<size_t>(INT_MAX) / src.elemSize1()) {
                return invalid_argument("dense extrema IPP plane exceeds native int");
            }
#endif
        }

        int native_min[maximum_mat_dimensions], native_max[maximum_mat_dimensions];
        std::fill_n(native_min, maximum_mat_dimensions, -1);
        std::fill_n(native_max, maximum_mat_dimensions, -1);
        double native_minimum = 0.0, native_maximum = 0.0;
        cv::minMaxIdx(src, &native_minimum, &native_maximum, native_min,
                      native_max, native_mask);
        const bool found_min = dims > 0 && native_min[0] >= 0;
        const bool found_max = dims > 0 && native_max[0] >= 0;
        int32_t published_min[maximum_mat_dimensions] = {};
        int32_t published_max[maximum_mat_dimensions] = {};
        for (int axis = 0; axis < dims; ++axis) {
            // ABI safety: explicit native-int to fixed-width marshalling must
            // not truncate, including on platforms with wider native int.
            if ((found_min && (native_min[axis] < 0 ||
                               native_min[axis] > INT32_MAX)) ||
                (found_max && (native_max[axis] < 0 ||
                               native_max[axis] > INT32_MAX))) {
                return invalid_argument("dense extrema coordinate exceeds ABI width");
            }
            if (found_min) published_min[axis] = static_cast<int32_t>(native_min[axis]);
            if (found_max) published_max[axis] = static_cast<int32_t>(native_max[axis]);
        }
        std::copy_n(published_min, capacity, minimum_indices);
        std::copy_n(published_max, capacity, maximum_indices);
        *minimum = native_minimum;
        *maximum = native_maximum;
        *dimensions = static_cast<int32_t>(dims);
        *has_minimum = found_min ? 1 : 0;
        *has_maximum = found_max ? 1 : 0;
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

} // namespace

opencv_core_status opencv_core_mat_min_max_indices(
    const opencv_core_mat_handle *source, double *minimum, double *maximum,
    int32_t *minimum_indices, int32_t *maximum_indices, int32_t capacity,
    int32_t *dimensions, uint8_t *has_minimum, uint8_t *has_maximum) {
    return dense_min_max_indices(source, nullptr, false, minimum, maximum,
                                 minimum_indices, maximum_indices, capacity,
                                 dimensions, has_minimum, has_maximum);
}

opencv_core_status opencv_core_mat_min_max_indices_masked(
    const opencv_core_mat_handle *source, const opencv_core_mat_handle *mask,
    double *minimum, double *maximum, int32_t *minimum_indices,
    int32_t *maximum_indices, int32_t capacity, int32_t *dimensions,
    uint8_t *has_minimum, uint8_t *has_maximum) {
    return dense_min_max_indices(source, mask, true, minimum, maximum,
                                 minimum_indices, maximum_indices, capacity,
                                 dimensions, has_minimum, has_maximum);
}

opencv_core_status
opencv_core_mat_count_non_zero(const opencv_core_mat_handle *mat,
                               int64_t *out_count) {
    clear_error();

    if (out_count == nullptr) {
        return invalid_argument("out_count must not be null");
    }

    *out_count = 0;

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        *out_count = static_cast<int64_t>(cv::countNonZero(mat->value));
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_has_non_zero(const opencv_core_mat_handle *mat,
                               uint8_t *out_result) {
    clear_error();

    if (out_result == nullptr) {
        return invalid_argument("out_result must not be null");
    }

    *out_result = 0;

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
#if CV_VERSION_MAJOR > 4 || (CV_VERSION_MAJOR == 4 && CV_VERSION_MINOR >= 8)
        *out_result = cv::hasNonZero(mat->value) ? 1 : 0;
#else
        *out_result = cv::countNonZero(mat->value) != 0 ? 1 : 0;
#endif
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_find_non_zero(const opencv_core_mat_handle *mat,
                              opencv_core_point *out_points,
                              int64_t capacity, int64_t *out_count) {
    clear_error();

    if (out_count == nullptr) {
        return invalid_argument("out_count must not be null");
    }

    *out_count = 0;

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    if (capacity < 0) {
        return invalid_argument("capacity must not be negative");
    }

    try {
        std::vector<cv::Point> locations;
        cv::findNonZero(mat->value, locations);

        if (locations.size() > static_cast<size_t>(INT64_MAX)) {
            return invalid_argument("nonzero point count exceeds int64 range");
        }

        const int64_t count = static_cast<int64_t>(locations.size());
        if (count > capacity) {
            return invalid_argument("point buffer capacity is insufficient");
        }

        if (count > 0 && out_points == nullptr) {
            return invalid_argument("out_points must not be null for nonempty Mat");
        }

        for (int64_t index = 0; index < count; ++index) {
            out_points[index].x = static_cast<int32_t>(locations[index].x);
            out_points[index].y = static_cast<int32_t>(locations[index].y);
        }

        *out_count = count;
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_split(const opencv_core_mat_handle *source,
                      opencv_core_mat_handle **out_mats, int32_t count) {
    clear_error();

    if (source == nullptr) {
        return invalid_argument("source Mat handle must not be null");
    }

    if (count < 0) {
        return invalid_argument("output count must not be negative");
    }

    if (count > 0 && out_mats == nullptr) {
        return invalid_argument("out_mats must not be null for nonempty output");
    }

    for (int32_t index = 0; index < count; ++index) {
        out_mats[index] = nullptr;
    }

    std::vector<std::unique_ptr<opencv_core_mat_handle>> handles;
    try {
        // ABI safety: this function writes count output handles. An empty
        // source must not produce leftover or mismatched owned handles.
        if (source->value.empty()) {
            if (count != 0) {
                return invalid_argument("empty source requires zero output count");
            }
            return OPENCV_CORE_OK;
        }

        // ABI safety: count is the caller-owned output-handle length used
        // for writes below; it must match the number of Mats split produces.
        if (count != source->value.channels()) {
            return invalid_argument("output count must equal source channel count");
        }

        std::vector<cv::Mat> channels;
        cv::split(source->value, channels);
        if (channels.size() != static_cast<size_t>(count)) {
            return invalid_argument("split returned an unexpected channel count");
        }

        handles.reserve(channels.size());
        for (const cv::Mat &channel : channels) {
            handles.push_back(
                std::make_unique<opencv_core_mat_handle>(channel));
        }

        for (int32_t index = 0; index < count; ++index) {
            out_mats[index] = handles[static_cast<size_t>(index)].release();
        }
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_extract_channel(const opencv_core_mat_handle *source,
                                int32_t channel,
                                opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }
    *out_mat = nullptr;

    if (source == nullptr) {
        return invalid_argument("source Mat handle must not be null");
    }

    try {
        // OpenCV compatibility: OpenCV 5 extractChannel output creation can
        // construct a 0-D scalar destination for a default-constructed source
        // (dims == 0) rather than the expected empty matrix. After Ada channel
        // validation, a default-empty source produces an independently owned
        // empty result with the source depth and one channel. Typed 0x0 Mats
        // keep the native path.
        if (is_default_empty_mat(source->value)) {
            return make_empty_like(source->value, out_mat);
        }
#if CV_VERSION_MAJOR > 5 || (CV_VERSION_MAJOR == 5 && CV_VERSION_MINOR >= 1)
        // OpenCV compatibility: OpenCV 5.1 mixChannels rejects empty arrays,
        // so extractChannel fails on a typed 0x0 source. OpenCV 4.1-5.0
        // returned a 0x0 single-channel Mat of the source depth (native
        // probes, CORE-COMPAT-510-001). Reproduce that result for channel
        // indices OpenCV accepts; invalid indices still reach OpenCV.
        if (source->value.empty() && source->value.dims == 2 && channel >= 0 &&
            channel < source->value.channels()) {
            *out_mat = new opencv_core_mat_handle(
                cv::Mat(source->value.rows, source->value.cols,
                        CV_MAKETYPE(source->value.depth(), 1)));
            return OPENCV_CORE_OK;
        }
#endif

        cv::Mat extracted;
        cv::extractChannel(source->value, extracted, channel);
        *out_mat = new opencv_core_mat_handle(extracted);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_insert_channel(const opencv_core_mat_handle *source,
                               opencv_core_mat_handle *destination,
                               int32_t channel) {
    clear_error();

    if (source == nullptr || destination == nullptr) {
        return invalid_argument(
            "source and destination Mat handles must not be null");
    }

    try {
#if CV_VERSION_MAJOR > 5 || (CV_VERSION_MAJOR == 5 && CV_VERSION_MINOR >= 1)
        // OpenCV compatibility: OpenCV 5.1 mixChannels asserts that every
        // array is nonempty (channels.cpp), so insertChannel now rejects an
        // empty source. OpenCV 4.1-5.0 treated an empty source and empty
        // destination as a no-op, as the Ada contract documents. Preserve
        // that no-op only when both are empty and insertChannel's own
        // preconditions (sameSize, equal depth, one source channel, channel
        // in range) hold, so the bypass accepts exactly what OpenCV 4.1-5.0
        // accepted; everything else stays native. This mirrors native
        // preconditions for the bypass, not the public Ada policy, which
        // remains in Ada.
        if (source->value.empty() && destination->value.empty() &&
            cv::_InputArray(source->value).sameSize(destination->value) &&
            source->value.channels() == 1 &&
            source->value.depth() == destination->value.depth() &&
            channel >= 0 && channel < destination->value.channels()) {
            return OPENCV_CORE_OK;
        }
#endif
        cv::insertChannel(source->value, destination->value, channel);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_mix_channels(const opencv_core_mat_handle *const *sources,
                             int32_t source_count,
                             opencv_core_mat_handle *const *destinations,
                             int32_t destination_count,
                             const int32_t *from_to, int32_t pair_count) {
    clear_error();

    if (pair_count < 0 || source_count < 0 || destination_count < 0) {
        return invalid_argument("channel counts must not be negative");
    }
    if (pair_count == 0) {
        return OPENCV_CORE_OK;
    }
    if (sources == nullptr || destinations == nullptr || from_to == nullptr) {
        return invalid_argument("channel arrays must not be null for nonempty routes");
    }

    try {
        std::vector<cv::Mat> source_mats;
        std::vector<cv::Mat> destination_mats;
        source_mats.reserve(static_cast<size_t>(source_count));
        destination_mats.reserve(static_cast<size_t>(destination_count));
        for (int32_t index = 0; index < source_count; ++index) {
            if (sources[index] == nullptr) {
                return invalid_argument("source Mat handle must not be null");
            }
            source_mats.push_back(sources[index]->value);
        }
        for (int32_t index = 0; index < destination_count; ++index) {
            if (destinations[index] == nullptr) {
                return invalid_argument("destination Mat handle must not be null");
            }
            destination_mats.push_back(destinations[index]->value);
        }
        cv::mixChannels(source_mats.data(), source_mats.size(),
                        destination_mats.data(), destination_mats.size(),
                        from_to, static_cast<size_t>(pair_count));
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_merge(const opencv_core_mat_handle *const *sources,
                      int32_t count, opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }
    *out_mat = nullptr;

    if (count < 0) {
        return invalid_argument("input count must not be negative");
    }
    if (count > 0 && sources == nullptr) {
        return invalid_argument("sources must not be null for nonempty input");
    }

    try {
        std::vector<cv::Mat> inputs;
        inputs.reserve(static_cast<size_t>(count));
        int32_t total_channels = 0;
        for (int32_t index = 0; index < count; ++index) {
            if (sources[index] == nullptr) {
                return invalid_argument("source Mat handle must not be null");
            }
            const int32_t channels = sources[index]->value.channels();
            // ABI safety: OpenCV accumulates merged channel counts in signed
            // int before the CV_CN_MAX assertion. Reject a total that would
            // exceed INT_MAX before OpenCV performs the addition.
            if (channels >= 0 &&
                int32_sum_exceeds_max(total_channels, channels)) {
                return invalid_argument(
                    "merged channel count would exceed the signed 32-bit range");
            }
            if (channels >= 0) {
                total_channels += channels;
            }
            inputs.push_back(sources[index]->value);
        }

        cv::Mat merged;
        cv::merge(inputs, merged);
        *out_mat = new opencv_core_mat_handle(merged);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_check_range(const opencv_core_mat_handle *source,
                            uint8_t use_bounds, double minimum, double maximum,
                            uint8_t *out_valid, int32_t *out_x, int32_t *out_y) {
    clear_error();

    if (out_valid != nullptr) {
        *out_valid = UINT8_C(0);
    }
    if (out_x != nullptr) {
        *out_x = -1;
    }
    if (out_y != nullptr) {
        *out_y = -1;
    }

    if (out_valid == nullptr || out_x == nullptr || out_y == nullptr) {
        return invalid_argument("Check_Range output pointers must not be null");
    }

    if (source == nullptr) {
        return invalid_argument("source Mat handle must not be null");
    }

    if (use_bounds != 0 && use_bounds != 1) {
        return invalid_argument("use_bounds must be 0 or 1");
    }

    try {
        const double effective_minimum =
            use_bounds != 0 ? minimum : -std::numeric_limits<double>::max();
        const double effective_maximum =
            use_bounds != 0 ? maximum : std::numeric_limits<double>::max();

        cv::Point first_invalid(-1, -1);
        const bool valid =
            cv::checkRange(source->value, true, &first_invalid,
                           effective_minimum, effective_maximum);

        *out_valid = valid ? UINT8_C(1) : UINT8_C(0);
        if (valid) {
            *out_x = -1;
            *out_y = -1;
        } else {
            *out_x = static_cast<int32_t>(first_invalid.x);
            *out_y = static_cast<int32_t>(first_invalid.y);
        }
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_patch_nans(opencv_core_mat_handle *mat, double value) {
    clear_error();

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    try {
        cv::patchNaNs(mat->value, value);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_complete_symmetry(opencv_core_mat_handle *mat,
                                  uint8_t source_triangle) {
    clear_error();

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    if (source_triangle != 0 && source_triangle != 1) {
        return invalid_argument("source_triangle must be 0 or 1");
    }

    try {
        const bool lower_to_upper = source_triangle != 0;
        cv::completeSymm(mat->value, lower_to_upper);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_mat_set_identity(opencv_core_mat_handle *mat,
                             const opencv_core_scalar *value) {
    clear_error();

    if (mat == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    if (value == nullptr) {
        return invalid_argument("Scalar value must not be null");
    }

    try {
        // ABI safety: OpenCV 5 cv::setIdentity writes the main diagonal
        // through Mat::diag(), which asserts dims == 2. A default-constructed
        // cv::Mat() has dims == 0, so that path aborts instead of returning
        // an exception. The Ada contract treats default and typed empty Mats
        // as successful no-ops that preserve metadata. Returning here keeps
        // the abort off the ABI path without changing default Mat
        // construction.
        if (mat->value.empty()) {
            return OPENCV_CORE_OK;
        }

        cv::setIdentity(mat->value, to_opencv_scalar(*value));
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_file_storage_open(const char *filename, int32_t mode,
                              opencv_core_file_storage_handle **out_storage) {
    clear_error();

    if (out_storage != nullptr) {
        *out_storage = nullptr;
    }

    if (out_storage == nullptr) {
        return invalid_argument("out_storage must not be null");
    }

    if (filename == nullptr) {
        return invalid_argument("filename must not be null");
    }

    int opencv_mode = 0;
    if (!to_opencv_file_storage_mode(mode, opencv_mode)) {
        return invalid_argument("file storage mode is not supported");
    }

    try {
        auto storage = std::make_unique<opencv_core_file_storage_handle>();
        storage->memory_backed = false;
        storage->write_mode =
            opencv_mode == cv::FileStorage::WRITE;
        const bool opened = storage->value.open(filename, opencv_mode);
        if (!opened || !storage->value.isOpened()) {
            return invalid_argument("could not open file storage");
        }

        *out_storage = storage.release();
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

void opencv_core_file_storage_destroy(
    opencv_core_file_storage_handle *storage) {
    clear_error();

    try {
        delete storage;
    } catch (const cv::Exception &error) {
        set_error(error.what());
    } catch (const std::exception &error) {
        set_error(error.what());
    } catch (...) {
        set_error("Unknown C++ exception during FileStorage destruction");
    }
}

opencv_core_status
opencv_core_file_storage_write_mat(
    opencv_core_file_storage_handle *storage, const char *name,
    const opencv_core_mat_handle *value) {
    clear_error();

    if (storage == nullptr) {
        return invalid_argument("file storage handle must not be null");
    }

    if (name == nullptr) {
        return invalid_argument("node name must not be null");
    }

    if (value == nullptr) {
        return invalid_argument("Mat handle must not be null");
    }

    const opencv_core_status context_status =
        require_write_name_for_context(*storage, name);
    if (context_status != OPENCV_CORE_OK) {
        return context_status;
    }

    try {
        storage->value.write(name, value->value);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_file_storage_read_mat(
    const opencv_core_file_storage_handle *storage, const char *name,
    opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat != nullptr) {
        *out_mat = nullptr;
    }

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    if (storage == nullptr) {
        return invalid_argument("file storage handle must not be null");
    }

    if (name == nullptr) {
        return invalid_argument("node name must not be null");
    }

    try {
        cv::FileNode node;
        const opencv_core_status lookup_status =
            lookup_named_node(*storage, name, node);
        if (lookup_status != OPENCV_CORE_OK) {
            return lookup_status;
        }

        // FileNode::mat() calls read(*this, value, Mat()), which
        // Mat::create()s destination storage and copies parsed values
        // into it. The returned Mat does not alias FileStorage memory.
        const cv::Mat loaded = node.mat();
        auto result = std::make_unique<opencv_core_mat_handle>(loaded);
        *out_mat = result.release();
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_file_storage_write_int(
    opencv_core_file_storage_handle *storage, const char *name,
    int32_t value) {
    clear_error();

    if (storage == nullptr) {
        return invalid_argument("file storage handle must not be null");
    }

    if (name == nullptr) {
        return invalid_argument("node name must not be null");
    }

    // ABI safety: OpenCV 4.10 persistence formats integers through
    // fs::itoa(), which calls abs(int). abs(INT_MIN) is not
    // representable as int, so reject INT32_MIN before OpenCV sees it.
    if (value == std::numeric_limits<int32_t>::min()) {
        return invalid_argument(
            "integer value INT32_MIN cannot be written with OpenCV 4.10");
    }

    const opencv_core_status context_status =
        require_write_name_for_context(*storage, name);
    if (context_status != OPENCV_CORE_OK) {
        return context_status;
    }

    try {
        storage->value.write(name, static_cast<int>(value));
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_file_storage_read_int(
    const opencv_core_file_storage_handle *storage, const char *name,
    int32_t *out_value) {
    clear_error();

    if (out_value != nullptr) {
        *out_value = 0;
    }

    if (out_value == nullptr) {
        return invalid_argument("out_value must not be null");
    }

    if (storage == nullptr) {
        return invalid_argument("file storage handle must not be null");
    }

    if (name == nullptr) {
        return invalid_argument("node name must not be null");
    }

    try {
        cv::FileNode node;
        const opencv_core_status lookup_status =
            lookup_named_node(*storage, name, node);
        if (lookup_status != OPENCV_CORE_OK) {
            return lookup_status;
        }

        if (!node.isInt()) {
            return invalid_argument("named file node is not an integer");
        }

        *out_value = static_cast<int32_t>(static_cast<int>(node));
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_file_storage_write_double(
    opencv_core_file_storage_handle *storage, const char *name,
    double value) {
    clear_error();

    if (storage == nullptr) {
        return invalid_argument("file storage handle must not be null");
    }

    if (name == nullptr) {
        return invalid_argument("node name must not be null");
    }

    const opencv_core_status context_status =
        require_write_name_for_context(*storage, name);
    if (context_status != OPENCV_CORE_OK) {
        return context_status;
    }

    try {
        storage->value.write(name, value);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_file_storage_read_double(
    const opencv_core_file_storage_handle *storage, const char *name,
    double *out_value) {
    clear_error();

    if (out_value != nullptr) {
        *out_value = 0.0;
    }

    if (out_value == nullptr) {
        return invalid_argument("out_value must not be null");
    }

    if (storage == nullptr) {
        return invalid_argument("file storage handle must not be null");
    }

    if (name == nullptr) {
        return invalid_argument("node name must not be null");
    }

    try {
        cv::FileNode node;
        const opencv_core_status lookup_status =
            lookup_named_node(*storage, name, node);
        if (lookup_status != OPENCV_CORE_OK) {
            return lookup_status;
        }

        if (node.isReal()) {
            *out_value = node.real();
            return OPENCV_CORE_OK;
        }

        if (node.isInt()) {
            *out_value = static_cast<double>(static_cast<int>(node));
            return OPENCV_CORE_OK;
        }

        return invalid_argument("named file node is not a real or integer");
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_file_storage_write_string(
    opencv_core_file_storage_handle *storage, const char *name,
    const char *value) {
    clear_error();

    if (storage == nullptr) {
        return invalid_argument("file storage handle must not be null");
    }

    if (name == nullptr) {
        return invalid_argument("node name must not be null");
    }

    if (value == nullptr) {
        return invalid_argument("string value must not be null");
    }

    const opencv_core_status context_status =
        require_write_name_for_context(*storage, name);
    if (context_status != OPENCV_CORE_OK) {
        return context_status;
    }

    try {
        storage->value.write(name, cv::String(value));
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_file_storage_read_string(
    const opencv_core_file_storage_handle *storage, const char *name,
    char *buffer, uint64_t capacity, uint64_t *out_length) {
    clear_error();

    if (out_length != nullptr) {
        *out_length = 0;
    }

    if (out_length == nullptr) {
        return invalid_argument("out_length must not be null");
    }

    if (storage == nullptr) {
        return invalid_argument("file storage handle must not be null");
    }

    if (name == nullptr) {
        return invalid_argument("node name must not be null");
    }

    if (buffer == nullptr && capacity != 0) {
        return invalid_argument(
            "string buffer must not be null when capacity is nonzero");
    }

    try {
        cv::FileNode node;
        const opencv_core_status lookup_status =
            lookup_named_node(*storage, name, node);
        if (lookup_status != OPENCV_CORE_OK) {
            return lookup_status;
        }

        return copy_file_node_string(node, buffer, capacity, out_length);
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_file_storage_open_memory_write(
    int32_t format, opencv_core_file_storage_handle **out_storage) {
    clear_error();

    if (out_storage != nullptr) {
        *out_storage = nullptr;
    }

    if (out_storage == nullptr) {
        return invalid_argument("out_storage must not be null");
    }

    int opencv_format = 0;
    if (!to_opencv_file_storage_format(format, opencv_format)) {
        return invalid_argument("file storage format is not supported");
    }

    try {
        auto storage = std::make_unique<opencv_core_file_storage_handle>();
        const int flags =
            cv::FileStorage::WRITE | cv::FileStorage::MEMORY | opencv_format;
        const bool opened = storage->value.open(cv::String(), flags);
        if (!opened || !storage->value.isOpened()) {
            return invalid_argument("could not open memory file storage");
        }

        storage->memory_backed = true;
        storage->write_mode = true;
        *out_storage = storage.release();
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_file_storage_open_memory_read(
    const char *text, opencv_core_file_storage_handle **out_storage) {
    clear_error();

    if (out_storage != nullptr) {
        *out_storage = nullptr;
    }

    if (out_storage == nullptr) {
        return invalid_argument("out_storage must not be null");
    }

    if (text == nullptr) {
        return invalid_argument("memory text must not be null");
    }

    try {
        auto storage = std::make_unique<opencv_core_file_storage_handle>();
        // ABI/lifetime safety: OpenCV 4.10 memory-read retains
        // filename_or_buf as strbuf during parse. Copy first so the
        // Ada temporary C-string cannot dangle.
        storage->memory_source = text;
        const int flags = cv::FileStorage::READ | cv::FileStorage::MEMORY;
        const bool opened =
            storage->value.open(storage->memory_source, flags);
        if (!opened || !storage->value.isOpened()) {
            return invalid_argument("could not open memory file storage");
        }

        storage->memory_backed = true;
        storage->write_mode = false;
        *out_storage = storage.release();
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_file_storage_finish_memory_write(
    opencv_core_file_storage_handle *storage, char *buffer,
    uint64_t capacity, uint64_t *out_length) {
    clear_error();

    if (out_length != nullptr) {
        *out_length = 0;
    }

    if (out_length == nullptr) {
        return invalid_argument("out_length must not be null");
    }

    if (storage == nullptr) {
        return invalid_argument("file storage handle must not be null");
    }

    if (buffer == nullptr && capacity != 0) {
        return invalid_argument(
            "string buffer must not be null when capacity is nonzero");
    }

    if (!storage->memory_backed) {
        return invalid_argument(
            "finish memory write requires memory-backed file storage");
    }

    if (!storage->write_mode) {
        return invalid_argument(
            "finish memory write requires write-only file storage");
    }

    if (!storage->write_structure_stack.empty()) {
        return invalid_argument(
            "finish memory write requires all structures to be closed");
    }

    try {
        if (!storage->released_memory_text_ready) {
            if (!storage->value.isOpened()) {
                return invalid_argument(
                    "finish memory write requires open write storage");
            }

            // releaseAndGetString is one-shot: it closes FileStorage
            // while producing the serialized document. Cache the
            // result so later query/copy calls do not invoke it again.
            storage->released_memory_text =
                storage->value.releaseAndGetString();
            storage->released_memory_text_ready = true;
        }

        uint64_t length = 0;
        if (!size_to_abi(storage->released_memory_text.size(), length)) {
            return invalid_argument(
                "serialized memory text exceeds the ABI size range");
        }

        if (buffer == nullptr) {
            *out_length = length;
            return OPENCV_CORE_OK;
        }

        if (capacity < length) {
            return invalid_argument(
                "string buffer capacity is smaller than the serialized text");
        }

        if (!storage->released_memory_text.empty()) {
            std::memcpy(buffer, storage->released_memory_text.data(),
                        storage->released_memory_text.size());
        }

        *out_length = length;
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_file_storage_begin_structure(
    opencv_core_file_storage_handle *storage, const char *name, int32_t kind) {
    clear_error();

    if (storage == nullptr) {
        return invalid_argument("file storage handle must not be null");
    }

    if (name == nullptr) {
        return invalid_argument("node name must not be null");
    }

    opencv_core_file_storage_structure_kind decoded =
        opencv_core_file_storage_structure_kind::map;
    if (!to_file_storage_structure_kind(kind, decoded)) {
        return invalid_argument("file storage structure kind is not supported");
    }

    const opencv_core_status context_status =
        require_write_name_for_context(*storage, name);
    if (context_status != OPENCV_CORE_OK) {
        return context_status;
    }

    try {
        // Reserve first so a later push_back cannot allocate after
        // OpenCV has already entered the structure.
        storage->write_structure_stack.reserve(
            storage->write_structure_stack.size() + 1);
#if CV_VERSION_MAJOR > 4 || (CV_VERSION_MAJOR == 4 && CV_VERSION_MINOR >= 4)
        storage->value.startWriteStruct(name,
                                        to_opencv_file_node_flags(decoded));
#else
        // OpenCV < 4.4 requires an explicit typeName; 4.4 made it default
        // to String(). Passing an empty name matches that later default
        // and does not emit a typed structure.
        storage->value.startWriteStruct(name,
                                        to_opencv_file_node_flags(decoded),
                                        cv::String());
#endif
        storage->write_structure_stack.push_back(decoded);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_file_storage_end_structure(
    opencv_core_file_storage_handle *storage) {
    clear_error();

    if (storage == nullptr) {
        return invalid_argument("file storage handle must not be null");
    }

    if (storage->write_structure_stack.empty()) {
        return invalid_argument(
            "end structure is not valid at the file storage root");
    }

    try {
        storage->value.endWriteStruct();
        storage->write_structure_stack.pop_back();
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_file_storage_enter_named_structure(
    opencv_core_file_storage_handle *storage, const char *name, int32_t kind) {
    clear_error();

    if (storage == nullptr) {
        return invalid_argument("file storage handle must not be null");
    }

    if (name == nullptr) {
        return invalid_argument("node name must not be null");
    }

    opencv_core_file_storage_structure_kind decoded =
        opencv_core_file_storage_structure_kind::map;
    if (!to_file_storage_structure_kind(kind, decoded)) {
        return invalid_argument("file storage structure kind is not supported");
    }

    try {
        cv::FileNode node;
        const opencv_core_status lookup_status =
            lookup_named_node(*storage, name, node);
        if (lookup_status != OPENCV_CORE_OK) {
            return lookup_status;
        }

        const bool matches =
            decoded == opencv_core_file_storage_structure_kind::map
                ? node.isMap()
                : node.isSeq();
        if (!matches) {
            return invalid_argument(
                "named file node does not match the requested structure kind");
        }

        storage->read_context_stack.reserve(
            storage->read_context_stack.size() + 1);
        storage->read_context_stack.push_back(node);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_file_storage_enter_indexed_structure(
    opencv_core_file_storage_handle *storage, uint64_t index, int32_t kind) {

    clear_error();

    if (storage == nullptr) {
        return invalid_argument("file storage handle must not be null");
    }

    opencv_core_file_storage_structure_kind decoded =
        opencv_core_file_storage_structure_kind::map;
    if (!to_file_storage_structure_kind(kind, decoded)) {
        return invalid_argument("file storage structure kind is not supported");
    }

    try {
        cv::FileNode node;
        const opencv_core_status lookup_status =
            lookup_indexed_node(*storage, index, node);
        if (lookup_status != OPENCV_CORE_OK) {
            return lookup_status;
        }

        const bool matches =
            decoded == opencv_core_file_storage_structure_kind::map
                ? node.isMap()
                : node.isSeq();
        if (!matches) {
            return invalid_argument(
                "indexed file node does not match the requested structure "
                "kind");
        }

        storage->read_context_stack.reserve(
            storage->read_context_stack.size() + 1);
        storage->read_context_stack.push_back(node);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_file_storage_leave_structure(
    opencv_core_file_storage_handle *storage) {
    clear_error();

    if (storage == nullptr) {
        return invalid_argument("file storage handle must not be null");
    }

    if (storage->read_context_stack.empty()) {
        return invalid_argument(
            "leave structure is not valid at the file storage root");
    }

    try {
        storage->read_context_stack.pop_back();
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_file_storage_sequence_length(
    const opencv_core_file_storage_handle *storage, uint64_t *out_length) {
    clear_error();

    if (out_length != nullptr) {
        *out_length = 0;
    }

    if (out_length == nullptr) {
        return invalid_argument("out_length must not be null");
    }

    if (storage == nullptr) {
        return invalid_argument("file storage handle must not be null");
    }

    try {
        const cv::FileNode context = current_read_context(*storage);
        if (context.empty() || !context.isSeq()) {
            return invalid_argument(
                "sequence length requires a sequence read context");
        }

        uint64_t length = 0;
        if (!size_to_abi(context.size(), length)) {
            return invalid_argument(
                "sequence length exceeds the ABI size range");
        }

        *out_length = length;
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status opencv_core_file_storage_map_length(
    const opencv_core_file_storage_handle *storage, uint64_t *out_length) {
    clear_error();
    if (out_length != nullptr) {
        *out_length = 0;
    }
    if (out_length == nullptr || storage == nullptr) {
        return invalid_argument("map length requires storage and out_length");
    }
    try {
        const cv::FileNode context = current_map_context(*storage);
        if (!context.isMap()) {
            return invalid_argument("map length requires a mapping read context");
        }
        uint64_t length = 0;
        if (!size_to_abi(context.size(), length)) {
            return invalid_argument("map length exceeds the ABI size range");
        }
        *out_length = length;
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status opencv_core_file_storage_map_key_at(
    const opencv_core_file_storage_handle *storage, uint64_t index,
    char *buffer, uint64_t capacity, uint64_t *out_length) {
    clear_error();
    if (out_length != nullptr) {
        *out_length = 0;
    }
    if (out_length == nullptr || storage == nullptr ||
        (buffer == nullptr && capacity != 0)) {
        return invalid_argument("invalid map key arguments");
    }
    try {
        const cv::FileNode context = current_map_context(*storage);
        if (!context.isMap()) {
            return invalid_argument("map key requires a mapping read context");
        }
        const std::vector<cv::String> keys = context.keys();
        // ABI safety: indexing the shim-owned vector out of bounds is undefined.
        if (index >= keys.size()) {
            return invalid_argument("map key index is out of range");
        }
        return copy_std_string(keys[static_cast<std::size_t>(index)], buffer,
                               capacity, out_length);
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status opencv_core_file_storage_node_kind(
    const opencv_core_file_storage_handle *storage, const char *name,
    int32_t *out_kind) {
    clear_error();
    if (out_kind != nullptr) {
        *out_kind = OPENCV_CORE_FILE_NODE_KIND_INVALID;
    }
    if (out_kind == nullptr || storage == nullptr || name == nullptr) {
        return invalid_argument("node kind requires storage, name and out_kind");
    }
    try {
        cv::FileNode node;
        const opencv_core_status status = lookup_named_node(*storage, name, node);
        if (status != OPENCV_CORE_OK) {
            return status;
        }
        return classify_file_node(node, out_kind);
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status opencv_core_file_storage_node_kind_at(
    const opencv_core_file_storage_handle *storage, uint64_t index,
    int32_t *out_kind) {
    clear_error();
    if (out_kind != nullptr) {
        *out_kind = OPENCV_CORE_FILE_NODE_KIND_INVALID;
    }
    if (out_kind == nullptr || storage == nullptr) {
        return invalid_argument("node kind requires storage and out_kind");
    }
    try {
        cv::FileNode node;
        const opencv_core_status status =
            lookup_indexed_node(*storage, index, node);
        if (status != OPENCV_CORE_OK) {
            return status;
        }
        return classify_file_node(node, out_kind);
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_file_storage_read_mat_at(
    const opencv_core_file_storage_handle *storage, uint64_t index,
    opencv_core_mat_handle **out_mat) {
    clear_error();

    if (out_mat != nullptr) {
        *out_mat = nullptr;
    }

    if (out_mat == nullptr) {
        return invalid_argument("out_mat must not be null");
    }

    if (storage == nullptr) {
        return invalid_argument("file storage handle must not be null");
    }

    try {
        cv::FileNode node;
        const opencv_core_status lookup_status =
            lookup_indexed_node(*storage, index, node);
        if (lookup_status != OPENCV_CORE_OK) {
            return lookup_status;
        }

        const cv::Mat loaded = node.mat();
        auto result = std::make_unique<opencv_core_mat_handle>(loaded);
        *out_mat = result.release();
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_file_storage_read_int_at(
    const opencv_core_file_storage_handle *storage, uint64_t index,
    int32_t *out_value) {
    clear_error();

    if (out_value != nullptr) {
        *out_value = 0;
    }

    if (out_value == nullptr) {
        return invalid_argument("out_value must not be null");
    }

    if (storage == nullptr) {
        return invalid_argument("file storage handle must not be null");
    }

    try {
        cv::FileNode node;
        const opencv_core_status lookup_status =
            lookup_indexed_node(*storage, index, node);
        if (lookup_status != OPENCV_CORE_OK) {
            return lookup_status;
        }

        if (!node.isInt()) {
            return invalid_argument("indexed file node is not an integer");
        }

        *out_value = static_cast<int32_t>(static_cast<int>(node));
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_file_storage_read_double_at(
    const opencv_core_file_storage_handle *storage, uint64_t index,
    double *out_value) {
    clear_error();

    if (out_value != nullptr) {
        *out_value = 0.0;
    }

    if (out_value == nullptr) {
        return invalid_argument("out_value must not be null");
    }

    if (storage == nullptr) {
        return invalid_argument("file storage handle must not be null");
    }

    try {
        cv::FileNode node;
        const opencv_core_status lookup_status =
            lookup_indexed_node(*storage, index, node);
        if (lookup_status != OPENCV_CORE_OK) {
            return lookup_status;
        }

        if (node.isReal()) {
            *out_value = node.real();
            return OPENCV_CORE_OK;
        }

        if (node.isInt()) {
            *out_value = static_cast<double>(static_cast<int>(node));
            return OPENCV_CORE_OK;
        }

        return invalid_argument("indexed file node is not a real or integer");
    } catch (...) {
        return translate_current_exception();
    }
}

opencv_core_status
opencv_core_file_storage_read_string_at(
    const opencv_core_file_storage_handle *storage, uint64_t index,
    char *buffer, uint64_t capacity, uint64_t *out_length) {
    clear_error();

    if (out_length != nullptr) {
        *out_length = 0;
    }

    if (out_length == nullptr) {
        return invalid_argument("out_length must not be null");
    }

    if (storage == nullptr) {
        return invalid_argument("file storage handle must not be null");
    }

    if (buffer == nullptr && capacity != 0) {
        return invalid_argument(
            "string buffer must not be null when capacity is nonzero");
    }

    try {
        cv::FileNode node;
        const opencv_core_status lookup_status =
            lookup_indexed_node(*storage, index, node);
        if (lookup_status != OPENCV_CORE_OK) {
            return lookup_status;
        }

        return copy_file_node_string(node, buffer, capacity, out_length);
    } catch (...) {
        return translate_current_exception();
    }
}
} // extern "C"

namespace {
// Strict inequality reserves a byte for NUL without first adding to length.
// The explicit bound also permits focused small-limit arithmetic controls.
constexpr bool runtime_text_length_fits(uint64_t length, uint64_t limit) noexcept {
    return length < limit;
}

template <typename Provider>
opencv_core_status runtime_text(Provider provider, char *buffer,
                                uint64_t capacity, uint64_t *required,
                                uint64_t *written) noexcept {
    clear_error();
    if (required) *required = 0;
    if (written) *written = 0;
    if (!required || !written || required == written)
        return invalid_argument("runtime text requires distinct count outputs");
    constexpr uint64_t limit = std::min(
        static_cast<uint64_t>(std::numeric_limits<std::size_t>::max()),
        static_cast<uint64_t>(std::numeric_limits<std::ptrdiff_t>::max()));
    if ((!buffer && capacity != 0) || (buffer && capacity == 0) || capacity > limit)
        return invalid_argument("invalid runtime text buffer/capacity");
    try {
        const auto &text = provider();
        // ABI safety: reserve NUL and reject narrowing before memcpy/indexing.
        if (text.size() > std::numeric_limits<uint64_t>::max() ||
            !runtime_text_length_fits(static_cast<uint64_t>(text.size()), limit))
            return invalid_argument("runtime text length exceeds ABI capacity");
        const uint64_t length = static_cast<uint64_t>(text.size());
        *required = length;
        if (!buffer) return OPENCV_CORE_OK;
        if (capacity <= length)
            return invalid_argument("insufficient runtime text capacity (NUL required)");
        std::memcpy(buffer, text.data(), static_cast<std::size_t>(length));
        buffer[static_cast<std::size_t>(length)] = '\0';
        *written = length;
        return OPENCV_CORE_OK;
    } catch (...) { return translate_current_exception(); }
}
} // namespace

extern "C" {
opencv_core_status opencv_core_native_version_string(
    char *buffer, uint64_t capacity, uint64_t *required, uint64_t *written) {
    return runtime_text([] { return cv::getVersionString(); },
                        buffer, capacity, required, written);
}

opencv_core_status opencv_core_native_build_information(
    char *buffer, uint64_t capacity, uint64_t *required, uint64_t *written) {
    return runtime_text([]() -> const cv::String & { return cv::getBuildInformation(); },
                        buffer, capacity, required, written);
}
} // extern "C"


// ---------------------------------------------------------------------------
// Native quaternions (CORE-QUAT-001). Value structs only; no ownership.
// Public semantic policy (finite components, interpolation parameter range,
// rotation-matrix orthonormality) is owned by OpenCV.Core.Quaternions. The
// shim validates only null pointers and lets cv::Quat reject undefined
// inputs such as near-zero norms.
//
// cv::Quat first shipped in OpenCV 4.5.1 (absent from 4.5.0 and 4.1). The
// header is included here, beside its only user, so earlier shim lines keep
// their recorded Core API audit coordinates.
// ---------------------------------------------------------------------------
#if CV_VERSION_MAJOR > 4 ||                                                  \
    (CV_VERSION_MAJOR == 4 &&                                                \
     (CV_VERSION_MINOR > 5 ||                                                \
      (CV_VERSION_MINOR == 5 && CV_VERSION_REVISION >= 1)))
#define OPENCV_CORE_SHIM_HAS_QUATERNION 1
#include <opencv2/core/quaternion.hpp>
#else
#define OPENCV_CORE_SHIM_HAS_QUATERNION 0
#endif

namespace {

template <typename T> struct quaternion_abi;

template <> struct quaternion_abi<float> {
    using quat = opencv_core_float32_quaternion;
    using vec3 = opencv_core_float32_vec3;
    using matx = opencv_core_float32_matx33;
};

template <> struct quaternion_abi<double> {
    using quat = opencv_core_float64_quaternion;
    using vec3 = opencv_core_float64_vec3;
    using matx = opencv_core_float64_matx33;
};

#if OPENCV_CORE_SHIM_HAS_QUATERNION
// Range compatibility (CORE-QUAT-001-R1). Native cv::Quat forms plain sums of
// squares, so finite components overflow them (normalize() then yields zero
// and toRotMat3x3() the identity) or underflow them (norm() yields zero).
// Scaling by a power of two is exact, so the helpers below only move operands
// into range; native cv::Quat still performs all of the quaternion math.

// Binary exponent of the largest component magnitude; 0 when that magnitude
// is zero or not finite, which leaves the value untouched.
template <typename T> int quaternion_exponent(const cv::Quat<T> &value) {
    const T largest = std::max({std::abs(value.w), std::abs(value.x),
                                std::abs(value.y), std::abs(value.z)});
    return std::isfinite(largest) && largest > T(0) ? std::ilogb(largest) : 0;
}

// value * 2 ** exponent.
template <typename T>
cv::Quat<T> quaternion_scaled(const cv::Quat<T> &value, int exponent) {
    return cv::Quat<T>(
        std::ldexp(value.w, exponent), std::ldexp(value.x, exponent),
        std::ldexp(value.y, exponent), std::ldexp(value.z, exponent));
}

// Same direction with every magnitude below 2. Values already in that range
// are returned unchanged, never enlarged, so the native CV_QUAT_EPS rejection
// of small norms is unaffected.
template <typename T>
cv::Quat<T> quaternion_bounded(const cv::Quat<T> &value) {
    return quaternion_scaled(value, -std::max(0, quaternion_exponent(value)));
}

template <typename T> struct quaternion_ops {
    using Q = typename quaternion_abi<T>::quat;
    using V = typename quaternion_abi<T>::vec3;
    using M = typename quaternion_abi<T>::matx;

    static cv::Quat<T> in(const Q &value) {
        return cv::Quat<T>(value.w, value.x, value.y, value.z);
    }
    static cv::Vec<T, 3> in(const V &value) {
        return cv::Vec<T, 3>(value.component_0, value.component_1,
                             value.component_2);
    }
    static cv::Matx<T, 3, 3> in(const M &value) {
        cv::Matx<T, 3, 3> result;
        for (int index = 0; index < 9; ++index)
            result.val[index] = value.values[index];
        return result;
    }
    template <typename U> static Q out(const cv::Quat<U> &value) {
        Q result{};
        result.w = static_cast<T>(value.w);
        result.x = static_cast<T>(value.x);
        result.y = static_cast<T>(value.y);
        result.z = static_cast<T>(value.z);
        return result;
    }
    template <typename U> static V out(const cv::Vec<U, 3> &value) {
        V result{};
        result.component_0 = static_cast<T>(value[0]);
        result.component_1 = static_cast<T>(value[1]);
        result.component_2 = static_cast<T>(value[2]);
        return result;
    }
    static M out(const cv::Matx<T, 3, 3> &value) {
        M result{};
        for (int index = 0; index < 9; ++index)
            result.values[index] = value.val[index];
        return result;
    }

    static Q add(const Q &left, const Q &right) {
        return out(in(left) + in(right));
    }
    static Q subtract(const Q &left, const Q &right) {
        return out(in(left) - in(right));
    }
    static Q negate(const Q &value) { return out(-in(value)); }
    // cv::Quat::operator* is the Hamilton product left * right.
    static Q multiply(const Q &left, const Q &right) {
        return out(in(left) * in(right));
    }
    static Q conjugate(const Q &value) { return out(in(value).conjugate()); }
    static Q inverse(const Q &value) {
        // inverse(q) = 2 ** -k * inverse(q * 2 ** -k).
        const cv::Quat<T> operand = in(value);
        const int shift = std::max(0, quaternion_exponent(operand));
        return out(quaternion_scaled(
            quaternion_scaled(operand, -shift).inv(), -shift));
    }
    static Q normalize(const Q &value) {
        return out(quaternion_bounded(in(value)).normalize());
    }
    static T norm(const Q &value) {
        // norm() has no rejection threshold, so scale in both directions and
        // restore the magnitude; an unrepresentable norm becomes infinity.
        const cv::Quat<T> operand = in(value);
        const int exponent = quaternion_exponent(operand);
        return std::ldexp(quaternion_scaled(operand, -exponent).norm(),
                          exponent);
    }
    static T dot(const Q &left, const Q &right) {
        return in(left).dot(in(right));
    }
    static Q from_axis_angle(T angle, const V &axis) {
        // Only the direction of the axis matters.
        const cv::Vec<T, 3> vector = in(axis);
        const cv::Quat<T> direction = quaternion_bounded(
            cv::Quat<T>(T(0), vector[0], vector[1], vector[2]));
        return out(cv::Quat<T>::createFromAngleAxis(
            angle, cv::Vec<T, 3>(direction.x, direction.y, direction.z)));
    }
    static Q from_rotation_vector(const V &rotation) {
        const cv::Vec<T, 3> vector = in(rotation);
        const T magnitude = std::sqrt(vector.dot(vector));
        if (!std::isfinite(magnitude)) {
            // The sum of squares overflowed although the angle itself may be
            // representable. Take the angle from the rescaled native norm. An
            // unrepresentable angle gives a non-finite native result, which
            // the thick layer reports like every other one.
            const cv::Quat<T> pure(T(0), vector[0], vector[1], vector[2]);
            const int exponent = quaternion_exponent(pure);
            const cv::Quat<T> axis = quaternion_scaled(pure, -exponent);
            const T angle = std::ldexp(axis.norm(), exponent);
            return out(cv::Quat<T>::createFromAngleAxis(
                angle, cv::Vec<T, 3>(axis.x, axis.y, axis.z)));
        }
        // Test the components, not the magnitude: the sum of squares of a
        // tiny nonzero vector underflows to zero.
        const bool nonzero =
            vector[0] != T(0) || vector[1] != T(0) || vector[2] != T(0);
        if (nonzero && magnitude < cv::Quat<T>::CV_QUAT_EPS) {
            // Compatibility: createFromRvec() returns the exact identity
            // below CV_QUAT_EPS, discarding a real small rotation. The
            // native exponential of the pure half-angle quaternion is the
            // same rotation and keeps the first-order term.
            const T half(0.5);
            return out(cv::Quat<T>(T(0), vector[0] * half, vector[1] * half,
                                   vector[2] * half)
                           .exp());
        }
        return out(cv::Quat<T>::createFromRvec(vector));
    }
    static V to_rotation_vector(const Q &value) {
        // Compatibility: evaluated with cv::Quatd for both precisions.
        // Native toRotVec() divides by sin(angle / 2): it returns NaN for
        // the identity and, in float, for every rotation whose half-angle
        // cosine rounds to one.
        cv::Quatd unit = quaternion_bounded(cv::Quatd(value.w, value.x,
                                                      value.y, value.z))
                             .normalize();
        // q and -q are the same rotation; select w >= 0 so the angle is in
        // [0, pi] and the identity and its negation both map to zero.
        if (unit.w < 0.0) unit = -unit;
        const double vector_norm =
            std::sqrt(unit.x * unit.x + unit.y * unit.y + unit.z * unit.z);
        if (vector_norm < cv::Quatd::CV_QUAT_EPS) {
            // Native unit logarithm takes its first-order branch here.
            const cv::Quatd half = unit.log(cv::QUAT_ASSUME_UNIT);
            return out(cv::Vec3d(2.0 * half.x, 2.0 * half.y, 2.0 * half.z));
        }
        return out(unit.toRotVec(cv::QUAT_ASSUME_UNIT));
    }
    static Q from_rotation_matrix(const M &matrix) {
        cv::Quat<T> result = cv::Quat<T>::createFromRotMat(in(matrix));
        // Compatibility: createFromRotMat() returns the w <= 0
        // representative on its positive-trace branch (the identity matrix
        // yields -1). Publish the equivalent w >= 0 representative.
        if (result.w < T(0)) result = -result;
        return out(result);
    }
    static M to_rotation_matrix(const Q &value) {
        return out(quaternion_bounded(in(value)).toRotMat3x3());
    }
    static V rotate(const Q &value, const V &vector) {
        const cv::Vec<T, 3> result =
            quaternion_bounded(in(value)).toRotMat3x3() * in(vector);
        return out(result);
    }
    static Q slerp(const Q &start, const Q &finish, T t) {
        // Compatibility: OpenCV 4.5.1-4.7 Quat<T>::slerp converts through
        // Quatd, so it cannot be instantiated for float, and returns NaN for
        // exactly antipodal input; directChange also negates the start.
        // Evaluate with cv::Quatd and align finish to start beforehand.
        // Each endpoint is rescaled independently: slerp normalizes both, and
        // a positive scale keeps the sign of the dot product.
        const cv::Quatd first = quaternion_bounded(
            cv::Quatd(start.w, start.x, start.y, start.z));
        cv::Quatd second = quaternion_bounded(
            cv::Quatd(finish.w, finish.x, finish.y, finish.z));
        if (first.dot(second) < 0.0) second = -second;
        return out(cv::Quatd::slerp(first, second, static_cast<double>(t),
                                    cv::QUAT_ASSUME_NOT_UNIT, false));
    }
    static Q nlerp(const Q &start, const Q &finish, T t) {
        // Compatibility: native nlerp negates the start for a negative dot
        // product; align finish instead so the start keeps its sign.
        const cv::Quat<T> first = quaternion_bounded(in(start));
        cv::Quat<T> second = quaternion_bounded(in(finish));
        if (first.dot(second) < T(0)) second = -second;
        return out(cv::Quat<T>::nlerp(first, second, t));
    }
};
#else
opencv_core_status quaternion_unavailable() noexcept {
    set_error("Quaternion operations require OpenCV 4.5.1 or newer; the "
              "OpenCV headers used to build the shim do not provide cv::Quat");
    return OPENCV_CORE_ERROR_OPENCV;
}
#endif

// Operation is a generic lambda receiving quaternion_ops<T>; no cv::Quat
// name is instantiated when the headers lack quaternion support.
template <typename T, typename Out, typename Operation, typename... Inputs>
opencv_core_status quaternion_call(Out *out, Operation operation,
                                   const Inputs *...inputs) noexcept {
    clear_error();
    if (out == nullptr) return invalid_argument("out must not be null");
    *out = Out{};
    if (!((inputs != nullptr) && ...))
        return invalid_argument("quaternion operand must not be null");
#if OPENCV_CORE_SHIM_HAS_QUATERNION
    try {
        const Out result = operation(quaternion_ops<T>{});
        *out = result;
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
#else
    static_cast<void>(operation);
    return quaternion_unavailable();
#endif
}

} // namespace

// Each exported function forwards to quaternion_ops<T>::NAME through
// quaternion_call, which owns null checks, output initialization, the
// availability guard and exception translation.
#define OPENCV_CORE_QUAT_UNARY(T, prefix, name, In, Out)                     \
    opencv_core_status prefix##_##name(const In *value, Out *out) {           \
        return quaternion_call<T>(                                            \
            out, [&](auto ops) { return decltype(ops)::name(*value); },       \
            value);                                                           \
    }
#define OPENCV_CORE_QUAT_BINARY(T, prefix, name, Left, Right, Out)           \
    opencv_core_status prefix##_##name(const Left *left, const Right *right,  \
                                       Out *out) {                            \
        return quaternion_call<T>(                                            \
            out,                                                              \
            [&](auto ops) { return decltype(ops)::name(*left, *right); },     \
            left, right);                                                     \
    }
#define OPENCV_CORE_QUAT_INTERPOLATE(T, prefix, name)                        \
    opencv_core_status prefix##_##name(const quaternion_abi<T>::quat *start,  \
                                       const quaternion_abi<T>::quat *finish, \
                                       T t, quaternion_abi<T>::quat *out) {   \
        return quaternion_call<T>(                                            \
            out,                                                              \
            [&](auto ops) {                                                   \
                return decltype(ops)::name(*start, *finish, t);               \
            },                                                                \
            start, finish);                                                   \
    }
#define OPENCV_CORE_DEFINE_QUATERNION_API(T, p)                              \
    OPENCV_CORE_QUAT_BINARY(T, p, add, quaternion_abi<T>::quat,               \
                            quaternion_abi<T>::quat, quaternion_abi<T>::quat) \
    OPENCV_CORE_QUAT_BINARY(T, p, subtract, quaternion_abi<T>::quat,          \
                            quaternion_abi<T>::quat, quaternion_abi<T>::quat) \
    OPENCV_CORE_QUAT_UNARY(T, p, negate, quaternion_abi<T>::quat,             \
                           quaternion_abi<T>::quat)                           \
    OPENCV_CORE_QUAT_BINARY(T, p, multiply, quaternion_abi<T>::quat,          \
                            quaternion_abi<T>::quat, quaternion_abi<T>::quat) \
    OPENCV_CORE_QUAT_UNARY(T, p, conjugate, quaternion_abi<T>::quat,          \
                           quaternion_abi<T>::quat)                           \
    OPENCV_CORE_QUAT_UNARY(T, p, inverse, quaternion_abi<T>::quat,            \
                           quaternion_abi<T>::quat)                           \
    OPENCV_CORE_QUAT_UNARY(T, p, normalize, quaternion_abi<T>::quat,          \
                           quaternion_abi<T>::quat)                           \
    OPENCV_CORE_QUAT_UNARY(T, p, norm, quaternion_abi<T>::quat, T)            \
    OPENCV_CORE_QUAT_BINARY(T, p, dot, quaternion_abi<T>::quat,               \
                            quaternion_abi<T>::quat, T)                       \
    opencv_core_status p##_from_axis_angle(                                   \
        T angle, const quaternion_abi<T>::vec3 *axis,                         \
        quaternion_abi<T>::quat *out) {                                       \
        return quaternion_call<T>(                                            \
            out,                                                              \
            [&](auto ops) {                                                   \
                return decltype(ops)::from_axis_angle(angle, *axis);          \
            },                                                                \
            axis);                                                            \
    }                                                                         \
    OPENCV_CORE_QUAT_UNARY(T, p, from_rotation_vector,                        \
                           quaternion_abi<T>::vec3, quaternion_abi<T>::quat)  \
    OPENCV_CORE_QUAT_UNARY(T, p, to_rotation_vector, quaternion_abi<T>::quat, \
                           quaternion_abi<T>::vec3)                           \
    OPENCV_CORE_QUAT_UNARY(T, p, from_rotation_matrix,                        \
                           quaternion_abi<T>::matx, quaternion_abi<T>::quat)  \
    OPENCV_CORE_QUAT_UNARY(T, p, to_rotation_matrix, quaternion_abi<T>::quat, \
                           quaternion_abi<T>::matx)                           \
    OPENCV_CORE_QUAT_BINARY(T, p, rotate, quaternion_abi<T>::quat,            \
                            quaternion_abi<T>::vec3, quaternion_abi<T>::vec3) \
    OPENCV_CORE_QUAT_INTERPOLATE(T, p, slerp)                                 \
    OPENCV_CORE_QUAT_INTERPOLATE(T, p, nlerp)

extern "C" {
uint8_t opencv_core_quaternion_available(void) {
    return OPENCV_CORE_SHIM_HAS_QUATERNION ? 1u : 0u;
}

OPENCV_CORE_DEFINE_QUATERNION_API(float, opencv_core_float32_quaternion)
OPENCV_CORE_DEFINE_QUATERNION_API(double, opencv_core_float64_quaternion)
} // extern "C"

#undef OPENCV_CORE_DEFINE_QUATERNION_API
#undef OPENCV_CORE_QUAT_INTERPOLATE
#undef OPENCV_CORE_QUAT_BINARY
#undef OPENCV_CORE_QUAT_UNARY


// ---------------------------------------------------------------------------
// Native affine transformations (CORE-AFFINE-001). Value structs only; no
// ownership. Public semantic policy (finite components, affine last row,
// rotation orthonormality, singularity and tolerances) is owned by
// OpenCV.Core.Affine_Transforms. The shim validates only null pointers.
//
// cv::Affine3 is present on every supported release (4.1 through 5.1). The
// header is included here, beside its only user, so earlier shim lines keep
// their recorded Core API audit coordinates.
// ---------------------------------------------------------------------------
#include <opencv2/core/affine.hpp>

namespace {

template <typename T> struct affine_abi;

template <> struct affine_abi<float> {
    using matx44 = opencv_core_float32_matx44;
};

template <> struct affine_abi<double> {
    using matx44 = opencv_core_float64_matx44;
};

// Matrices cross the ABI row-major, matching cv::Matx::val.
template <typename T> struct affine_ops {
    using A = cv::Affine3<T>;
    using V = typename quaternion_abi<T>::vec3;
    using M3 = typename quaternion_abi<T>::matx;
    using M4 = typename affine_abi<T>::matx44;

    static cv::Vec<T, 3> in(const V &value) {
        return cv::Vec<T, 3>(value.component_0, value.component_1,
                             value.component_2);
    }
    static cv::Matx<T, 3, 3> in(const M3 &value) {
        cv::Matx<T, 3, 3> result;
        for (int index = 0; index < 9; ++index)
            result.val[index] = value.values[index];
        return result;
    }
    static A in(const M4 &value) {
        cv::Matx<T, 4, 4> matrix;
        for (int index = 0; index < 16; ++index)
            matrix.val[index] = value.values[index];
        return A(matrix);
    }
    static V out(const cv::Vec<T, 3> &value) {
        V result{};
        result.component_0 = value[0];
        result.component_1 = value[1];
        result.component_2 = value[2];
        return result;
    }
    static M3 out(const cv::Matx<T, 3, 3> &value) {
        M3 result{};
        for (int index = 0; index < 9; ++index)
            result.values[index] = value.val[index];
        return result;
    }
    static M4 out(const A &value) {
        M4 result{};
        for (int index = 0; index < 16; ++index)
            result.values[index] = value.matrix.val[index];
        return result;
    }

    static M4 identity() { return out(A::Identity()); }
    static M4 from_matrix(const M4 &matrix) { return out(in(matrix)); }
    static M4 from_linear(const M3 &linear, const V &translation) {
        return out(A(in(linear), in(translation)));
    }
    static M4 from_rotation_vector(const V &rotation, const V &translation) {
        return out(A(in(rotation), in(translation)));
    }
    static M3 linear(const M4 &value) { return out(in(value).linear()); }
    static V translation(const M4 &value) {
        return out(in(value).translation());
    }
    // cv::operator* on Affine3 is the matrix product left * right.
    static M4 multiply(const M4 &left, const M4 &right) {
        return out(in(left) * in(right));
    }
    // Power of two to remove so that every element stays at least a factor
    // of 16 below the largest finite value; 0 for all smaller magnitudes.
    static int range_shift(T largest) {
        constexpr int limit = std::numeric_limits<T>::max_exponent - 5;
        return largest > T(0) && std::isfinite(largest)
                   ? std::max(0, std::ilogb(largest) - limit)
                   : 0;
    }
    static M4 inverse(const M4 &value) {
        // Range compatibility (CORE-AFFINE-001-R1): native LU elimination
        // overflows near the largest finite value and then divides by
        // infinity, giving a finite but wrong inverse. The linear part and
        // the translation are rescaled independently by exact powers of two:
        // (s*L, u*t) has inverse (L^-1 / s, (u/s) * t_inverse).
        T linear_largest(0), offset_largest(0);
        for (int row = 0; row < 3; ++row) {
            for (int column = 0; column < 3; ++column)
                linear_largest = std::max(
                    linear_largest, std::abs(value.values[row * 4 + column]));
            offset_largest = std::max(offset_largest,
                                      std::abs(value.values[row * 4 + 3]));
        }
        const int linear_shift = range_shift(linear_largest);
        const int offset_shift = range_shift(offset_largest);
        M4 operand = value;
        for (int row = 0; row < 3; ++row) {
            for (int column = 0; column < 3; ++column)
                operand.values[row * 4 + column] = std::ldexp(
                    operand.values[row * 4 + column], -linear_shift);
            operand.values[row * 4 + 3] =
                std::ldexp(operand.values[row * 4 + 3], -offset_shift);
        }
        // Compatibility: the native default (DECOMP_SVD) returns a
        // non-affine pseudo-inverse for large translations. LU keeps the
        // last row exact and returns a zero matrix when it fails.
        M4 result = out(in(operand).inv(cv::DECOMP_LU));
        for (int row = 0; row < 3; ++row) {
            for (int column = 0; column < 3; ++column)
                result.values[row * 4 + column] = std::ldexp(
                    result.values[row * 4 + column], -linear_shift);
            result.values[row * 4 + 3] = std::ldexp(
                result.values[row * 4 + 3], offset_shift - linear_shift);
        }
        return result;
    }
    static V transform_point(const M4 &value, const V &point) {
        return out(in(value) * in(point));
    }
    static V transform_vector(const M4 &value, const V &vector) {
        return out(cv::Vec<T, 3>(in(value).linear() * in(vector)));
    }
    static M4 rotate_vector(const M4 &value, const V &rotation) {
        // Compatibility: native rotate(Vec3) evaluates the rotation through
        // cv::Affine3f, rounding double transforms to single precision.
        // Evaluate the same native operations in T.
        return out(in(value).rotate(A(in(rotation)).rotation()));
    }
    static M4 rotate_matrix(const M4 &value, const M3 &rotation) {
        return out(in(value).rotate(in(rotation)));
    }
    static M4 translate(const M4 &value, const V &offset) {
        return out(in(value).translate(in(offset)));
    }
};

template <typename Out, typename Operation, typename... Inputs>
opencv_core_status affine_call(Out *out, Operation operation,
                               const Inputs *...inputs) noexcept {
    clear_error();
    if (out == nullptr) return invalid_argument("out must not be null");
    *out = Out{};
    if (!((inputs != nullptr) && ...))
        return invalid_argument("affine operand must not be null");
    try {
        const Out result = operation(*inputs...);
        *out = result;
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
}

} // namespace


#define OPENCV_CORE_DEFINE_AFFINE3_API(T, p)                                  \
    opencv_core_status p##_identity(affine_abi<T>::matx44 *out) {             \
        return affine_call(out, &affine_ops<T>::identity);                    \
    }                                                                         \
    opencv_core_status p##_from_matrix(const affine_abi<T>::matx44 *matrix,   \
                                       affine_abi<T>::matx44 *out) {          \
        return affine_call(out, &affine_ops<T>::from_matrix, matrix);         \
    }                                                                         \
    opencv_core_status p##_from_linear(                                       \
        const quaternion_abi<T>::matx *linear,                                \
        const quaternion_abi<T>::vec3 *translation,                           \
        affine_abi<T>::matx44 *out) {                                         \
        return affine_call(out, &affine_ops<T>::from_linear, linear,          \
                           translation);                                      \
    }                                                                         \
    opencv_core_status p##_from_rotation_vector(                              \
        const quaternion_abi<T>::vec3 *rotation,                              \
        const quaternion_abi<T>::vec3 *translation,                           \
        affine_abi<T>::matx44 *out) {                                         \
        return affine_call(out, &affine_ops<T>::from_rotation_vector,         \
                           rotation, translation);                            \
    }                                                                         \
    opencv_core_status p##_linear(const affine_abi<T>::matx44 *value,         \
                                  quaternion_abi<T>::matx *out) {             \
        return affine_call(out, &affine_ops<T>::linear, value);               \
    }                                                                         \
    opencv_core_status p##_translation(const affine_abi<T>::matx44 *value,    \
                                       quaternion_abi<T>::vec3 *out) {        \
        return affine_call(out, &affine_ops<T>::translation, value);          \
    }                                                                         \
    opencv_core_status p##_multiply(const affine_abi<T>::matx44 *left,        \
                                    const affine_abi<T>::matx44 *right,       \
                                    affine_abi<T>::matx44 *out) {             \
        return affine_call(out, &affine_ops<T>::multiply, left, right);       \
    }                                                                         \
    opencv_core_status p##_inverse(const affine_abi<T>::matx44 *value,        \
                                   affine_abi<T>::matx44 *out) {              \
        return affine_call(out, &affine_ops<T>::inverse, value);              \
    }                                                                         \
    opencv_core_status p##_transform_point(                                   \
        const affine_abi<T>::matx44 *value,                                   \
        const quaternion_abi<T>::vec3 *point, quaternion_abi<T>::vec3 *out) { \
        return affine_call(out, &affine_ops<T>::transform_point, value,       \
                           point);                                            \
    }                                                                         \
    opencv_core_status p##_transform_vector(                                  \
        const affine_abi<T>::matx44 *value,                                   \
        const quaternion_abi<T>::vec3 *vector,                                \
        quaternion_abi<T>::vec3 *out) {                                       \
        return affine_call(out, &affine_ops<T>::transform_vector, value,      \
                           vector);                                           \
    }                                                                         \
    opencv_core_status p##_rotate_vector(                                     \
        const affine_abi<T>::matx44 *value,                                   \
        const quaternion_abi<T>::vec3 *rotation,                              \
        affine_abi<T>::matx44 *out) {                                         \
        return affine_call(out, &affine_ops<T>::rotate_vector, value,         \
                           rotation);                                         \
    }                                                                         \
    opencv_core_status p##_rotate_matrix(                                     \
        const affine_abi<T>::matx44 *value,                                   \
        const quaternion_abi<T>::matx *rotation,                              \
        affine_abi<T>::matx44 *out) {                                         \
        return affine_call(out, &affine_ops<T>::rotate_matrix, value,         \
                           rotation);                                         \
    }                                                                         \
    opencv_core_status p##_translate(const affine_abi<T>::matx44 *value,      \
                                     const quaternion_abi<T>::vec3 *offset,   \
                                     affine_abi<T>::matx44 *out) {            \
        return affine_call(out, &affine_ops<T>::translate, value, offset);    \
    }

extern "C" {
OPENCV_CORE_DEFINE_AFFINE3_API(float, opencv_core_float32_affine3)
OPENCV_CORE_DEFINE_AFFINE3_API(double, opencv_core_float64_affine3)

opencv_core_status opencv_core_affine3_linear_singular_values(
    const opencv_core_float64_matx33 *linear, opencv_core_float64_vec3 *out) {
    return affine_call(
        out,
        [](const opencv_core_float64_matx33 &value) {
            cv::Matx31d singular_values;
            cv::SVD::compute(affine_ops<double>::in(value), singular_values);
            opencv_core_float64_vec3 result{};
            result.component_0 = singular_values(0);
            result.component_1 = singular_values(1);
            result.component_2 = singular_values(2);
            return result;
        },
        linear);
}
} // extern "C"

#undef OPENCV_CORE_DEFINE_AFFINE3_API

#if OPENCV_CORE_SHIM_HAS_QUATERNION && __has_include(<opencv2/core/dualquaternion.hpp>)
#define OPENCV_CORE_SHIM_HAS_DUALQUAT 1
#include <opencv2/core/dualquaternion.hpp>
#else
#define OPENCV_CORE_SHIM_HAS_DUALQUAT 0
#endif

namespace {

template <typename T> struct dualquat_abi;
template <> struct dualquat_abi<float> { using type = opencv_core_float32_dualquat; };
template <> struct dualquat_abi<double> { using type = opencv_core_float64_dualquat; };

static_assert(sizeof(opencv_core_float32_dualquat) == 32 &&
              offsetof(opencv_core_float32_dualquat, dual) == 16 &&
              sizeof(opencv_core_float64_dualquat) == 64 &&
              offsetof(opencv_core_float64_dualquat, dual) == 32,
              "dual quaternion coefficient layout mismatch");

#if OPENCV_CORE_SHIM_HAS_DUALQUAT
template <typename T> struct dualquat_ops {
    using ABI = typename dualquat_abi<T>::type;
    using Q = quaternion_ops<T>;
    using D = cv::DualQuat<T>;

    static D in(const ABI &value) {
        return D::createFromQuat(Q::in(value.real), Q::in(value.dual));
    }
    static ABI out(const D &value) {
        return {Q::out(value.getRealPart()), Q::out(value.getDualPart())};
    }
    static D scaled_operation(int32_t op, const D &value) {
        // OpenCV computes the operation, with each part scaled independently
        // into native range to protect the squared norm and mixed products.
        const auto real = value.getRealPart();
        const auto dual = value.getDualPart();
        const int r = quaternion_exponent(real);
        const int d = quaternion_exponent(dual);
        const D bounded = D::createFromQuat(quaternion_scaled(real, -r),
                                           quaternion_scaled(dual, -d));
        if (op == OPENCV_CORE_DQ_NORM) {
            const D result = bounded.norm();
            return D::createFromQuat(quaternion_scaled(result.getRealPart(), r),
                                     quaternion_scaled(result.getDualPart(), d));
        }
        if (op == OPENCV_CORE_DQ_NORMALIZE) {
            const D result = bounded.normalize();
            return D::createFromQuat(result.getRealPart(),
                                     quaternion_scaled(result.getDualPart(), d - r));
        }
        const D result = bounded.inv();
        return D::createFromQuat(quaternion_scaled(result.getRealPart(), -r),
                                 quaternion_scaled(result.getDualPart(), d - 2 * r));
    }
    static ABI evaluate(int32_t op, const ABI &left, const ABI &right, T scalar) {
        const D l = in(left), r = in(right);
        switch (op) {
        case OPENCV_CORE_DQ_ADD: return out(l + r);
        case OPENCV_CORE_DQ_SUBTRACT: return out(l - r);
        case OPENCV_CORE_DQ_SCALE: return out(l * scalar);
        case OPENCV_CORE_DQ_DIVIDE: return out(l / scalar);
        case OPENCV_CORE_DQ_MULTIPLY: return out(l * r);
        case OPENCV_CORE_DQ_CONJUGATE: return out(l.conjugate());
        case OPENCV_CORE_DQ_NORM:
        case OPENCV_CORE_DQ_NORMALIZE:
        case OPENCV_CORE_DQ_INVERSE: return out(scaled_operation(op, l));
        case OPENCV_CORE_DQ_ENCODE:
            // Match createFromAngleAxisTrans, but halve first to avoid
            // overflowing the intermediate unhalved product.
            return out(D::createFromQuat(l.getRealPart(),
                                         (l.getDualPart() * T(0.5)) * l.getRealPart()));
        case OPENCV_CORE_DQ_SCLERP:
            return out(D::sclerp(l, r, scalar, false, cv::QUAT_ASSUME_UNIT));
        case OPENCV_CORE_DQ_BLEND:
            return out(D::dqblend(l, r, scalar, cv::QUAT_ASSUME_UNIT));
        default: throw std::invalid_argument("unknown dual quaternion operation");
        }
    }
    static typename quaternion_abi<T>::vec3 translation(const ABI &value) {
        const D q = in(value);
        const int d = quaternion_exponent(q.getDualPart());
        const D bounded = D::createFromQuat(q.getRealPart(),
                                            quaternion_scaled(q.getDualPart(), -d));
        const auto t = bounded.getTranslation(cv::QUAT_ASSUME_UNIT);
        return Q::out(cv::Vec<T, 3>(std::ldexp(t[0], d), std::ldexp(t[1], d),
                                    std::ldexp(t[2], d)));
    }
};
#endif

template <typename T, typename Out, typename Operation, typename... Inputs>
opencv_core_status dualquat_call(Out *out, Operation operation,
                                 const Inputs *...inputs) noexcept {
    clear_error();
    if (out == nullptr) return invalid_argument("out must not be null");
    *out = Out{};
    if (!((inputs != nullptr) && ...))
        return invalid_argument("dual quaternion operand must not be null");
#if OPENCV_CORE_SHIM_HAS_DUALQUAT
    try {
        *out = operation(dualquat_ops<T>{});
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_current_exception();
    }
#else
    static_cast<void>(operation);
    set_error("Dual quaternion operations require OpenCV headers with cv::DualQuat (4.5.2 or newer)");
    return OPENCV_CORE_ERROR_OPENCV;
#endif
}

} // namespace

extern "C" {
uint8_t opencv_core_dualquat_available(void) {
    return OPENCV_CORE_SHIM_HAS_DUALQUAT ? 1u : 0u;
}

#define OPENCV_CORE_DEFINE_DUALQUAT_API(T, p)                                 \
    opencv_core_status p##_evaluate(                                          \
        int32_t op, const dualquat_abi<T>::type *left,                         \
        const dualquat_abi<T>::type *right, T scalar,                          \
        dualquat_abi<T>::type *out) {                                         \
        return dualquat_call<T>(out, [&](auto ops) {                           \
            return ops.evaluate(op, *left, *right, scalar);                   \
        }, left, right);                                                     \
    }                                                                        \
    opencv_core_status p##_translation(                                       \
        const dualquat_abi<T>::type *value, quaternion_abi<T>::vec3 *out) {     \
        return dualquat_call<T>(out, [&](auto ops) {                           \
            return ops.translation(*value);                                  \
        }, value);                                                           \
    }
OPENCV_CORE_DEFINE_DUALQUAT_API(float, opencv_core_float32_dualquat)
OPENCV_CORE_DEFINE_DUALQUAT_API(double, opencv_core_float64_dualquat)
#undef OPENCV_CORE_DEFINE_DUALQUAT_API
} // extern "C"
