// CORE-TENSOR-001 actual-shim cases, included only by tensor_shim_probe.cpp.
#ifndef TENSOR_SHIM_CASES_HPP
#define TENSOR_SHIM_CASES_HPP

static constexpr opencv_core_status invalid =
    OPENCV_CORE_ERROR_INVALID_ARGUMENT;
static constexpr opencv_core_status native_error = OPENCV_CORE_ERROR_OPENCV;

static void abi_contract() {
    require(opencv_core_tensor_available(OPENCV_CORE_TENSOR_TRANSPOSE) ==
                HAVE_TRANSPOSE_ND, "transpose availability");
    require(opencv_core_tensor_available(
                OPENCV_CORE_TENSOR_TRANSPOSE_ANY_LAYOUT) ==
                (PROBE_VERSION >= 50100), "any-layout availability");
    require(opencv_core_tensor_available(OPENCV_CORE_TENSOR_FLIP) ==
                HAVE_FLIP_ND, "flip availability");
    require(opencv_core_tensor_available(OPENCV_CORE_TENSOR_BROADCAST) ==
                HAVE_BROADCAST, "broadcast availability");
    require(opencv_core_tensor_available(-1) == 0 &&
                opencv_core_tensor_available(4) == 0, "unknown capability");
    const cv::Mat source = make({2, 3, 4}, CV_8UC1);
    const opencv_core_mat_handle input(source);
    for (const Call &call :
         {transpose({2, 1, 0}), flip(0), broadcast({2, 3, 4})}) {
        require(call(&input, nullptr) == invalid, "null output");
        opencv_core_mat_handle sentinel;
        opencv_core_mat_handle *out = &sentinel;
        require(call(nullptr, &out) == invalid && out == nullptr,
                "null source");
        reject("empty source", cv::Mat(), call, invalid);
        reject("zero extent", make({2, 0, 3}, CV_8UC1), call, invalid);
        reject("empty view", empty_view(), call, invalid);
    }
}

static void transpose_contract() {
    const cv::Mat source = make({2, 3, 4}, CV_8UC1);
    if (!HAVE_TRANSPOSE_ND) {
        reject("transpose unavailable", source, transpose({2, 1, 0}),
               native_error);
        return;
    }
    const auto permuted = [](const Shape &order) -> Map {
        return [=](const Shape &index) {
            Shape from(index.size());
            for (size_t i = 0; i < order.size(); ++i)
                from[static_cast<size_t>(order[i])] = index[i];
            return from;
        };
    };
    Shape order{0, 1, 2};
    do {
        Shape shape;
        for (int axis : order) shape.push_back(source.size[axis]);
        expect("transpose " + text(order), source, transpose(order), shape,
               permuted(order));
    } while (std::next_permutation(order.begin(), order.end()));
    const cv::Mat strided = make({2, 3, 4}, CV_32FC3, true);
    if (PROBE_VERSION >= 50100)
        expect("transpose strided C3", strided, transpose({2, 0, 1}),
               {4, 2, 3}, permuted({2, 0, 1}));
    else
        reject("transpose strided C3", strided, transpose({2, 0, 1}),
               native_error);
    for (const Shape &bad : std::vector<Shape>{
             {0, 1}, {0, 1, 2, 3}, {0, 1, 1}, {0, 1, 3}, {-1, 1, 2}})
        reject("transpose invalid " + text(bad), source, transpose(bad),
               native_error);
    reject("transpose no axes", source, transpose({}), invalid);
    reject("transpose 33 axes", source, transpose(Shape(33, 0)), invalid);
    reject("transpose null order", source,
           [](const opencv_core_mat_handle *in, opencv_core_mat_handle **out) {
               return opencv_core_mat_transpose_nd(in, 3, nullptr, out);
           }, invalid);
}

