// CORE-COMPAT-510-001 independent native OpenCV probe.
//
// This translation unit deliberately does NOT include the production shim.
// It calls the native OpenCV operations behind the 13 OpenCV 5.1
// compatibility failures directly so native behavior can be recorded and
// compared across OpenCV versions, optimization modes, and OpenCL states.
//
// Output: "<case>|<config>|<result>". <config> records setUseOptimized and
// whether OpenCL was genuinely active (cv::ocl::useOpenCL() after the
// request), plus the active device. Requested-but-inactive OpenCL is
// reported as skipped and never as tested.
//
// Build: see scripts/run_compat_510_native_probe.sh
#include <opencv2/core.hpp>
#include <opencv2/core/ocl.hpp>

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <iostream>
#include <sstream>
#include <string>

namespace {

std::string config;

std::string type_name(int type) {
    static const char *depths[] = {"8U",  "8S",  "16U",  "16S",  "32S",
                                   "32F", "64F", "16F",  "16BF", "Bool",
                                   "64U", "64S", "32U"};
    const int depth = CV_MAT_DEPTH(type);
    std::ostringstream out;
    out << (depth >= 0 && depth < 13 ? depths[depth] : "?") << "C"
        << CV_MAT_CN(type);
    return out.str();
}

template <typename Dense> std::string describe(const Dense &m) {
    std::ostringstream out;
    out << "empty=" << m.empty() << " dims=" << m.dims << " shape=";
    for (int i = 0; i < m.dims; ++i) out << (i ? "x" : "") << m.size[i];
    if (m.dims == 0) out << "-";
    out << " type=" << type_name(m.type());
    return out.str();
}

void emit(const std::string &name, const std::string &detail) {
    std::cout << name << "|" << config << "|" << detail << "\n";
}

// Process isolation: a native crash (observed for some empty OpenCL paths)
// must be recorded as an observation, not end the campaign. The driver
// script runs one case index per process; only that case executes here.
int case_counter = 0;
int selected_case = -1;

void attempt(const std::string &name, const std::function<std::string()> &f) {
    const int index = case_counter++;
    if (selected_case >= 0 && index != selected_case) return;
    std::cout << "begin|" << index << "|" << name << std::endl;
    try {
        emit(name, "ok " + f());
    } catch (const cv::Exception &e) {
        emit(name, std::string("cv::Exception func=") + e.func +
                       " code=" + std::to_string(e.code) + " err=" + e.err);
    } catch (const std::exception &e) {
        emit(name, std::string("std::exception ") + e.what());
    }
}

template <typename Dense> Dense to_dense(const cv::Mat &m) {
    Dense result;
    m.copyTo(result);
    return result;
}

template <typename Dense> cv::Mat to_host(const Dense &m) {
    cv::Mat result;
    m.copyTo(result);
    return result;
}

template <typename Dense> std::string alias_text(const Dense &alias) {
    const cv::Mat h = to_host(alias);
    std::ostringstream out;
    out << " alias_shape=" << h.rows << "x" << h.cols
        << " alias_type=" << type_name(h.type());
    return out.str();
}

uint16_t half_bits(const cv::Mat &m, int col) {
    uint16_t bits;
    std::memcpy(&bits, m.ptr<uint8_t>(0) + col * 2, 2);
    return bits;
}

std::string float_bits(float v) {
    uint32_t bits;
    std::memcpy(&bits, &v, 4);
    std::ostringstream out;
    out << std::hex << bits;
    return out.str();
}

// Cases 1-3: Mat::convertTo and normalize on empty sources.
template <typename Dense> void probe_convert(const char *kind) {
    for (int typed = 0; typed < 2; ++typed) {
        for (int scaled = 0; scaled < 2; ++scaled) {
            Dense source;
            if (typed) source = to_dense<Dense>(cv::Mat(0, 0, CV_32FC3));
            Dense dst =
                to_dense<Dense>(cv::Mat(2, 3, CV_16SC2, cv::Scalar(91, 92)));
            Dense alias = dst;
            std::ostringstream name;
            name << "convertTo_empty_" << kind << "_typed" << typed
                 << "_scaled" << scaled;
            attempt(name.str(), [&] {
                source.convertTo(dst, CV_8U, scaled ? 2.0 : 1.0);
                return describe(dst) + alias_text(alias);
            });
        }
    }
}

template <typename Dense> void probe_normalize(const char *kind) {
    const int kinds[] = {cv::NORM_INF, cv::NORM_L1, cv::NORM_L2,
                         cv::NORM_MINMAX};
    const char *names[] = {"INF", "L1", "L2", "MINMAX"};
    for (int k = 0; k < 4; ++k) {
        for (int source_kind = 0; source_kind < 3; ++source_kind) {
            // 0: default empty, 1: typed 0x0 32FC3, 2: typed 0x0 16FC1.
            Dense source;
            if (source_kind == 1)
                source = to_dense<Dense>(cv::Mat(0, 0, CV_32FC3));
            if (source_kind == 2)
                source = to_dense<Dense>(cv::Mat(0, 0, CV_16FC1));
            Dense dst =
                to_dense<Dense>(cv::Mat(2, 3, CV_16SC1, cv::Scalar(91)));
            Dense alias = dst;
            std::ostringstream name;
            name << "normalize_empty_" << kind << "_src"
                 << (source_kind == 0 ? "default"
                                      : source_kind == 1 ? "32FC3" : "16FC1")
                 << "_" << names[k];
            attempt(name.str(), [&] {
                cv::normalize(source, dst, 10.0, 2.0, kinds[k], -1);
                return describe(dst) + alias_text(alias);
            });
        }
    }
}

// Cases 4-8: multiply/min/max with empty operands. Mode 0: both default;
// 1: both typed 0x0; 2: right typed only; 3: left typed only.
template <typename Dense>
void probe_binary_empty(
    const char *kind, const char *op_name,
    const std::function<void(const Dense &, const Dense &, Dense &)> &op) {
    for (int depth : {CV_8U, CV_32F, CV_16F}) {
        for (int mode = 0; mode < 4; ++mode) {
            if (mode > 1 && depth != CV_8U) continue;
            const int ch =
                (std::string(op_name) == "multiply" && mode == 1) ? 3 : 1;
            Dense a, b;
            if (mode == 1 || mode == 3)
                a = to_dense<Dense>(cv::Mat(0, 0, CV_MAKETYPE(depth, ch)));
            if (mode == 1 || mode == 2)
                b = to_dense<Dense>(cv::Mat(0, 0, CV_MAKETYPE(depth, ch)));
            Dense dst =
                to_dense<Dense>(cv::Mat(2, 3, CV_16SC2, cv::Scalar(91, 92)));
            Dense alias = dst;
            std::ostringstream name;
            name << op_name << "_empty_" << kind << "_"
                 << type_name(CV_MAKETYPE(depth, ch)) << "_mode" << mode;
            attempt(name.str(), [&] {
                op(a, b, dst);
                return describe(dst) + alias_text(alias);
            });
            attempt(name.str() + "_fresh", [&] {
                Dense fresh;
                op(a, b, fresh);
                return describe(fresh);
            });
        }
    }
}

// Case 9: Float16 absdiff symmetry and signed zero. Widths separate the
// vector body from the scalar tail.
template <typename Dense> void probe_absdiff_half(const char *kind) {
    const uint16_t left[] = {0x4600, 0xC600, 0x0001, 0x7BFF,
                             0x4600, 0xC600, 0x8000, 0x0000};
    const uint16_t right[] = {0x4000, 0x3C00, 0x8001, 0x0400,
                              0x4600, 0xC600, 0x0000, 0x8000};
    for (int width : {8, 1, 64, 67}) {
        cv::Mat l(1, width, CV_16FC1), r(1, width, CV_16FC1);
        for (int c = 0; c < width; ++c) {
            std::memcpy(l.ptr<uint8_t>(0) + c * 2, &left[c % 8], 2);
            std::memcpy(r.ptr<uint8_t>(0) + c * 2, &right[c % 8], 2);
        }
        std::ostringstream name;
        name << "absdiff_half_" << kind << "_w" << width;
        attempt(name.str(), [&] {
            Dense fwd, rev;
            cv::absdiff(to_dense<Dense>(l), to_dense<Dense>(r), fwd);
            cv::absdiff(to_dense<Dense>(r), to_dense<Dense>(l), rev);
            const cv::Mat f = to_host(fwd), v = to_host(rev);
            int asym = 0, negative_zero = 0;
            for (int c = 0; c < width; ++c) {
                if (half_bits(f, c) != half_bits(v, c)) ++asym;
                if (half_bits(f, c) == 0x8000 || half_bits(v, c) == 0x8000)
                    ++negative_zero;
            }
            std::ostringstream out;
            out << "asymmetric=" << asym << " negative_zero=" << negative_zero
                << std::hex << " fwd=";
            for (int c = 0; c < 8 && c < width; ++c)
                out << half_bits(f, c) << (c < 7 && c + 1 < width ? "," : "");
            out << " rev=";
            for (int c = 0; c < 8 && c < width; ++c)
                out << half_bits(v, c) << (c < 7 && c + 1 < width ? "," : "");
            return out.str();
        });
    }
}

// Case 10: reduce on empty sources.
void probe_reduce() {
    for (int typed = 0; typed < 2; ++typed) {
        for (int axis = 0; axis < 2; ++axis) {
            cv::Mat source;
            if (typed) source = cv::Mat(0, 0, CV_8UC1);
            std::ostringstream name;
            name << "reduce_empty_typed" << typed << "_axis" << axis
                 << "_avg";
            attempt(name.str(), [&] {
                cv::Mat dst;
                cv::reduce(source, dst, axis, cv::REDUCE_AVG, -1);
                return describe(dst);
            });
        }
    }
}

// Case 11: sqrt and pow(x, 0.5) special values. Widths separate SIMD and
// scalar paths; small totals use the 5.1 small-array engine path.
template <typename Dense> void probe_sqrt(const char *kind) {
    const float specials[] = {-4.0f, -INFINITY, INFINITY, -0.0f,
                              4.0f,  NAN,       0.0f,     -1e-30f};
    for (int width : {3, 8, 64, 67, 4099}) {
        cv::Mat h(1, width, CV_32FC1);
        for (int c = 0; c < width; ++c) h.at<float>(0, c) = specials[c % 8];
        for (int use_pow = 0; use_pow < 2; ++use_pow) {
            std::ostringstream name;
            name << (use_pow ? "pow05_" : "sqrt_") << kind << "_w" << width;
            attempt(name.str(), [&] {
                Dense out;
                if (use_pow)
                    cv::pow(to_dense<Dense>(h), 0.5, out);
                else
                    cv::sqrt(to_dense<Dense>(h), out);
                const cv::Mat r = to_host(out);
                int bad_negative = 0;
                for (int c = 0; c < width; ++c) {
                    const float in = h.at<float>(0, c), v = r.at<float>(0, c);
                    if (in < 0 && !std::isnan(v)) ++bad_negative;
                }
                std::ostringstream text;
                text << "negative_not_nan=" << bad_negative << " bits=";
                for (int c = 0; c < 8 && c < width; ++c)
                    text << float_bits(r.at<float>(0, c))
                         << (c < 7 && c + 1 < width ? "," : "");
                return text.str();
            });
        }
    }
}

// Cases 12-13: channel insertion and copyMakeBorder on empty Mats.
void probe_channels_and_border() {
    attempt("insertChannel_empty_default", [] {
        cv::Mat src, dst;
        cv::insertChannel(src, dst, 0);
        return describe(dst);
    });
    attempt("insertChannel_empty_typed", [] {
        cv::Mat src(0, 0, CV_8UC1), dst(0, 0, CV_8UC3);
        cv::insertChannel(src, dst, 1);
        return describe(dst);
    });
    attempt("extractChannel_empty_default", [] {
        cv::Mat src, dst;
        cv::extractChannel(src, dst, 0);
        return describe(dst);
    });
    attempt("mixChannels_empty_default", [] {
        cv::Mat src, dst;
        const int pairs[] = {0, 0};
        cv::mixChannels(&src, 1, &dst, 1, pairs, 1);
        return describe(dst);
    });
    for (int typed = 0; typed < 2; ++typed) {
        for (int border = 0; border < 2; ++border) {
            cv::Mat src;
            if (typed) src = cv::Mat(0, 0, CV_8UC1);
            std::ostringstream name;
            name << "copyMakeBorder_empty_typed" << typed << "_border"
                 << border;
            attempt(name.str(), [&] {
                cv::Mat dst;
                cv::copyMakeBorder(src, dst, border, border, border, border,
                                   cv::BORDER_CONSTANT, cv::Scalar::all(0));
                return describe(dst);
            });
        }
    }
}

void run_all() {
    probe_convert<cv::Mat>("Mat");
    probe_convert<cv::UMat>("UMat");
    probe_normalize<cv::Mat>("Mat");
    probe_normalize<cv::UMat>("UMat");
    probe_binary_empty<cv::Mat>(
        "Mat", "multiply", [](const cv::Mat &a, const cv::Mat &b,
                              cv::Mat &d) { cv::multiply(a, b, d, 1.0, -1); });
    probe_binary_empty<cv::Mat>(
        "Mat", "min",
        [](const cv::Mat &a, const cv::Mat &b, cv::Mat &d) { cv::min(a, b, d); });
    probe_binary_empty<cv::Mat>(
        "Mat", "max",
        [](const cv::Mat &a, const cv::Mat &b, cv::Mat &d) { cv::max(a, b, d); });
    probe_absdiff_half<cv::Mat>("Mat");
    probe_absdiff_half<cv::UMat>("UMat");
    probe_reduce();
    probe_sqrt<cv::Mat>("Mat");
    probe_sqrt<cv::UMat>("UMat");
    probe_channels_and_border();
}

} // namespace

