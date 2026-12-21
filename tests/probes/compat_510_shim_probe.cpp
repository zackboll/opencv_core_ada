// CORE-COMPAT-510-001 actual-shim parity and sanitizer control.
//
// Compiles the production shim translation unit (as the runtime-identity and
// numerical-norms probes do) and exercises every changed compatibility path
// through the exported C ABI, comparing with an independent native oracle
// where OpenCV itself defines the result. Run natively and under ASan/UBSan
// by scripts/run_compat_510_shim_probes.sh.
#include "../../cpp/opencv_core_shim.cpp"
#include <opencv2/core/ocl.hpp>
#include <cfenv>
#include <cstring>
#include <iostream>
#include <sstream>
#include <utility>
#include <vector>

static void check(bool value, const char *message) {
    if (!value) throw std::runtime_error(message);
}
static void ok(opencv_core_status status, const char *message) {
    if (status != OPENCV_CORE_OK) {
        std::cerr << message << ": " << opencv_core_last_error_message()
                  << "\n";
        throw std::runtime_error(message);
    }
}
static opencv_core_mat_handle *mat(const cv::Mat &m) {
    return new opencv_core_mat_handle(m);
}
static opencv_core_umat_handle *umat(const cv::Mat &m) {
    cv::UMat u;
    m.copyTo(u);
    return new opencv_core_umat_handle(u);
}
static cv::Mat host(const opencv_core_umat_handle *h) {
    cv::Mat r;
    h->value.copyTo(r);
    return r;
}

