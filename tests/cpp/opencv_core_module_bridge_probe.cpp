#include "opencv_core_module_bridge.hpp"

#include <opencv2/core.hpp>

#include <exception>
#include <cstdint>
#include <cstdio>
#include <cmath>
#include <cstring>

#if defined(_WIN32)
#define OPENCV_CORE_MODULE_PROBE_EXPORT __declspec(dllexport)
#else
#define OPENCV_CORE_MODULE_PROBE_EXPORT
#endif

constexpr int32_t maximum_probe_dimensions = 32;

// Independent native oracle: no production runtime-text entry point or headers'
// CV_VERSION value participates in this byte-for-byte comparison.
extern "C" OPENCV_CORE_MODULE_PROBE_EXPORT int32_t opencv_core_runtime_text_matches(
    int32_t build, const char *text, uint64_t length) noexcept {
    try {
        const cv::String &native = build ? cv::getBuildInformation()
                                         : cv::getVersionString();
        return text && native.size() == length &&
            std::memcmp(text, native.data(), native.size()) == 0;
    } catch (...) { return -1; }
}

namespace {

opencv_core_status translate_exception() noexcept {
    try {
        throw;
    } catch (...) {
        return OPENCV_CORE_ERROR_INVALID_ARGUMENT;
    }
}

opencv_core_status read_sparse_node(const cv::SparseMat *mat, int32_t index_count,
                                     const int32_t *indices, int32_t extent_count,
                                     int32_t *out_extents, int32_t *out_depth,
                                     int32_t *out_channels, int32_t *out_nodes,
                                     int32_t *out_value) {
    if (mat == nullptr || indices == nullptr || out_extents == nullptr ||
        out_depth == nullptr || out_channels == nullptr || out_nodes == nullptr ||
        out_value == nullptr || index_count < 1 ||
        index_count > maximum_probe_dimensions || extent_count < index_count ||
        extent_count > maximum_probe_dimensions || mat->dims() != index_count ||
        mat->depth() != CV_32F || mat->channels() != 1) {
        return OPENCV_CORE_ERROR_INVALID_ARGUMENT;
    }
    for (int32_t axis = 0; axis < index_count; ++axis) {
        if (indices[axis] < 0 || indices[axis] >= mat->size(axis)) {
            return OPENCV_CORE_ERROR_INVALID_ARGUMENT;
        }
    }

    int native_indices[maximum_probe_dimensions];
    for (int32_t axis = 0; axis < index_count; ++axis) {
        native_indices[axis] = static_cast<int>(indices[axis]);
    }
    const float *stored = mat->find<float>(native_indices);
    for (int32_t axis = 0; axis < index_count; ++axis) {
        out_extents[axis] = mat->size(axis);
    }
    for (int32_t axis = index_count; axis < extent_count; ++axis) {
        out_extents[axis] = 0;
    }
    *out_depth = mat->depth();
    *out_channels = mat->channels();
    *out_nodes = static_cast<int32_t>(mat->nzcount());
    *out_value = stored == nullptr ? 0 : static_cast<int32_t>(*stored);
    return OPENCV_CORE_OK;
}

} // namespace