// Usage:
//   probe info
//   probe OPTIMIZED(0|1) OPENCL(0|1) CASE_INDEX
// A CASE_INDEX beyond the last case prints "end|<count>".
int main(int argc, char **argv) {
    if (argc == 2 && std::string(argv[1]) == "info") {
        std::cout << "opencv_version=" << CV_VERSION << "\n";
        std::cout << "have_opencl=" << cv::ocl::haveOpenCL() << "\n";
        std::cout << "threads=" << cv::getNumThreads() << "\n";
        const std::string info = cv::getBuildInformation();
        for (const char *key : {"Baseline:", "Dispatched code generation:",
                                "Parallel framework:", "Custom HAL:",
                                "OpenCL:", "Lapack:"}) {
            const auto at = info.find(key);
            if (at != std::string::npos)
                std::cout << "build|"
                          << info.substr(at, info.find('\n', at) - at) << "\n";
        }
        return 0;
    }
    if (argc != 4) {
        std::cerr << "usage: probe info | probe OPTIMIZED OPENCL INDEX\n";
        return 2;
    }
    const int optimized = std::atoi(argv[1]);
    const int opencl = std::atoi(argv[2]);
    selected_case = std::atoi(argv[3]);
    cv::setUseOptimized(optimized != 0);
    cv::ocl::setUseOpenCL(opencl != 0);
    const bool active = cv::ocl::useOpenCL();
    if (opencl && !active) {
        // Never report a requested-but-inactive accelerator as tested.
        std::cout << "skip|optimized=" << optimized
                  << " opencl_requested=1 opencl_active=0\n";
        return 3;
    }
    std::ostringstream c;
    c << "optimized=" << cv::useOptimized() << " opencl_active=" << active;
    if (active) c << " device=" << cv::ocl::Device::getDefault().name();
    config = c.str();
    run_all();
    if (selected_case >= case_counter)
        std::cout << "end|" << case_counter << "\n";
    return 0;
}
