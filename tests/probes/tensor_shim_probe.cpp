// CORE-TENSOR-001 actual-shim probe: C ABI contract, result parity against
// independent index arithmetic, ownership and rejection before allocation.
#include "../../cpp/opencv_core_shim.cpp"

#include "tensor_probe_support.hpp"

#include <algorithm>

static int failures = 0;
static int checks = 0;

static void require(bool condition, const std::string &message) {
    ++checks;
    if (condition) return;
    ++failures;
    std::printf("FAIL %s: %s\n", message.c_str(),
                opencv_core_last_error_message());
}

static int quiet(int, const char *, const char *, const char *, int, void *) {
    return 0;
}

using Call = std::function<opencv_core_status(const opencv_core_mat_handle *,
                                              opencv_core_mat_handle **)>;

static void expect(const std::string &name, const cv::Mat &source,
                   const Call &call, const Shape &shape, const Map &origin) {
    const cv::Mat before = source.clone();
    opencv_core_mat_handle *out = nullptr;
    {
        const opencv_core_mat_handle input(source);
        const opencv_core_status status = call(&input, &out);
        require(status == OPENCV_CORE_OK && out != nullptr, name);
    }
    if (out == nullptr) return;
    // The source handle is gone; the result must own its storage.
    require(verify(source, out->value, shape, origin) ==
                "ok continuous=1 shares=0", name + " result");
    out->value.setTo(cv::Scalar::all(0));
    require(verify(before, source, shape_of(source), same) ==
                (source.isContinuous() ? "ok continuous=1 shares=0"
                                       : "ok continuous=0 shares=0"),
            name + " source unchanged");
    opencv_core_mat_destroy(out);
}

static void reject(const std::string &name, const cv::Mat &source,
                   const Call &call, opencv_core_status expected) {
    const opencv_core_mat_handle input(source);
    opencv_core_mat_handle sentinel;
    opencv_core_mat_handle *out = &sentinel;
    const opencv_core_status status = call(&input, &out);
    require(status == expected && out == nullptr, name);
    require(opencv_core_last_error_message()[0] != '\0', name + " message");
}

static Call transpose(const Shape &order) {
    return [=](const opencv_core_mat_handle *in, opencv_core_mat_handle **out) {
        return opencv_core_mat_transpose_nd(
            in, static_cast<int32_t>(order.size()), order.data(), out);
    };
}

static Call flip(int axis) {
    return [=](const opencv_core_mat_handle *in, opencv_core_mat_handle **out) {
        return opencv_core_mat_flip_nd(in, axis, out);
    };
}

static Call broadcast(const Shape &target) {
    return [=](const opencv_core_mat_handle *in, opencv_core_mat_handle **out) {
        return opencv_core_mat_broadcast(
            in, static_cast<int32_t>(target.size()), target.data(), out);
    };
}

#include "tensor_shim_cases.hpp"

int main() {
    cv::redirectError(quiet);
    std::printf("opencv %s\n", CV_VERSION);
    abi_contract();
    transpose_contract();
    flip_contract();
    broadcast_contract();
    rank_contract();
    std::printf("tensor shim probe: %d checks, %d failures\n", checks,
                failures);
    return failures == 0 ? 0 : 1;
}