// Case 9 (R1): absdiff never yields -0 on any supported version, and every
// other result bit is identical to native cv::absdiff on the same inputs.
// Bits are compared as integers. Operands cover +0/-0 in both orders (the
// carotene and OpenCV 5.1 scalar-kernel -0 sources), finite values,
// subnormals, infinities and NaN with payload, at widths separating the
// carotene 8-float body / 2-float chunk / scalar remainder and the 5.1
// vector body; returned Mat, fresh/reused/Region Mat destinations,
// noncontiguous operands, returned/destination UMat; round-to-nearest and
// round-toward-negative (where adding +0, the R0 correction, keeps -0).
static uint64_t element_bits(const cv::Mat &m, int row, int col) {
    uint64_t bits = 0;
    std::memcpy(&bits, m.ptr(row) + col * m.elemSize1(), m.elemSize1());
    return bits;
}
static uint64_t negative_zero_bits(int depth) {
    return depth == CV_16F ? 0x8000u
           : depth == CV_32F ? 0x80000000u
                             : 0x8000000000000000ull;
}
static void fill_bits(cv::Mat &m, int col, uint64_t bits) {
    std::memcpy(m.ptr(0) + col * m.elemSize1(), &bits, m.elemSize1());
}
using bit_pair = std::pair<uint64_t, uint64_t>;
static std::vector<bit_pair> abs_diff_pairs(int depth) {
    if (depth == CV_16F)
        return {{0x8000, 0x0000}, {0x0000, 0x8000}, {0x4600, 0x4000},
                {0x0001, 0x8001}, {0x8001, 0x0001}, {0x7C00, 0x3C00},
                {0xFC00, 0x3C00}, {0x7E01, 0x3C00}, {0x3C00, 0x3C00},
                {0x8000, 0x8000}, {0x0003, 0x0001}};
    if (depth == CV_32F)
        return {{0x80000000, 0x00000000}, {0x00000000, 0x80000000},
                {0x40600000, 0xBFA00000}, {0x00000001, 0x80000001},
                {0x80000001, 0x00000001}, {0x7F800000, 0x3F800000},
                {0xFF800000, 0x3F800000}, {0x7FC00123, 0x3F800000},
                {0xC0000000, 0xC0000000}, {0x80000000, 0x80000000},
                {0x00000003, 0x00000001}};
    return {{0x8000000000000000ull, 0}, {0, 0x8000000000000000ull},
            {0x400C000000000000ull, 0xBFF4000000000000ull},
            {1, 0x8000000000000001ull}, {0x8000000000000001ull, 1},
            {0x7FF0000000000000ull, 0x3FF0000000000000ull},
            {0xFFF0000000000000ull, 0x3FF0000000000000ull},
            {0x7FF8000000000123ull, 0x3FF0000000000000ull},
            {0xC000000000000000ull, 0xC000000000000000ull},
            {0x8000000000000000ull, 0x8000000000000000ull}, {3, 1}};
}
// Native reference; OpenCV 4.x has no native CV_16F absdiff, so widen
// exactly as the shim does there.
static cv::Mat native_abs_diff(const cv::Mat &a, const cv::Mat &b) {
    cv::Mat result;
#if CV_VERSION_MAJOR < 5
    if (a.depth() == CV_16F) {
        cv::Mat a32, b32, r32;
        a.convertTo(a32, CV_32F);
        b.convertTo(b32, CV_32F);
        cv::absdiff(a32, b32, r32);
        r32.convertTo(result, CV_16F);
        return result;
    }
#endif
    cv::absdiff(a, b, result);
    return result;
}
static int abs_diff_native_negative_zeros = 0;
static void compare_abs_diff(const cv::Mat &native, const cv::Mat &got,
                             const std::string &where) {
    const uint64_t nz = negative_zero_bits(native.depth());
    check(got.type() == native.type() && got.size() == native.size(),
          ("absdiff shape/type parity: " + where).c_str());
    for (int c = 0; c < native.cols; ++c) {
        const uint64_t n = element_bits(native, 0, c), g = element_bits(got, 0, c);
        if (n == nz) ++abs_diff_native_negative_zeros;
        if (n == nz ? g == 0 : g == n) continue;
        std::cerr << "absdiff mismatch " << where << " column=" << c
                  << std::hex << " native=0x" << n << " shim=0x" << g
                  << std::dec << "\n";
        throw std::runtime_error("absdiff bit parity: " + where);
    }
}
static void abs_diff_case(int depth, int width, bool swap, const char *mode) {
    const auto pairs = abs_diff_pairs(depth);
    // Operands are Regions of wider parents: noncontiguous inputs.
    cv::Mat left_parent(3, width + 5, depth, cv::Scalar::all(0));
    cv::Mat right_parent(3, width + 3, depth, cv::Scalar::all(0));
    cv::Mat a = left_parent(cv::Rect(2, 1, width, 1));
    cv::Mat b = right_parent(cv::Rect(1, 1, width, 1));
    for (int c = 0; c < width; ++c) {
        const bit_pair &p = pairs[c % pairs.size()];
        fill_bits(a, c, swap ? p.second : p.first);
        fill_bits(b, c, swap ? p.first : p.second);
    }
    std::ostringstream at;
    at << "depth=" << depth << " width=" << width << " swap=" << swap
       << " rounding=" << mode;
    const std::string where = at.str();
    const cv::Mat native = native_abs_diff(a, b);
    opencv_core_mat_handle *l = mat(a), *r = mat(b), *out = nullptr;
    ok(opencv_core_mat_abs_diff(l, r, &out), "mat abs diff");
    compare_abs_diff(native, out->value, where + " returned Mat");
    opencv_core_mat_handle *fresh = mat(cv::Mat());
    ok(opencv_core_mat_abs_diff_into(l, r, fresh), "mat abs diff into fresh");
    compare_abs_diff(native, fresh->value, where + " fresh destination");
    const uchar *reused = fresh->value.data;
    ok(opencv_core_mat_abs_diff_into(l, r, fresh), "mat abs diff into reused");
    check(fresh->value.data == reused, "compatible destination reused");
    compare_abs_diff(native, fresh->value, where + " reused destination");
    // Noncontiguous destination Region; every parent guard stays untouched.
    cv::Mat dst_parent(3, width + 4, depth, cv::Scalar::all(0));
    dst_parent.setTo(cv::Scalar::all(1));
    const cv::Mat guard = dst_parent.clone();
    opencv_core_mat_handle *region = mat(dst_parent(cv::Rect(3, 1, width, 1)));
    ok(opencv_core_mat_abs_diff_into(l, r, region), "mat abs diff into Region");
    check(region->value.data == dst_parent.ptr(1) + 3 * dst_parent.elemSize(),
          "Region destination storage reused");
    compare_abs_diff(native, region->value, where + " Region destination");
    for (int row = 0; row < 3; ++row)
        for (int col = 0; col < width + 4; ++col)
            if (row != 1 || col < 3 || col >= 3 + width)
                check(element_bits(dst_parent, row, col) ==
                          element_bits(guard, row, col),
                      "Region destination guards untouched");
    opencv_core_umat_handle *ul = umat(a), *ur = umat(b), *uout = nullptr;
    ok(opencv_core_umat_abs_diff(ul, ur, &uout), "umat abs diff");
    compare_abs_diff(native, host(uout), where + " returned UMat");
    opencv_core_umat_handle *udst = umat(cv::Mat(1, width, depth));
    ok(opencv_core_umat_abs_diff_into(ul, ur, udst), "umat abs diff into");
    compare_abs_diff(native, host(udst), where + " UMat destination");
    for (opencv_core_umat_handle *h : {uout, udst, ul, ur})
        opencv_core_umat_destroy(h);
    for (opencv_core_mat_handle *h : {out, fresh, region, l, r})
        opencv_core_mat_destroy(h);
}
static void abs_diff() {
    const int previous_round = std::fegetround();
    for (int round : {FE_TONEAREST, FE_DOWNWARD}) {
        check(std::fesetround(round) == 0, "rounding mode selected");
        const char *mode = round == FE_TONEAREST ? "nearest" : "downward";
        for (int depth : {CV_16F, CV_32F, CV_64F})
            for (int width : {1, 2, 3, 7, 8, 9, 10, 11, 31, 67})
                for (bool swap : {false, true})
                    abs_diff_case(depth, width, swap, mode);
    }
    std::fesetround(previous_round);
    // Records how many native -0 results the shim corrected on this build.
    std::cout << "absdiff native_negative_zero_results="
              << abs_diff_native_negative_zeros << "\n";
}