extern "C" {

// IEEE fixtures/classification use integer object representations so GNAT
// validity checks never have to transport a nonfinite typed-access result.
OPENCV_CORE_MODULE_PROBE_EXPORT uint64_t opencv_core_scalar_read_bits(
    const opencv_core_mat_handle* handle) {
    try {
        const cv::Mat* mat = nullptr;
        if (opencv_core_module_input_mat(handle, &mat) != OPENCV_CORE_OK ||
            !mat || mat->empty() || mat->channels() != 1)
            return UINT64_MAX;
        uint64_t bits = 0;
        if (mat->depth() == CV_64F) std::memcpy(&bits, mat->data, 8);
        else if (mat->depth() == CV_32F) std::memcpy(&bits, mat->data, 4);
        else return UINT64_MAX;
        return bits;
    } catch (...) { return UINT64_MAX; }
}

OPENCV_CORE_MODULE_PROBE_EXPORT int32_t opencv_core_scalar_write_bits(
    opencv_core_mat_handle* handle, uint64_t bits) {
    try {
        cv::Mat* mat = nullptr;
        if (opencv_core_module_output_mat(handle, &mat) != OPENCV_CORE_OK ||
            !mat || mat->empty() || mat->channels() != 1)
            return -1;
        if (mat->depth() == CV_64F) std::memcpy(mat->data, &bits, 8);
        else if (mat->depth() == CV_32F) {
            const uint32_t narrow = static_cast<uint32_t>(bits);
            std::memcpy(mat->data, &narrow, 4);
        } else return -1;
        return 0;
    } catch (...) { return -1; }
}

// Test-only independent oracle: deliberately calls native OpenCV, not shim
// arithmetic helpers. Keep the exact failing shape and coefficients visible.
OPENCV_CORE_MODULE_PROBE_EXPORT double opencv_core_scalar_numeric_reference(
    int depth, int channels, int operation, int channel, int row, int column,
    double actual, double destination, double intermediate, double oracle) {
    try {
        cv::Mat source(2, 257, CV_MAKETYPE(depth, channels), cv::Scalar::all(8));
        const cv::Scalar scalar(2, 4, 8, 16);
        cv::Mat result, wide;
        switch (operation) {
        case 0: cv::add(source, scalar, result, cv::noArray(), depth); break;
        case 1: cv::subtract(source, scalar, result, cv::noArray(), depth); break;
        case 2: cv::multiply(source, scalar, result, 1, depth); break;
        case 3: cv::divide(source, scalar, result, 1, depth); break;
        case 4: cv::subtract(scalar, source, result, cv::noArray(), depth); break;
        case 5: cv::divide(scalar, source, result, 1, depth); break;
        default: return NAN;
        }
        result.convertTo(wide, CV_64F);
        const double native = wide.ptr<double>(row)[column * channels + channel];
        if (std::abs(actual - oracle) >= .001 ||
            std::abs(actual - native) >= .001) {
#if defined(__aarch64__)
            const char* arch = "aarch64";
#elif defined(__x86_64__)
            const char* arch = "x86_64";
#else
            const char* arch = "other";
#endif
            uint64_t bits = 0;
            std::memcpy(&bits, &actual, sizeof(bits));
            std::printf("SCALAR NUMERIC OpenCV=%s arch=%s depth=%d C%d op=%d "
                        "channel=%d row=%d col=%d actual=%.17g "
                        "actual_float64_bits=%016llx expected=%.17g "
                        "mathematical=%.17g destination=%.17g native=%.17g\n",
                        CV_VERSION, arch, depth, channels, operation, channel,
                        row, column, actual, static_cast<unsigned long long>(bits),
                        oracle, intermediate, destination, native);
            std::fflush(stdout);
        }
        return native;
    } catch (...) {
        return NAN;
    }
}

// Independent direct-native oracle, using the supported borrowed module bridge.
OPENCV_CORE_MODULE_PROBE_EXPORT int32_t opencv_core_numerical_norm_reference(
    const opencv_core_mat_handle* left, const opencv_core_mat_handle* right,
    const opencv_core_mat_handle* mask, int32_t selector, int32_t relative,
    double* output) {
    if (output == nullptr) return 4;
    *output = 0;
    try {
        const cv::Mat *a = nullptr, *b = nullptr, *m = nullptr;
        if (opencv_core_module_input_mat(left, &a) != 0) return 4;
        if (right && opencv_core_module_input_mat(right, &b) != 0) return 4;
        if (mask && opencv_core_module_input_mat(mask, &m) != 0) return 4;
        if (selector < 0) { b = nullptr; selector = -selector; }
        int flag;
        switch (selector) {
        case 1: flag = cv::NORM_L1; break;
        case 2: flag = cv::NORM_L2; break;
        case 3: flag = cv::NORM_INF; break;
        case 4: flag = cv::NORM_L2SQR; break;
        case 5: flag = cv::NORM_HAMMING; break;
        case 6: flag = cv::NORM_HAMMING2; break;
        default: return 4;
        }
        if (relative) flag |= cv::NORM_RELATIVE;
        *output = b ? cv::norm(*a, *b, flag, m ? *m : cv::Mat())
                    : cv::norm(*a, flag, m ? *m : cv::Mat());
        return 0;
    } catch (...) { return 1; }
}

OPENCV_CORE_MODULE_PROBE_EXPORT int32_t opencv_core_norm_special(
    opencv_core_mat_handle* handle, int32_t special) {
    try {
        cv::Mat* mat = nullptr;
        if (opencv_core_module_output_mat(handle, &mat) != 0) return 4;
        const double value = special == 0 ? 0. : special == 1 ? 1e-300 :
                             special == 2 ? INFINITY : NAN;
        mat->setTo(value);
        return 0;
    } catch (...) { return 1; }
}

OPENCV_CORE_MODULE_PROBE_EXPORT int32_t opencv_core_norm_same(
    double actual, double expected) {
    return (std::isnan(actual) && std::isnan(expected)) || actual == expected ||
        (std::isfinite(actual) && std::isfinite(expected) &&
         std::abs(actual - expected) <= 1e-12 * std::max(1., std::abs(expected)));
}

OPENCV_CORE_MODULE_PROBE_EXPORT int32_t opencv_core_module_probe_version_major(
    void) {
    return CV_VERSION_MAJOR;
}

OPENCV_CORE_MODULE_PROBE_EXPORT int32_t opencv_core_module_probe_version_minor(
    void) {
    return CV_VERSION_MINOR;
}

OPENCV_CORE_MODULE_PROBE_EXPORT opencv_core_status opencv_core_module_probe_input(
    const opencv_core_mat_handle *handle, int32_t *out_rows,
    int32_t *out_columns, int32_t *out_depth, int32_t *out_value) {
    if (out_rows == nullptr || out_columns == nullptr || out_depth == nullptr ||
        out_value == nullptr) {
        return OPENCV_CORE_ERROR_INVALID_ARGUMENT;
    }
    *out_rows = 0;
    *out_columns = 0;
    *out_depth = 0;
    *out_value = 0;

    try {
        const cv::Mat *mat = nullptr;
        const opencv_core_status status =
            opencv_core_module_input_mat(handle, &mat);
        if (status != OPENCV_CORE_OK) {
            return status;
        }
        if (mat == nullptr || mat->rows < 1 || mat->cols < 1 ||
            mat->depth() != CV_8U || mat->channels() != 1) {
            return OPENCV_CORE_ERROR_INVALID_ARGUMENT;
        }
        *out_rows = mat->rows;
        *out_columns = mat->cols;
        *out_depth = mat->depth();
        *out_value = static_cast<int>(mat->at<uint8_t>(0, 0));
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_exception();
    }
}

OPENCV_CORE_MODULE_PROBE_EXPORT opencv_core_status opencv_core_module_probe_mutate(
    opencv_core_mat_handle *handle, uint8_t value) {
    try {
        cv::Mat *mat = nullptr;
        const opencv_core_status status =
            opencv_core_module_output_mat(handle, &mat);
        if (status != OPENCV_CORE_OK) {
            return status;
        }
        if (mat == nullptr || mat->rows < 1 || mat->cols < 1 ||
            mat->depth() != CV_8U || mat->channels() != 1) {
            return OPENCV_CORE_ERROR_INVALID_ARGUMENT;
        }
        mat->at<uint8_t>(0, 0) = value;
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_exception();
    }
}

OPENCV_CORE_MODULE_PROBE_EXPORT opencv_core_status opencv_core_module_probe_create(
    opencv_core_mat_handle *handle, int32_t rows, int32_t columns,
    uint8_t value) {
    try {
        cv::Mat *mat = nullptr;
        const opencv_core_status status =
            opencv_core_module_output_mat(handle, &mat);
        if (status != OPENCV_CORE_OK) {
            return status;
        }
        if (mat == nullptr || rows < 0 || columns < 0) {
            return OPENCV_CORE_ERROR_INVALID_ARGUMENT;
        }
        mat->create(rows, columns, CV_8UC1);
        mat->setTo(cv::Scalar(value));
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_exception();
    }
}

OPENCV_CORE_MODULE_PROBE_EXPORT opencv_core_status
opencv_core_module_probe_invalid_inputs(void) {
    const cv::Mat *input = nullptr;
    cv::Mat *output = nullptr;
    if (opencv_core_module_input_mat(nullptr, &input) == OPENCV_CORE_OK ||
        opencv_core_module_output_mat(nullptr, &output) == OPENCV_CORE_OK) {
        return OPENCV_CORE_ERROR_INVALID_ARGUMENT;
    }
    return OPENCV_CORE_OK;
}

OPENCV_CORE_MODULE_PROBE_EXPORT opencv_core_status
opencv_core_module_probe_sparse_input(
    const opencv_core_sparse_mat_handle *handle, int32_t index_count,
    const int32_t *indices, int32_t extent_capacity, int32_t *out_extents,
    int32_t *out_depth, int32_t *out_channels, int32_t *out_nodes,
    int32_t *out_value) {
    if (out_extents == nullptr || out_depth == nullptr ||
        out_channels == nullptr || out_nodes == nullptr ||
        out_value == nullptr || extent_capacity < 0 ||
        extent_capacity > maximum_probe_dimensions) {
        return OPENCV_CORE_ERROR_INVALID_ARGUMENT;
    }
    for (int32_t axis = 0; axis < extent_capacity; ++axis) {
        out_extents[axis] = 0;
    }
    *out_depth = 0;
    *out_channels = 0;
    *out_nodes = 0;
    *out_value = 0;

    try {
        const cv::SparseMat *mat = nullptr;
        const opencv_core_status status =
            opencv_core_module_input_sparse_mat(handle, &mat);
        if (status != OPENCV_CORE_OK) {
            return status;
        }
        return read_sparse_node(mat, index_count, indices, extent_capacity,
                                 out_extents, out_depth, out_channels, out_nodes,
                                 out_value);
    } catch (...) {
        return translate_exception();
    }
}

OPENCV_CORE_MODULE_PROBE_EXPORT opencv_core_status
opencv_core_module_probe_sparse_inputs(
    const opencv_core_sparse_mat_handle *left,
    const opencv_core_sparse_mat_handle *right, int32_t index_count,
    const int32_t *left_indices, const int32_t *right_indices,
    int32_t extent_capacity, int32_t *out_left_extents,
    int32_t *out_right_extents, int32_t *out_left_nodes, int32_t *out_right_nodes,
    int32_t *out_left_depth, int32_t *out_right_depth, int32_t *out_left_channels,
    int32_t *out_right_channels, int32_t *out_left_value, int32_t *out_right_value) {
    if (out_left_extents == nullptr || out_right_extents == nullptr ||
        out_left_nodes == nullptr || out_right_nodes == nullptr ||
        out_left_depth == nullptr || out_right_depth == nullptr ||
        out_left_channels == nullptr || out_right_channels == nullptr ||
        out_left_value == nullptr || out_right_value == nullptr ||
        left == right || extent_capacity < 0 ||
        extent_capacity > maximum_probe_dimensions) {
        return OPENCV_CORE_ERROR_INVALID_ARGUMENT;
    }
    for (int32_t axis = 0; axis < extent_capacity; ++axis) {
        out_left_extents[axis] = 0;
        out_right_extents[axis] = 0;
    }
    *out_left_nodes = 0;
    *out_right_nodes = 0;
    *out_left_depth = 0;
    *out_right_depth = 0;
    *out_left_channels = 0;
    *out_right_channels = 0;
    *out_left_value = 0;
    *out_right_value = 0;

    try {
        const cv::SparseMat *left_mat = nullptr;
        const cv::SparseMat *right_mat = nullptr;
        const opencv_core_status left_status =
            opencv_core_module_input_sparse_mat(left, &left_mat);
        if (left_status != OPENCV_CORE_OK) {
            return left_status;
        }
        const opencv_core_status right_status =
            opencv_core_module_input_sparse_mat(right, &right_mat);
        if (right_status != OPENCV_CORE_OK) {
            return right_status;
        }
        if (left_mat == nullptr || right_mat == nullptr || left_mat == right_mat) {
            return OPENCV_CORE_ERROR_INVALID_ARGUMENT;
        }
        int32_t left_depth = 0;
        int32_t right_depth = 0;
        int32_t left_channels = 0;
        int32_t right_channels = 0;
        const opencv_core_status observed_left = read_sparse_node(
            left_mat, index_count, left_indices, extent_capacity, out_left_extents,
            &left_depth, &left_channels, out_left_nodes, out_left_value);
        if (observed_left != OPENCV_CORE_OK) {
            return observed_left;
        }
        const opencv_core_status observed_right = read_sparse_node(
            right_mat, index_count, right_indices, extent_capacity,
            out_right_extents, &right_depth, &right_channels, out_right_nodes,
            out_right_value);
        if (observed_right != OPENCV_CORE_OK) {
            return observed_right;
        }
        *out_left_depth = left_depth;
        *out_right_depth = right_depth;
        *out_left_channels = left_channels;
        *out_right_channels = right_channels;
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_exception();
    }
}

OPENCV_CORE_MODULE_PROBE_EXPORT opencv_core_status
opencv_core_module_probe_sparse_mutate(opencv_core_sparse_mat_handle *handle,
                                        float value) {
    try {
        cv::SparseMat *mat = nullptr;
        const opencv_core_status status =
            opencv_core_module_output_sparse_mat(handle, &mat);
        if (status != OPENCV_CORE_OK) {
            return status;
        }
        if (mat == nullptr || mat->dims() != 2 || mat->depth() != CV_32F ||
            mat->channels() != 1) {
            return OPENCV_CORE_ERROR_INVALID_ARGUMENT;
        }
        const int indices[2] = {0, 1};
        mat->ref<float>(indices) = value;
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_exception();
    }
}

OPENCV_CORE_MODULE_PROBE_EXPORT opencv_core_status
opencv_core_module_probe_sparse_create(opencv_core_sparse_mat_handle *handle,
                                        int32_t extent_0, int32_t extent_1,
                                        float value) {
    try {
        cv::SparseMat *mat = nullptr;
        const opencv_core_status status =
            opencv_core_module_output_sparse_mat(handle, &mat);
        if (status != OPENCV_CORE_OK) {
            return status;
        }
        if (mat == nullptr || extent_0 < 1 || extent_1 < 1) {
            return OPENCV_CORE_ERROR_INVALID_ARGUMENT;
        }
        const int sizes[2] = {extent_0, extent_1};
        mat->create(2, sizes, CV_32FC1);
        const int indices[2] = {0, 1};
        mat->ref<float>(indices) = value;
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_exception();
    }
}

OPENCV_CORE_MODULE_PROBE_EXPORT opencv_core_status
opencv_core_module_probe_sparse_invalid_inputs(void) {
    const cv::SparseMat *input = nullptr;
    cv::SparseMat *output = nullptr;
    const cv::SparseMat *typed_input = nullptr;
    cv::SparseMat *typed_output = nullptr;
    if (opencv_core_module_input_sparse_mat(nullptr, &input) ==
            OPENCV_CORE_OK ||
        opencv_core_module_output_sparse_mat(nullptr, &output) ==
            OPENCV_CORE_OK ||
        opencv_core_module_input_sparse_mat(nullptr, nullptr) ==
            OPENCV_CORE_OK ||
        opencv_core_module_output_sparse_mat(nullptr, nullptr) ==
            OPENCV_CORE_OK) {
        return OPENCV_CORE_ERROR_INVALID_ARGUMENT;
    }

    opencv_core_sparse_mat_handle *const allocated =
        reinterpret_cast<opencv_core_sparse_mat_handle *>(
            static_cast<uintptr_t>(1));
    if (opencv_core_module_input_sparse_mat(allocated, nullptr) ==
            OPENCV_CORE_OK ||
        opencv_core_module_output_sparse_mat(allocated, nullptr) ==
            OPENCV_CORE_OK) {
        return OPENCV_CORE_ERROR_INVALID_ARGUMENT;
    }
    if (opencv_core_module_input_sparse_mat(nullptr, &typed_input) !=
            OPENCV_CORE_ERROR_INVALID_ARGUMENT ||
        opencv_core_module_output_sparse_mat(nullptr, &typed_output) !=
            OPENCV_CORE_ERROR_INVALID_ARGUMENT ||
        typed_input != nullptr || typed_output != nullptr) {
        return OPENCV_CORE_ERROR_INVALID_ARGUMENT;
    }
    return OPENCV_CORE_OK;
}

struct umat_observation {
    int32_t dims, rows, cols, depth, channels, continuous, submatrix;
    int32_t extents[32];
    double sum;
};

OPENCV_CORE_MODULE_PROBE_EXPORT opencv_core_status
opencv_core_module_probe_umat_input(const opencv_core_umat_handle *handle,
                                    umat_observation *observation) {
    if (observation == nullptr) {
        return OPENCV_CORE_ERROR_INVALID_ARGUMENT;
    }
    *observation = {};
    try {
        const cv::UMat *umat = nullptr;
        const auto status = opencv_core_module_input_umat(handle, &umat);
        if (status != OPENCV_CORE_OK) {
            return status;
        }
        if (umat->dims > maximum_probe_dimensions) {
            return OPENCV_CORE_ERROR_INVALID_ARGUMENT;
        }
        observation->dims = umat->dims;
        observation->rows = umat->rows;
        observation->cols = umat->cols;
        observation->depth = umat->depth();
        observation->channels = umat->channels();
        observation->continuous = umat->isContinuous();
        observation->submatrix = umat->isSubmatrix();
        for (int axis = 0; axis < umat->dims; ++axis) {
            observation->extents[axis] = umat->size[axis];
        }
        observation->sum = umat->empty() ? 0.0 : cv::sum(*umat)[0];
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_exception();
    }
}

OPENCV_CORE_MODULE_PROBE_EXPORT opencv_core_status
opencv_core_module_probe_umat_pair(const opencv_core_umat_handle *left,
                                   const opencv_core_umat_handle *right,
                                   umat_observation *left_observation,
                                   umat_observation *right_observation) {
    try {
        const cv::UMat *a = nullptr;
        const cv::UMat *b = nullptr;
        auto status = opencv_core_module_input_umat(left, &a);
        if (status != OPENCV_CORE_OK) return status;
        status = opencv_core_module_input_umat(right, &b);
        if (status != OPENCV_CORE_OK) return status;
        if (a == nullptr || b == nullptr || a == b) {
            return OPENCV_CORE_ERROR_INVALID_ARGUMENT;
        }
        status = opencv_core_module_probe_umat_input(left, left_observation);
        if (status != OPENCV_CORE_OK) return status;
        return opencv_core_module_probe_umat_input(right, right_observation);
    } catch (...) {
        return translate_exception();
    }
}

OPENCV_CORE_MODULE_PROBE_EXPORT opencv_core_status
opencv_core_module_probe_umat_mutate(opencv_core_umat_handle *handle,
                                     double value) {
    try {
        cv::UMat *umat = nullptr;
        const auto status = opencv_core_module_output_umat(handle, &umat);
        if (status != OPENCV_CORE_OK) return status;
        umat->setTo(cv::Scalar::all(value));
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_exception();
    }
}

OPENCV_CORE_MODULE_PROBE_EXPORT opencv_core_status
opencv_core_module_probe_umat_create(opencv_core_umat_handle *handle) {
    try {
        cv::UMat *umat = nullptr;
        const auto status = opencv_core_module_output_umat(handle, &umat);
        if (status != OPENCV_CORE_OK) return status;
        umat->create(3, 4, CV_32FC3, cv::USAGE_DEFAULT);
        umat->setTo(cv::Scalar::all(7.0));
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_exception();
    }
}

OPENCV_CORE_MODULE_PROBE_EXPORT opencv_core_status
opencv_core_module_probe_umat_add(const opencv_core_umat_handle *input,
                                  opencv_core_umat_handle *output) {
    try {
        const cv::UMat *a = nullptr;
        cv::UMat *b = nullptr;
        auto status = opencv_core_module_input_umat(input, &a);
        if (status != OPENCV_CORE_OK) return status;
        status = opencv_core_module_output_umat(output, &b);
        if (status != OPENCV_CORE_OK) return status;
        cv::add(*a, *a, *b);
        return OPENCV_CORE_OK;
    } catch (...) {
        return translate_exception();
    }
}

OPENCV_CORE_MODULE_PROBE_EXPORT opencv_core_status
opencv_core_module_probe_umat_invalid(opencv_core_umat_handle *valid) {
    const cv::UMat sentinel;
    const cv::UMat *input = &sentinel;
    cv::UMat *output = const_cast<cv::UMat *>(&sentinel);
    void *native = const_cast<cv::UMat *>(&sentinel);
    if (opencv_core_module_input_umat(nullptr, &input) !=
            OPENCV_CORE_ERROR_INVALID_ARGUMENT || input != nullptr ||
        opencv_core_module_output_umat(nullptr, &output) !=
            OPENCV_CORE_ERROR_INVALID_ARGUMENT || output != nullptr ||
        opencv_core_module_input_umat(valid, nullptr) !=
            OPENCV_CORE_ERROR_INVALID_ARGUMENT ||
        opencv_core_module_output_umat(valid, nullptr) !=
            OPENCV_CORE_ERROR_INVALID_ARGUMENT ||
        opencv_core_umat_resolve_input(nullptr, &native) !=
            OPENCV_CORE_ERROR_INVALID_ARGUMENT || native != nullptr) {
        return OPENCV_CORE_ERROR_INVALID_ARGUMENT;
    }
    native = const_cast<cv::UMat *>(&sentinel);
    if (opencv_core_umat_resolve_output(nullptr, &native) !=
            OPENCV_CORE_ERROR_INVALID_ARGUMENT || native != nullptr ||
        opencv_core_umat_resolve_input(valid, nullptr) !=
            OPENCV_CORE_ERROR_INVALID_ARGUMENT ||
        opencv_core_umat_resolve_output(valid, nullptr) !=
            OPENCV_CORE_ERROR_INVALID_ARGUMENT ||
        opencv_core_umat_resolve_input(nullptr, nullptr) !=
            OPENCV_CORE_ERROR_INVALID_ARGUMENT ||
        opencv_core_umat_resolve_output(nullptr, nullptr) !=
            OPENCV_CORE_ERROR_INVALID_ARGUMENT) {
        return OPENCV_CORE_ERROR_INVALID_ARGUMENT;
    }
    return OPENCV_CORE_OK;
}

} // extern "C"