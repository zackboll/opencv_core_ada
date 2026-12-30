// CORE-TENSOR-001 native flipND cases, included only by
// tensor_native_probe.cpp on releases that declare flipND (from 4.7).
#ifndef TENSOR_NATIVE_FLIP_HPP
#define TENSOR_NATIVE_FLIP_HPP

static void flip_case(const std::string &name, const Shape &shape, int axis,
                      int type, bool strided = false,
                      const Expected &expected = correct()) {
    gate->run("flipND " + name + " " + text(shape) + " axis " +
                  std::to_string(axis),
              expected, [=] {
        const cv::Mat source = make(shape, type, strided);
        cv::Mat result;
        cv::flipND(source, result, axis);
        const size_t at = static_cast<size_t>(
            axis < 0 ? axis + static_cast<int>(shape.size()) : axis);
        return confirm(source, result, shape, [=](const Shape &index) {
            Shape from(index);
            from[at] = shape[at] - 1 - index[at];
            return from;
        });
    });
}

static void flip_empty_cases(int axis) {
    const Expected expected =
        PROBE_VERSION >= 50000
            ? exactly("accepted dims=3 (2,0,3)")
            : defect("accepted dims=0 ()", "empty result loses its shape");
    gate->run("flipND zero-extent (2,0,3) axis " + std::to_string(axis),
              expected, [=] {
        cv::Mat result;
        cv::flipND(make({2, 0, 3}, CV_8UC1), result, axis);
        return accepted(result);
    });
    gate->run("flipND empty view (2,0,3) axis " + std::to_string(axis),
              expected, [=] {
        cv::Mat result;
        cv::flipND(empty_view(), result, axis);
        return accepted(result);
    });
}

static void flip_cases() {
    for (int axis = 0; axis < 3; ++axis) {
        for (int depth = CV_8U; depth <= CV_16F; ++depth)
            flip_case("depth" + std::to_string(depth), {2, 3, 4}, axis,
                      CV_MAKETYPE(depth, 1));
        for (int channels = 2; channels <= 5; ++channels)
            flip_case("C" + std::to_string(channels), {2, 3, 4}, axis,
                      CV_MAKETYPE(CV_16S, channels));
        flip_case("strided", {2, 3, 4}, axis, CV_32FC1, true);
        flip_case("strided-C3", {2, 3, 4}, axis, CV_32FC3, true);
        flip_case("singleton", {1, 1, 3}, axis, CV_8UC1);
        flip_case("strided-singleton", {1, 1, 3}, axis, CV_8UC1, true);
        flip_empty_cases(axis);
    }
    for (int axis = 0; axis < 5; ++axis)
        flip_case("rank5", {2, 1, 3, 2, 5}, axis, CV_64FC1);
    flip_case("2d", {3, 5}, 0, CV_8UC1);
    flip_case("2d", {3, 5}, 1, CV_8UC1);
    flip_case("signed-axis", {2, 3, 4}, -1, CV_8UC1);
    for (int axis : {3, -4})
        flip_case("signed-axis", {2, 3, 4}, axis, CV_8UC1, false,
                  rejected(check_failed));
    gate->run("flipND default-empty", rejected(check_failed), [] {
        cv::Mat result;
        cv::flipND(cv::Mat(), result, 0);
        return accepted(result);
    });
    for (int rank : supported_ranks())
        for (int axis : {0, rank - 1})
            flip_case("rank" + std::to_string(rank), long_shape(rank), axis,
                      CV_8UC1);
}

#endif
