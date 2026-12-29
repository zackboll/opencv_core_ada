// CORE-TENSOR-001 probe support. Every case runs in its own process, so a
// native crash is recorded as an observation. Expected elements come from
// independent index arithmetic, not from another OpenCV operation.
#ifndef TENSOR_PROBE_SUPPORT_HPP
#define TENSOR_PROBE_SUPPORT_HPP

#include <opencv2/core.hpp>

#include <sys/wait.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

#define PROBE_VERSION \
    (CV_VERSION_MAJOR * 10000 + CV_VERSION_MINOR * 100 + CV_VERSION_REVISION)
#define HAVE_TRANSPOSE_ND (PROBE_VERSION >= 40600)
#define HAVE_FLIP_ND (PROBE_VERSION >= 40700)
#define HAVE_BROADCAST (PROBE_VERSION >= 40900)

using Shape = std::vector<int>;
using Map = std::function<Shape(const Shape &)>;

inline int &wrong_results() {
    static int count = 0;
    return count;
}

inline void run(const std::string &name,
                const std::function<std::string()> &body) {
    std::fflush(stdout);
    int channel[2];
    if (pipe(channel) != 0) std::abort();
    const pid_t child = fork();
    if (child < 0) std::abort();
    if (child == 0) {
        close(channel[0]);
        std::string text;
        try {
            text = body();
        } catch (const cv::Exception &e) {
            text = "exception " + std::to_string(e.code);
        } catch (const std::exception &) {
            text = "std-exception";
        }
        const ssize_t written = write(channel[1], text.data(), text.size());
        _exit(written == static_cast<ssize_t>(text.size()) ? 0 : 1);
    }
    close(channel[1]);
    std::string text;
    char buffer[256];
    ssize_t count;
    while ((count = read(channel[0], buffer, sizeof buffer)) > 0)
        text.append(buffer, static_cast<size_t>(count));
    close(channel[0]);
    int status = 0;
    waitpid(child, &status, 0);
    if (WIFSIGNALED(status))
        text = "signal " + std::to_string(WTERMSIG(status));
    else if (WEXITSTATUS(status) != 0)
        text = "exit " + std::to_string(WEXITSTATUS(status));
    if (text.compare(0, 5, "WRONG") == 0) ++wrong_results();
    std::printf("%s|%s\n", name.c_str(), text.c_str());
}

// Visits every index of shape in row-major order.
inline void each(const Shape &shape,
                 const std::function<void(const Shape &, size_t)> &visit) {
    size_t total = 1;
    for (int extent : shape) total *= static_cast<size_t>(extent);
    Shape index(shape.size());
    for (size_t k = 0; k < total; ++k) {
        size_t rest = k;
        for (size_t d = shape.size(); d-- > 0;) {
            index[d] = static_cast<int>(rest % static_cast<size_t>(shape[d]));
            rest /= static_cast<size_t>(shape[d]);
        }
        visit(index, k);
    }
}

// A Mat whose element bytes identify the element. A strided Mat is the
// interior of a larger parent, with a one-element margin on every axis.
inline cv::Mat make(const Shape &shape, int type, bool strided = false) {
    cv::Mat result;
    if (strided) {
        Shape parent(shape);
        std::vector<cv::Range> ranges;
        for (int &extent : parent) {
            ranges.push_back(cv::Range(1, extent + 1));
            extent += 2;
        }
        const cv::Mat whole(static_cast<int>(parent.size()), parent.data(),
                            type, cv::Scalar::all(0));
        result = whole(ranges.data());
    } else {
        result.create(static_cast<int>(shape.size()), shape.data(), type);
    }
    const size_t bytes = result.elemSize();
    each(shape, [&](const Shape &index, size_t k) {
        uchar *element = result.ptr(index.data());
        for (size_t b = 0; b < bytes; ++b)
            element[b] = static_cast<uchar>(k * 31 + b * 7 + 1);
    });
    return result;
}

inline std::string verify(const cv::Mat &source, const cv::Mat &result,
                          const Shape &shape, const Map &origin) {
    if (result.dims != static_cast<int>(shape.size()))
        return "WRONG rank " + std::to_string(result.dims);
    for (size_t d = 0; d < shape.size(); ++d)
        if (result.size[static_cast<int>(d)] != shape[d]) return "WRONG shape";
    if (result.type() != source.type()) return "WRONG type";
    bool equal = true;
    each(shape, [&](const Shape &index, size_t) {
        const Shape from = origin(index);
        equal = equal && std::memcmp(result.ptr(index.data()),
                                     source.ptr(from.data()),
                                     source.elemSize()) == 0;
    });
    if (!equal) return "WRONG values";
    return std::string("ok continuous=") + (result.isContinuous() ? "1" : "0") +
           " shares=" + (result.data == source.data ? "1" : "0");
}

inline std::string text(const Shape &shape) {
    std::string result = "(";
    for (size_t i = 0; i < shape.size(); ++i)
        result += (i ? "," : "") + std::to_string(shape[i]);
    return result + ")";
}

// An empty (2,0,3) header over caller-owned storage: unlike a new empty Mat,
// its data pointer is not null. OpenCV rejects empty N-D ranges, so a Mat
// view cannot produce this state.
inline cv::Mat empty_view() {
    static uchar storage[16] = {};
    const int shape[] = {2, 0, 3};
    return cv::Mat(3, shape, CV_8UC1, storage);
}

inline Shape shape_of(const cv::Mat &value) {
    return Shape(value.size.p, value.size.p + value.dims);
}

inline Shape same(const Shape &index) { return index; }

inline std::string accepted(const cv::Mat &result) {
    std::string shape = "accepted dims=" + std::to_string(result.dims) + " (";
    for (int d = 0; d < result.dims; ++d)
        shape += (d ? "," : "") + std::to_string(result.size[d]);
    return shape + ")";
}

#endif