// Case 10: empty reduce shape; unsupported dtype still raises.
static void reduce() {
    opencv_core_mat_handle *empty = mat(cv::Mat(0, 0, CV_8UC1));
    opencv_core_mat_handle *out = nullptr;
    ok(opencv_core_mat_reduce(empty, OPENCV_CORE_REDUCE_ACROSS_ROWS,
                              OPENCV_CORE_REDUCE_AVERAGE,
                              OPENCV_CORE_DEFAULT_OUTPUT_DEPTH, &out),
       "reduce rows");
    check(out->value.rows == 1 && out->value.cols == 0 &&
              out->value.type() == CV_8UC1,
          "one empty row");
    opencv_core_mat_destroy(out);
    out = nullptr;
    ok(opencv_core_mat_reduce(empty, OPENCV_CORE_REDUCE_ACROSS_COLUMNS,
                              OPENCV_CORE_REDUCE_AVERAGE,
                              OPENCV_CORE_DEFAULT_OUTPUT_DEPTH, &out),
       "reduce columns");
    check(out->value.rows == 0 && out->value.cols == 1, "one empty column");
    opencv_core_mat_destroy(out);
    out = nullptr;
    check(opencv_core_mat_reduce(empty, OPENCV_CORE_REDUCE_ACROSS_ROWS,
                                 OPENCV_CORE_REDUCE_SUM,
                                 OPENCV_CORE_DEFAULT_OUTPUT_DEPTH,
                                 &out) == OPENCV_CORE_ERROR_OPENCV &&
              out == nullptr,
          "unsupported dtype raises an OpenCV error with null output");
    opencv_core_mat_destroy(empty);
}

// Cases 12-13: channels and border on empty Mats.
static void channels_and_border() {
    opencv_core_mat_handle *src = mat(cv::Mat(0, 0, CV_32FC1));
    opencv_core_mat_handle *dst = mat(cv::Mat(0, 0, CV_32FC3));
    ok(opencv_core_mat_insert_channel(src, dst, 2), "empty insert");
    check(dst->value.empty() && dst->value.type() == CV_32FC3,
          "empty insert is a no-op");
    check(opencv_core_mat_insert_channel(src, dst, 3) ==
              OPENCV_CORE_ERROR_OPENCV,
          "out-of-range empty insert still reaches OpenCV");
    opencv_core_mat_handle *out = nullptr;
    ok(opencv_core_mat_extract_channel(dst, 1, &out), "empty extract");
    check(out->value.empty() && out->value.dims == 2 &&
              out->value.type() == CV_32FC1,
          "0x0 single-channel extract");
    opencv_core_mat_destroy(out);
    opencv_core_scalar zero{};
    out = nullptr;
    ok(opencv_core_mat_copy_make_border(dst, 0, 0, 0, 0,
                                        OPENCV_CORE_BORDER_CONSTANT, &zero, 0,
                                        &out),
       "empty border");
    check(out->value.empty() && out->value.type() == CV_32FC3,
          "typed empty border result");
    opencv_core_mat_destroy(out);
    out = nullptr;
    // Nonzero borders on an empty source keep native behavior.
    const opencv_core_status bordered = opencv_core_mat_copy_make_border(
        dst, 1, 1, 1, 1, OPENCV_CORE_BORDER_CONSTANT, &zero, 0, &out);
    if (bordered == OPENCV_CORE_OK) opencv_core_mat_destroy(out);
    else check(out == nullptr, "failed border publishes no handle");
    opencv_core_mat_destroy(src);
    opencv_core_mat_destroy(dst);
}

