// CORE-TENSOR-001 native reference probe. Calls OpenCV directly and never
// includes the shim.
#include "tensor_probe_support.hpp"

#include <algorithm>

#if HAVE_BROADCAST
#include "tensor_native_broadcast.hpp"
#endif

static int quiet(int, const char *, const char *, const char *, int, void *) {
    return 0;
}

#if HAVE_TRANSPOSE_ND
static void native_transpose(const cv::Mat &source, const Shape &order,
                             cv::Mat &result) {
#if PROBE_VERSION >= 50100
    cv::transpose(source, order, result);  // transposeND is deprecated here
#else
    cv::transposeND(source, order, result);
#endif
}

static void transpose_case(const std::string &name, const Shape &shape,
                           const Shape &order, int type, bool strided = false) {
    run("transposeND " + name + " " + text(shape) + " order " + text(order),
        [=] {
            const cv::Mat source = make(shape, type, strided);
            cv::Mat result;
            native_transpose(source, order, result);
            Shape expected;
            for (int axis : order)
                expected.push_back(shape[static_cast<size_t>(axis)]);
            return verify(source, result, expected, [=](const Shape &index) {
                Shape from(index.size());
                for (size_t i = 0; i < order.size(); ++i)
                    from[static_cast<size_t>(order[i])] = index[i];
                return from;
            });
        });
}

static void transpose_cases() {
    for (int depth = CV_8U; depth <= CV_16F; ++depth) {
        Shape order{0, 1, 2};
        do transpose_case("depth" + std::to_string(depth), {2, 3, 4}, order,
                          CV_MAKETYPE(depth, 1));
        while (std::next_permutation(order.begin(), order.end()));
    }
    for (int channels = 2; channels <= 5; ++channels)
        transpose_case("C" + std::to_string(channels), {2, 3, 4}, {2, 0, 1},
                       CV_MAKETYPE(CV_16S, channels));
    transpose_case("2d", {3, 5}, {1, 0}, CV_32FC1);
    transpose_case("2d-C3", {3, 5}, {1, 0}, CV_32FC3);
    transpose_case("strided", {2, 3, 4}, {2, 1, 0}, CV_32FC1, true);
    transpose_case("strided-identity", {2, 3, 4}, {0, 1, 2}, CV_32FC1, true);
    transpose_case("singleton", {1, 3, 1, 2}, {2, 1, 3, 0}, CV_8UC1);
    transpose_case("rank5", {2, 1, 3, 2, 4}, {4, 2, 0, 3, 1}, CV_64FC1);
    transpose_case("rank10", {2, 1, 2, 1, 2, 1, 2, 1, 2, 3},
                   {9, 8, 7, 6, 5, 4, 3, 2, 1, 0}, CV_8UC1);
    for (const Shape &order : std::vector<Shape>{
             {0, 1}, {0, 1, 2, 3}, {0, 1, 1}, {0, 1, 3}, {-1, 1, 2}})
        run("transposeND (2,3,4) invalid order " + text(order), [=] {
            cv::Mat result;
            native_transpose(make({2, 3, 4}, CV_8UC1), order, result);
            return accepted(result);
        });
    run("transposeND default-empty", [] {
        cv::Mat result;
        native_transpose(cv::Mat(), Shape(), result);
        return accepted(result);
    });
    for (const Shape &order : std::vector<Shape>{{0, 1, 2}, {2, 1, 0}})
        run("transposeND zero-extent (2,0,3) order " + text(order), [=] {
            cv::Mat result;
            native_transpose(make({2, 0, 3}, CV_8UC1), order, result);
            return accepted(result);
        });
    for (const Shape &order : std::vector<Shape>{{0, 1, 2}, {2, 1, 0}})
        run("transposeND empty view (2,0,3) order " + text(order), [=] {
            const cv::Mat source = empty_view();
            cv::Mat result;
            native_transpose(source, order, result);
            return accepted(result);
        });
    run("empty view properties", [] {
        const cv::Mat source = empty_view();
        return "continuous=" + std::to_string(source.isContinuous()) +
               " null=" + std::to_string(source.data == nullptr) +
               " dims=" + std::to_string(source.dims);
    });
    run("transposeND in-place (3,3,3)", [] {
        cv::Mat value = make({3, 3, 3}, CV_8UC1);
        const cv::Mat source = value.clone();
        native_transpose(value, Shape{2, 1, 0}, value);
        return verify(source, value, {3, 3, 3}, [](const Shape &i) {
            return Shape{i[2], i[1], i[0]};
        });
    });
}
#endif

int main() {
    cv::redirectError(quiet);
    std::printf("opencv|%s\n", CV_VERSION);
    std::printf("declared|transposeND=%d flipND=%d broadcast=%d\n",
                HAVE_TRANSPOSE_ND, HAVE_FLIP_ND, HAVE_BROADCAST);
#if HAVE_TRANSPOSE_ND
    transpose_cases();
#endif
#if HAVE_BROADCAST
    flip_cases();
    broadcast_cases();
#endif
    std::printf("wrong results|%d\n", wrong_results());
    return 0;
}