// Ranks 10, 11 and 32 where the release can store them. OpenCV 5 stores 10
// dimensions at most, and the shim must refuse a longer target before the
// native call.
static void rank_contract() {
    for (int rank : supported_ranks()) {
        const std::string name = " rank " + std::to_string(rank);
        const Shape shape = long_shape(rank);
        const cv::Mat source = make(shape, CV_8UC1);
        const size_t last = static_cast<size_t>(rank) - 1;
        if (HAVE_TRANSPOSE_ND) {
            Shape order, reversed(shape.rbegin(), shape.rend());
            for (int axis = rank - 1; axis >= 0; --axis) order.push_back(axis);
            expect("transpose" + name, source, transpose(order), reversed,
                   [](const Shape &index) {
                       return Shape(index.rbegin(), index.rend());
                   });
        }
        if (HAVE_FLIP_ND)
            expect("flip" + name, source, flip(rank - 1), shape,
                   [=](const Shape &index) {
                       Shape from(index);
                       from[last] = shape[last] - 1 - index[last];
                       return from;
                   });
        if (HAVE_BROADCAST)
            expect("broadcast" + name, make({1, 3}, CV_8UC1),
                   broadcast(shape), shape, [=](const Shape &index) {
                       return Shape{0, index[last]};
                   });
    }
    for (int rank : {11, 32})
        if (HAVE_BROADCAST && rank > native_rank_limit)
            reject("broadcast above the native rank", make({1, 3}, CV_8UC1),
                   broadcast(long_shape(rank)), invalid);
}

static void flip_contract() {
    const cv::Mat source = make({2, 3, 4}, CV_8UC1);
    if (!HAVE_FLIP_ND) {
        reject("flip unavailable", source, flip(0), native_error);
        return;
    }
    for (int axis = 0; axis < 3; ++axis) {
        const size_t at = static_cast<size_t>(axis);
        const Map reversed = [=](const Shape &index) {
            Shape from(index);
            from[at] = Shape{2, 3, 4}[at] - 1 - index[at];
            return from;
        };
        expect("flip", source, flip(axis), {2, 3, 4}, reversed);
        expect("flip strided C3", make({2, 3, 4}, CV_32FC3, true), flip(axis),
               {2, 3, 4}, reversed);
    }
    reject("flip axis 3", source, flip(3), native_error);
    reject("flip axis -1", source, flip(-1), invalid);
}

static void broadcast_contract() {
    const cv::Mat scalar = make({1, 1}, CV_8UC1);
    if (!HAVE_BROADCAST) {
        reject("broadcast unavailable", scalar, broadcast({2, 3}),
               native_error);
        return;
    }
    expect("broadcast scalar", scalar, broadcast({2, 3, 4}), {2, 3, 4},
           [](const Shape &) { return Shape{0, 0}; });
    expect("broadcast middle", make({2, 1, 4}, CV_64FC1),
           broadcast({2, 3, 4}), {2, 3, 4},
           [](const Shape &i) { return Shape{i[0], 0, i[2]}; });
    expect("broadcast identity", make({2, 3}, CV_16SC1), broadcast({2, 3}),
           {2, 3}, same);
    reject("broadcast C2", make({1, 1}, CV_8UC2), broadcast({2, 3}),
           native_error);
    reject("broadcast incompatible", make({2, 3}, CV_8UC1),
           broadcast({2, 4}), native_error);
    const int large = std::numeric_limits<int>::max();
    for (const Shape &bad : std::vector<Shape>{
             {}, {0, 3}, {3, 0}, {-1, 3}, {large, 2}, {65536, 65536, 65536},
             {large, large, large, large}, Shape(33, 1)})
        reject("broadcast invalid " + text(bad), scalar, broadcast(bad),
               invalid);
    reject("broadcast null sizes", scalar,
           [](const opencv_core_mat_handle *in, opencv_core_mat_handle **out) {
               return opencv_core_mat_broadcast(in, 2, nullptr, out);
           }, invalid);
}

#endif