// Case 11: UMat sqrt with OpenCL inactive is bit-identical to native Mat
// sqrt, including in place (destination shares the source storage).
static void sqrt_cpu() {
    const bool previous = cv::ocl::useOpenCL();
    cv::ocl::setUseOpenCL(false);
    const float v[] = {-INFINITY, -4.f, INFINITY, 9.f, -0.f, 0.f, NAN, 2.f};
    for (int width : {3, 8, 67, 4099}) {
        cv::Mat h(1, width, CV_32F);
        for (int c = 0; c < width; ++c) h.at<float>(c) = v[c % 8];
        cv::Mat native;
        cv::sqrt(h, native);
        opencv_core_umat_handle *u = umat(h), *out = nullptr;
        ok(opencv_core_umat_sqrt(u, &out), "umat sqrt");
        const cv::Mat got = host(out);
        check(std::memcmp(got.data, native.data, width * 4) == 0,
              "UMat CPU sqrt bit parity with native Mat sqrt");
        ok(opencv_core_umat_sqrt_into(u, u), "umat sqrt in place");
        const cv::Mat inplace = host(u);
        check(std::memcmp(inplace.data, native.data, width * 4) == 0,
              "in-place UMat sqrt parity");
        opencv_core_umat_destroy(out);
        opencv_core_umat_destroy(u);
    }
    cv::ocl::setUseOpenCL(previous);
}

// Masked UMat bitwise: fresh results zero unselected elements; a
// destination aliasing an operand that must be reallocated reads the
// operand intact. Runs with OpenCL inactive and, when present, active.
static void masked_bitwise(bool with_opencl) {
    const bool previous = cv::ocl::useOpenCL();
    for (int ocl = 0; ocl < (with_opencl ? 2 : 1); ++ocl) {
        cv::ocl::setUseOpenCL(ocl != 0);
        if (ocl && !cv::ocl::useOpenCL()) {
            std::cout << "masked bitwise: OpenCL not active, not tested\n";
            continue;
        }
        cv::Mat a(3, 37, CV_8UC1, cv::Scalar(204));
        cv::Mat b(3, 37, CV_8UC1, cv::Scalar(170));
        cv::Mat m(3, 37, CV_8UC1);
        for (int i = 0; i < 3 * 37; ++i) m.data[i] = (i % 2) ? 255 : 0;
        cv::Mat want = cv::Mat::zeros(3, 37, CV_8UC1);
        cv::bitwise_and(a, b, want, m);
        opencv_core_umat_handle *ua = umat(a), *ub = umat(b), *um = umat(m);
        opencv_core_umat_handle *out = nullptr;
        ok(opencv_core_umat_bitwise_and_masked(ua, ub, um, &out),
           "masked fresh");
        cv::Mat got = host(out);
        check(std::memcmp(got.data, want.data, 3 * 37) == 0,
              "fresh masked result zero-fills unselected elements");
        opencv_core_umat_destroy(out);
        // Destination is a 16-bit header sharing nothing with the operands:
        // incompatible type forces reallocation and the zero fill.
        opencv_core_umat_handle *wide =
            umat(cv::Mat(3, 37, CV_16SC1, cv::Scalar(91)));
        ok(opencv_core_umat_bitwise_and_masked_into(ua, ub, um, wide),
           "masked reallocated destination");
        got = host(wide);
        check(std::memcmp(got.data, want.data, 3 * 37) == 0,
              "reallocated destination zero-fills unselected elements");
        // Destination is the left operand itself (exact alias).
        ok(opencv_core_umat_bitwise_and_masked_into(ua, ub, um, ua),
           "masked exact alias");
        cv::Mat alias_want = a.clone();
        cv::bitwise_and(a, b, alias_want, m);
        got = host(ua);
        check(std::memcmp(got.data, alias_want.data, 3 * 37) == 0,
              "exact alias keeps unselected operand values");
        opencv_core_umat_destroy(wide);
        opencv_core_umat_destroy(ua);
        opencv_core_umat_destroy(ub);
        opencv_core_umat_destroy(um);
    }
    cv::ocl::setUseOpenCL(previous);
}

// Usage: probe [opencl]. Without "opencl" every case runs with OpenCL
// disabled before any device is initialized, so LeakSanitizer covers the
// shim and OpenCV without GPU driver allocations. "opencl" additionally runs
// the masked-bitwise case with OpenCL active (reported as not tested when no
// device becomes active); accelerator driver runtimes may then retain
// allocations at exit that are outside the shim and OpenCV.
int main(int argc, char **argv) {
    const bool with_opencl = argc > 1 && std::strcmp(argv[1], "opencl") == 0;
    if (!with_opencl) cv::ocl::setUseOpenCL(false);
    std::cout << "OpenCV " << CV_VERSION << " opencl_requested="
              << with_opencl << "\n";
    abs_diff();
    reduce();
    channels_and_border();
    sqrt_cpu();
    masked_bitwise(with_opencl);
    std::cout << "PASS CORE-COMPAT-510-001 actual-shim controls\n";
    return 0;
}
