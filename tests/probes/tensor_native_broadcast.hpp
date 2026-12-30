// CORE-TENSOR-001 native broadcast cases, included only by
// tensor_native_probe.cpp on releases that declare broadcast (from 4.9).
#ifndef TENSOR_NATIVE_BROADCAST_HPP
#define TENSOR_NATIVE_BROADCAST_HPP

// A Mat header, because a vector is ambiguous with the 5.x MatShape overload.
static void native_broadcast(const cv::Mat &source, Shape target,
                             cv::Mat &result) {
    const cv::Mat shape(1, static_cast<int>(target.size()), CV_32S,
                        target.data());
    cv::broadcast(source, shape, result);
}

static void broadcast_case(const std::string &name, const Shape &shape,
                           const Shape &target, int type,
                           const Expected &expected = correct(),
                           bool strided = false) {
    gate->run("broadcast " + name + " " + text(shape) + " to " + text(target),
              expected, [=] {
        const cv::Mat source = make(shape, type, strided);
        cv::Mat result;
        native_broadcast(source, target, result);
        const size_t added = target.size() - shape.size();
        return confirm(source, result, target, [=](const Shape &index) {
            Shape from(shape.size());
            for (size_t i = 0; i < shape.size(); ++i)
                from[i] = shape[i] == 1 ? 0 : index[i + added];
            return from;
        });
    });
}

static void broadcast_unchecked(const Shape &shape, const Shape &target,
                                const Expected &expected) {
    gate->run("broadcast unchecked " + text(shape) + " to " + text(target),
              expected, [=] {
        cv::Mat result;
        native_broadcast(shape.empty() ? cv::Mat() : make(shape, CV_8UC1),
                         target, result);
        return accepted(result);
    });
}

static void broadcast_rank_cases() {
    for (int rank : supported_ranks())
        broadcast_case("rank" + std::to_string(rank), {1, 3}, long_shape(rank),
                       CV_8UC1);
    for (int rank : {11, 32})
        if (rank > native_rank_limit)
            broadcast_unchecked({1, 3}, long_shape(rank),
                                rejected(assertion_failed));
}

static void broadcast_cases() {
    const bool five = PROBE_VERSION >= 50000;
    for (int depth = CV_8U; depth <= CV_16F; ++depth) {
        const std::string name = "depth" + std::to_string(depth);
        broadcast_case(name, {2, 1, 4}, {2, 3, 4}, CV_MAKETYPE(depth, 1));
        broadcast_case(name, {1, 1}, {2, 3, 4}, CV_MAKETYPE(depth, 1));
    }
    // Every singleton mask of (2,3,4), from identity to full expansion.
    for (int mask = 0; mask < 8; ++mask)
        broadcast_case("mask", {(mask & 1) ? 1 : 2, (mask & 2) ? 1 : 3,
                                (mask & 4) ? 1 : 4}, {2, 3, 4}, CV_32SC1);
    const Expected trailing =
        five ? correct()
             : defect(rejected(assertion_failed).outcome,
                      "expansion to a trailing extent of 1 is not supported");
    broadcast_case("trailing-one", {1, 1}, {3, 1}, CV_8UC1, trailing);
    broadcast_case("trailing-one", {1, 1}, {1, 3}, CV_8UC1);
    broadcast_case("trailing-one", {1, 1, 1}, {2, 3, 1}, CV_8UC1, trailing);
    broadcast_case("trailing-one", {1, 3, 1}, {2, 3, 1}, CV_8UC1, trailing);
    broadcast_case("rank", {3, 4}, {2, 3, 4}, CV_8UC1);
    broadcast_case("rank", {3, 1}, {2, 3, 4}, CV_8UC1);
    broadcast_case("rank", {3, 4}, {1, 1, 3, 4}, CV_8UC1);
    broadcast_case("rank5", {2, 1, 3, 1, 2}, {2, 4, 3, 2, 2}, CV_64FC1);
    const Expected refused = rejected(check_failed);
    broadcast_case("strided", {2, 1, 4}, {2, 3, 4}, CV_8UC1, refused, true);
    broadcast_case("strided-identity", {2, 3, 4}, {2, 3, 4}, CV_8UC1, refused,
                   true);
    broadcast_case("C2", {2, 1, 4}, {2, 3, 4}, CV_8UC2, refused);
    broadcast_case("C3", {1, 1}, {2, 3}, CV_8UC3, refused);
    for (const Shape &target : std::vector<Shape>{
             {2, 3, 5}, {1, 3, 4}, {3, 4}, {4}, {2, 0, 4}, {2, -1, 4}, {}})
        broadcast_unchecked({2, 3, 4}, target, refused);
    const Expected crash =
        defect(by_signal(SIGSEGV), "zero extent dereferences null storage");
    broadcast_unchecked({1, 1}, {0, 3},
                        five ? exactly("accepted dims=2 (0,3)") : crash);
    broadcast_unchecked({1, 1}, {3, 0},
                        five ? exactly("accepted dims=2 (3,0)") : crash);
    broadcast_unchecked({1, 1}, {-1, 3},
                        five ? defect("accepted dims=2 (-1,3)",
                                      "negative extent is accepted")
                             : rejected(assertion_failed));
    broadcast_unchecked({}, {2, 3}, refused);
    broadcast_unchecked({2, 0, 3}, {2, 0, 3},
                        exactly("accepted dims=3 (2,0,3)"));
    broadcast_rank_cases();
}

#endif
