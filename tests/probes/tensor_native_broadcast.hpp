// CORE-TENSOR-001 native flipND and broadcast cases, included only by
// tensor_native_probe.cpp on releases that declare both operations.
#ifndef TENSOR_NATIVE_BROADCAST_HPP
#define TENSOR_NATIVE_BROADCAST_HPP

#include "tensor_probe_support.hpp"

static void flip_case(const std::string &name, const Shape &shape, int axis,
                      int type, bool strided = false) {
    run("flipND " + name + " " + text(shape) + " axis " + std::to_string(axis),
        [=] {
            const cv::Mat source = make(shape, type, strided);
            cv::Mat result;
            cv::flipND(source, result, axis);
            const size_t at = static_cast<size_t>(
                axis < 0 ? axis + static_cast<int>(shape.size()) : axis);
            return verify(source, result, shape, [=](const Shape &index) {
                Shape from(index);
                from[at] = shape[at] - 1 - index[at];
                return from;
            });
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
        run("flipND zero-extent (2,0,3) axis " + std::to_string(axis), [=] {
            cv::Mat result;
            cv::flipND(make({2, 0, 3}, CV_8UC1), result, axis);
            return accepted(result);
        });
        run("flipND empty view (2,0,3) axis " + std::to_string(axis), [=] {
            cv::Mat result;
            cv::flipND(empty_view(), result, axis);
            return accepted(result);
        });
    }
    for (int axis = 0; axis < 5; ++axis)
        flip_case("rank5", {2, 1, 3, 2, 5}, axis, CV_64FC1);
    flip_case("2d", {3, 5}, 0, CV_8UC1);
    flip_case("2d", {3, 5}, 1, CV_8UC1);
    for (int axis : {-1, 3, -4})
        flip_case("signed-axis", {2, 3, 4}, axis, CV_8UC1);
    run("flipND default-empty", [] {
        cv::Mat result;
        cv::flipND(cv::Mat(), result, 0);
        return accepted(result);
    });
}

// A Mat header, because a vector is ambiguous with the 5.x MatShape overload.
static void native_broadcast(const cv::Mat &source, Shape target,
                             cv::Mat &result) {
    const cv::Mat shape(1, static_cast<int>(target.size()), CV_32S,
                        target.data());
    cv::broadcast(source, shape, result);
}

static void broadcast_case(const std::string &name, const Shape &shape,
                           const Shape &target, int type,
                           bool strided = false) {
    run("broadcast " + name + " " + text(shape) + " to " + text(target), [=] {
        const cv::Mat source = make(shape, type, strided);
        cv::Mat result;
        native_broadcast(source, target, result);
        const size_t added = target.size() - shape.size();
        return verify(source, result, target, [=](const Shape &index) {
            Shape from(shape.size());
            for (size_t i = 0; i < shape.size(); ++i)
                from[i] = shape[i] == 1 ? 0 : index[i + added];
            return from;
        });
    });
}

static void broadcast_rejection(const Shape &shape, const Shape &target) {
    run("broadcast unchecked " + text(shape) + " to " + text(target), [=] {
        cv::Mat result;
        native_broadcast(shape.empty() ? cv::Mat() : make(shape, CV_8UC1),
                         target, result);
        return accepted(result);
    });
}

static void broadcast_cases() {
    for (int depth = CV_8U; depth <= CV_16F; ++depth) {
        const std::string name = "depth" + std::to_string(depth);
        broadcast_case(name, {2, 1, 4}, {2, 3, 4}, CV_MAKETYPE(depth, 1));
        broadcast_case(name, {1, 1}, {2, 3, 4}, CV_MAKETYPE(depth, 1));
    }
    // Every singleton mask of (2,3,4), from identity to full expansion.
    for (int mask = 0; mask < 8; ++mask)
        broadcast_case("mask", {(mask & 1) ? 1 : 2, (mask & 2) ? 1 : 3,
                                (mask & 4) ? 1 : 4}, {2, 3, 4}, CV_32SC1);
    broadcast_case("trailing-one", {1, 1}, {3, 1}, CV_8UC1);
    broadcast_case("trailing-one", {1, 1}, {1, 3}, CV_8UC1);
    broadcast_case("trailing-one", {1, 1, 1}, {2, 3, 1}, CV_8UC1);
    broadcast_case("trailing-one", {1, 3, 1}, {2, 3, 1}, CV_8UC1);
    broadcast_case("rank", {3, 4}, {2, 3, 4}, CV_8UC1);
    broadcast_case("rank", {3, 1}, {2, 3, 4}, CV_8UC1);
    broadcast_case("rank", {3, 4}, {1, 1, 3, 4}, CV_8UC1);
    broadcast_case("rank5", {2, 1, 3, 1, 2}, {2, 4, 3, 2, 2}, CV_64FC1);
    broadcast_case("strided", {2, 1, 4}, {2, 3, 4}, CV_8UC1, true);
    broadcast_case("strided-identity", {2, 3, 4}, {2, 3, 4}, CV_8UC1, true);
    broadcast_case("C2", {2, 1, 4}, {2, 3, 4}, CV_8UC2);
    broadcast_case("C3", {1, 1}, {2, 3}, CV_8UC3);
    for (const Shape &target : std::vector<Shape>{
             {2, 3, 5}, {1, 3, 4}, {3, 4}, {4}, {2, 0, 4}, {2, -1, 4}, {}})
        broadcast_rejection({2, 3, 4}, target);
    for (const Shape &target : std::vector<Shape>{{0, 3}, {3, 0}, {-1, 3}})
        broadcast_rejection({1, 1}, target);
    broadcast_rejection({}, {2, 3});
    broadcast_rejection({2, 0, 3}, {2, 0, 3});
}

#endif
