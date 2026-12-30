// CORE-TENSOR-001 native transposeND cases, included only by
// tensor_native_probe.cpp on releases that declare transposeND (from 4.6).
#ifndef TENSOR_NATIVE_TRANSPOSE_HPP
#define TENSOR_NATIVE_TRANSPOSE_HPP

#include <algorithm>

static void native_transpose(const cv::Mat &source, const Shape &order,
                             cv::Mat &result) {
#if PROBE_VERSION >= 50100
    cv::transpose(source, order, result);  // transposeND is deprecated here
#else
    cv::transposeND(source, order, result);
#endif
}

static void transpose_case(const std::string &name, const Shape &shape,
                           const Shape &order, int type,
                           const Expected &expected = correct(),
                           bool strided = false) {
    gate->run("transposeND " + name + " " + text(shape) + " order " +
                  text(order),
              expected, [=] {
        const cv::Mat source = make(shape, type, strided);
        cv::Mat result;
        native_transpose(source, order, result);
        Shape permuted;
        for (int axis : order)
            permuted.push_back(shape[static_cast<size_t>(axis)]);
        return confirm(source, result, permuted, [=](const Shape &index) {
            Shape from(index.size());
            for (size_t i = 0; i < order.size(); ++i)
                from[static_cast<size_t>(order[i])] = index[i];
            return from;
        });
    });
}

static void transpose_unchecked(const std::string &name, const Shape &order,
                                const Expected &expected,
                                const std::function<cv::Mat()> &source) {
    gate->run("transposeND " + name, expected, [=] {
        cv::Mat result;
        native_transpose(source(), order, result);
        return accepted(result);
    });
}

static void transpose_empty_cases() {
    const bool any_layout = PROBE_VERSION >= 50100;
    transpose_unchecked("default-empty", {}, rejected(assertion_failed),
                        [] { return cv::Mat(); });
    const auto zero = [] { return make({2, 0, 3}, CV_8UC1); };
    const Expected identity = exactly("accepted dims=3 (2,0,3)");
    const Expected reversed = exactly("accepted dims=3 (3,0,2)");
    transpose_unchecked("zero-extent (2,0,3) order (0,1,2)", {0, 1, 2},
                        any_layout ? identity : rejected(assertion_failed),
                        zero);
    transpose_unchecked("zero-extent (2,0,3) order (2,1,0)", {2, 1, 0},
                        any_layout ? reversed : rejected(assertion_failed),
                        zero);
    transpose_unchecked("empty view (2,0,3) order (0,1,2)", {0, 1, 2},
                        any_layout ? identity
                                   : defect(by_signal(SIGFPE),
                                            "division by a zero element count"),
                        empty_view);
    transpose_unchecked("empty view (2,0,3) order (2,1,0)", {2, 1, 0},
                        reversed, empty_view);
    gate->run("empty view properties", exactly("continuous=1 null=0 dims=3"),
              [] {
        const cv::Mat source = empty_view();
        return "continuous=" + std::to_string(source.isContinuous()) +
               " null=" + std::to_string(source.data == nullptr) +
               " dims=" + std::to_string(source.dims);
    });
}

static void transpose_cases() {
    const bool any_layout = PROBE_VERSION >= 50100;
    const Expected channels =
        any_layout ? correct() : rejected(check_failed);
    const Expected layout =
        any_layout ? correct() : rejected(assertion_failed);
    for (int depth = CV_8U; depth <= CV_16F; ++depth) {
        Shape order{0, 1, 2};
        do transpose_case("depth" + std::to_string(depth), {2, 3, 4}, order,
                          CV_MAKETYPE(depth, 1));
        while (std::next_permutation(order.begin(), order.end()));
    }
    for (int count = 2; count <= 5; ++count)
        transpose_case("C" + std::to_string(count), {2, 3, 4}, {2, 0, 1},
                       CV_MAKETYPE(CV_16S, count), channels);
    transpose_case("2d", {3, 5}, {1, 0}, CV_32FC1);
    transpose_case("2d-C3", {3, 5}, {1, 0}, CV_32FC3, channels);
    transpose_case("strided", {2, 3, 4}, {2, 1, 0}, CV_32FC1, layout, true);
    transpose_case("strided-identity", {2, 3, 4}, {0, 1, 2}, CV_32FC1, layout,
                   true);
    transpose_case("singleton", {1, 3, 1, 2}, {2, 1, 3, 0}, CV_8UC1);
    transpose_case("rank5", {2, 1, 3, 2, 4}, {4, 2, 0, 3, 1}, CV_64FC1);
    transpose_case("rank10", {2, 1, 2, 1, 2, 1, 2, 1, 2, 3},
                   {9, 8, 7, 6, 5, 4, 3, 2, 1, 0}, CV_8UC1);
    for (int rank : supported_ranks()) {
        Shape order;
        for (int axis = rank - 1; axis >= 0; --axis) order.push_back(axis);
        transpose_case("rank" + std::to_string(rank), long_shape(rank), order,
                       CV_8UC1);
    }
    for (const Shape &order : std::vector<Shape>{
             {0, 1}, {0, 1, 2, 3}, {0, 1, 1}, {0, 1, 3}, {-1, 1, 2}})
        transpose_unchecked("(2,3,4) invalid order " + text(order), order,
                            rejected(check_failed),
                            [] { return make({2, 3, 4}, CV_8UC1); });
    transpose_empty_cases();
    gate->run("transposeND in-place (3,3,3)", layout, [] {
        cv::Mat value = make({3, 3, 3}, CV_8UC1);
        const cv::Mat source = value.clone();
        native_transpose(value, Shape{2, 1, 0}, value);
        return confirm(source, value, {3, 3, 3}, [](const Shape &i) {
            return Shape{i[2], i[1], i[0]};
        });
    });
}

#endif
