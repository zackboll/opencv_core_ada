// CORE-COMPAT-510-001 actual-shim parity and sanitizer control.
//
// Compiles the production shim translation unit (as the runtime-identity and
// numerical-norms probes do) and exercises every changed compatibility path
// through the exported C ABI, comparing with an independent native oracle
// where OpenCV itself defines the result. Run natively and under ASan/UBSan
// by scripts/run_compat_510_shim_probes.sh.
#include "../../cpp/opencv_core_shim.cpp"
#include <opencv2/core/ocl.hpp>
#include <cstring>
#include <iostream>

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

// Case 9: absdiff never yields -0 and is value-identical to native |a - b|.
static void abs_diff() {
    for (int depth : {CV_16F, CV_32F, CV_64F}) {
        for (int width : {1, 8, 31, 67}) {
            cv::Mat a(1, width, CV_64F), b(1, width, CV_64F);
            for (int c = 0; c < width; ++c) {
                const int k = c % 3;
                a.at<double>(c) = k == 0 ? -0.0 : (k == 1 ? 0.0 : c * 0.5);
                b.at<double>(c) = k == 0 ? 0.0 : (k == 1 ? -0.0 : -c * 0.25);
            }
            a.convertTo(a, depth);
            b.convertTo(b, depth);
            opencv_core_mat_handle *l = mat(a), *r = mat(b), *out = nullptr;
            ok(opencv_core_mat_abs_diff(l, r, &out), "mat abs diff");
            // Independent oracle: |a - b| in Float64 (exact for every input
            // here), rounded to the operand depth. OpenCV 4.x has no native
            // CV_16F absdiff, so do not call cv::absdiff on Float16 there.
            cv::Mat a64, b64, exact, native, got64, nat64;
            a.convertTo(a64, CV_64F);
            b.convertTo(b64, CV_64F);
            cv::absdiff(a64, b64, exact);
            exact.convertTo(native, depth);
            out->value.convertTo(got64, CV_64F);
            native.convertTo(nat64, CV_64F);
            for (int c = 0; c < width; ++c) {
                const double g = got64.at<double>(c);
                check(!(g == 0 && std::signbit(g)), "no negative zero");
                check(g == nat64.at<double>(c), "value parity with native");
            }
            opencv_core_mat_destroy(out);
            opencv_core_mat_destroy(l);
            opencv_core_mat_destroy(r);
        }
    }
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
