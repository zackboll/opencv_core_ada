// Build the actual production translation unit, with or without sanitizers.
#include "../../cpp/opencv_core_shim.cpp"
#include <iostream>

static void check(bool value, const char *message) {
    if (!value) throw std::runtime_error(message);
}

template<class T, class D, class V>
static void check_abi(opencv_core_status (*evaluate)(int32_t, const D*, const D*, T, D*),
                      opencv_core_status (*translation)(const D*, V*)) {
    const D identity{{1, 0, 0, 0}, {0, 0, 0, 0}};
    const D pose{{1, 0, 0, 0}, {0, 0.5, 1, 1.5}};
    const D zero{};
    D out = pose;
    V v{1, 2, 3};
    check(evaluate(OPENCV_CORE_DQ_ADD, nullptr, &pose, 0, &out) ==
              OPENCV_CORE_ERROR_INVALID_ARGUMENT && out.real.w == 0 && out.dual.y == 0,
          "null operand must zero output");
    check(evaluate(OPENCV_CORE_DQ_ADD, &pose, &pose, 0, nullptr) ==
              OPENCV_CORE_ERROR_INVALID_ARGUMENT, "null output");
    check(translation(nullptr, &v) == OPENCV_CORE_ERROR_INVALID_ARGUMENT &&
              v.component_0 == 0 && v.component_1 == 0 && v.component_2 == 0,
          "null translation operand");
    if (!opencv_core_dualquat_available()) {
        check(evaluate(OPENCV_CORE_DQ_ADD, &pose, &pose, 0, &out) ==
                  OPENCV_CORE_ERROR_OPENCV && out.real.w == 0 && out.dual.y == 0,
              "unavailable ABI");
        return;
    }
    check(evaluate(OPENCV_CORE_DQ_NORMALIZE, &zero, &zero, 0, &out) ==
              OPENCV_CORE_ERROR_OPENCV && out.real.w == 0 && out.dual.y == 0,
          "native OpenCV exception contained");
    check(evaluate(-1, &pose, &pose, 0, &out) == OPENCV_CORE_ERROR_STD &&
              out.real.w == 0 && out.dual.y == 0, "invalid dispatch contained");
    check(evaluate(OPENCV_CORE_DQ_SCLERP, &identity, &pose, T(0.5), &out) == OPENCV_CORE_OK,
          "native ScLERP");
    check(translation(&out, &v) == OPENCV_CORE_OK && v.component_0 == T(0.5) &&
              v.component_1 == T(1) && v.component_2 == T(1.5), "native half-translation");
}

int main() {
    check_abi(opencv_core_float32_dualquat_evaluate, opencv_core_float32_dualquat_translation);
    check_abi(opencv_core_float64_dualquat_evaluate, opencv_core_float64_dualquat_translation);
    std::cout << "DUALQUAT_SHIM_PASS OpenCV " << CV_VERSION << '\n';
}
