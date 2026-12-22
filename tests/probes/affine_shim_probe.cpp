// CORE-AFFINE-001 actual-shim C ABI parity and sanitizer control.
//
// Compiles the production shim translation unit and exercises the exported
// affine functions through the C ABI: null-pointer rejection, output
// initialization on failure, exception translation, bit parity with native
// cv::Affine3 results computed independently here, and the two documented
// compatibility corrections. Run natively and under ASan/UBSan by
// scripts/run_affine_probes.sh.
#include "../../cpp/opencv_core_shim.cpp"

#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

static int checks = 0;

static void check(bool value, const char *message) {
    ++checks;
    if (!value) throw std::runtime_error(message);
}

template <typename M> static bool zeroed(const M &matrix) {
    for (auto value : matrix.values)
        if (value != 0) return false;
    return true;
}

template <typename M, typename T>
static bool same(const M &value, const cv::Affine3<T> &native) {
    for (int index = 0; index < 16; ++index)
        if (value.values[index] != native.matrix.val[index]) return false;
    return true;
}

template <typename M, typename T>
static M abi(const cv::Affine3<T> &native) {
    M result{};
    for (int index = 0; index < 16; ++index)
        result.values[index] = native.matrix.val[index];
    return result;
}

#define IS_INVALID(call) ((call) == OPENCV_CORE_ERROR_INVALID_ARGUMENT)

#define AFFINE_ABI_PROBE(P, M4, M3, V3)                                       \
    static void abi_contract_##P() {                                          \
        M4 value{};                                                           \
        check(P##_identity(&value) == OPENCV_CORE_OK, "identity");            \
        M4 out = value;                                                       \
        V3 v{1, 2, 3}, vout{9, 9, 9};                                         \
        M3 l{}, lout{};                                                       \
        check(IS_INVALID(P##_identity(nullptr)), "null identity out");        \
        check(IS_INVALID(P##_from_matrix(nullptr, &out)) && zeroed(out),      \
              "null matrix rejected, out zeroed");                            \
        check(IS_INVALID(P##_from_linear(&l, nullptr, &out)),                 \
              "null translation");                                            \
        check(IS_INVALID(P##_from_rotation_vector(nullptr, &v, &out)),        \
              "null rotation");                                               \
        check(IS_INVALID(P##_linear(nullptr, &lout)), "null linear source");  \
        check(IS_INVALID(P##_translation(nullptr, &vout)) &&                  \
                  vout.component_0 == 0,                                      \
              "null translation source, out zeroed");                         \
        out = value;                                                          \
        check(IS_INVALID(P##_multiply(&value, nullptr, &out)) && zeroed(out), \
              "null right operand, out zeroed");                              \
        check(IS_INVALID(P##_inverse(nullptr, &out)), "null inverse");        \
        check(IS_INVALID(P##_inverse(&value, nullptr)), "null inverse out");  \
        check(IS_INVALID(P##_transform_point(&value, nullptr, &vout)),        \
              "null point");                                                  \
        check(IS_INVALID(P##_transform_vector(&value, &v, nullptr)),          \
              "null vector out");                                             \
        check(IS_INVALID(P##_rotate_vector(&value, nullptr, &out)),           \
              "null rotate vector");                                          \
        check(IS_INVALID(P##_rotate_matrix(&value, nullptr, &out)),           \
              "null rotate matrix");                                          \
        check(IS_INVALID(P##_translate(nullptr, &v, &out)),                   \
              "null translate");                                              \
    }

AFFINE_ABI_PROBE(opencv_core_float32_affine3, opencv_core_float32_matx44,
                 opencv_core_float32_matx33, opencv_core_float32_vec3)
AFFINE_ABI_PROBE(opencv_core_float64_affine3, opencv_core_float64_matx44,
                 opencv_core_float64_matx33, opencv_core_float64_vec3)

#define AFFINE_PARITY_PROBE(T, P, M4, M3, V3)                                 \
    static void parity_##P() {                                                \
        using A = cv::Affine3<T>;                                             \
        const cv::Vec<T, 3> r(T(0.3), T(-0.2), T(0.5)), t(1, 2, 3);           \
        const cv::Matx<T, 3, 3> l(2, 1, 0, 0, 3, 0, T(0.5), 0, 4);            \
        const A a(r, t), b(l, t);                                             \
        const V3 cr{r[0], r[1], r[2]}, ct{t[0], t[1], t[2]}, cp{3, 4, 5};     \
        M3 cl{};                                                              \
        for (int index = 0; index < 9; ++index)                               \
            cl.values[index] = l.val[index];                                  \
        const M4 ca = abi<M4>(a), cb = abi<M4>(b);                            \
        M4 out{};                                                             \
        M3 lout{};                                                            \
        V3 vout{};                                                            \
        check(P##_from_matrix(&cb, &out) == OPENCV_CORE_OK && same(out, b),   \
              "from_matrix parity (row-major)");                              \
        check(P##_from_linear(&cl, &ct, &out) == OPENCV_CORE_OK &&            \
                  same(out, b),                                               \
              "from_linear parity");                                          \
        check(P##_from_rotation_vector(&cr, &ct, &out) == OPENCV_CORE_OK &&   \
                  same(out, a),                                               \
              "from_rotation_vector parity");                                 \
        check(P##_linear(&cb, &lout) == OPENCV_CORE_OK &&                     \
                  lout.values[1] == T(1) && lout.values[6] == T(0.5),         \
              "linear parity");                                               \
        check(P##_translation(&cb, &vout) == OPENCV_CORE_OK &&                \
                  vout.component_2 == T(3),                                   \
              "translation parity");                                          \
        check(P##_multiply(&ca, &cb, &out) == OPENCV_CORE_OK &&               \
                  same(out, a * b),                                           \
              "multiply is native left * right");                             \
        check(P##_inverse(&cb, &out) == OPENCV_CORE_OK &&                     \
                  same(out, b.inv(cv::DECOMP_LU)),                            \
              "inverse is native LU");                                        \
        const cv::Vec<T, 3> point = b * cv::Vec<T, 3>(3, 4, 5);               \
        check(P##_transform_point(&cb, &cp, &vout) == OPENCV_CORE_OK &&       \
                  vout.component_0 == point[0] &&                             \
                  vout.component_1 == point[1] &&                             \
                  vout.component_2 == point[2],                               \
              "transform_point parity");                                      \
        check(P##_transform_vector(&cb, &cp, &vout) == OPENCV_CORE_OK &&      \
                  vout.component_0 == T(10) && vout.component_1 == T(12) &&   \
                  vout.component_2 == T(21.5),                                \
              "transform_vector ignores translation");                        \
        check(P##_rotate_matrix(&cb, &cl, &out) == OPENCV_CORE_OK &&          \
                  same(out, b.rotate(l)),                                     \
              "rotate_matrix parity");                                        \
        check(P##_rotate_vector(&cb, &cr, &out) == OPENCV_CORE_OK &&          \
                  same(out, b.rotate(A(r, cv::Vec<T, 3>(0, 0, 0)).linear())), \
              "rotate_vector evaluates in the transform's precision");        \
        check(P##_translate(&cb, &ct, &out) == OPENCV_CORE_OK &&              \
                  same(out, b.translate(t)),                                  \
              "translate parity");                                            \
        const M4 singular = abi<M4>(A(cv::Matx<T, 3, 3>::zeros(), t));        \
        check(P##_inverse(&singular, &out) == OPENCV_CORE_OK && zeroed(out),  \
              "native LU failure is published as zeros");                     \
    }

AFFINE_PARITY_PROBE(float, opencv_core_float32_affine3,
                    opencv_core_float32_matx44, opencv_core_float32_matx33,
                    opencv_core_float32_vec3)
AFFINE_PARITY_PROBE(double, opencv_core_float64_affine3,
                    opencv_core_float64_matx44, opencv_core_float64_matx33,
                    opencv_core_float64_vec3)

// CORE-AFFINE-001-R1: inverses near the largest finite value. The linear part
// h * (1,1,0; -1,1,0; 0,0,1) has inverse (.5,-.5,0; .5,.5,0; 0,0,1) / h.
template <typename T, typename M4, typename Inverse>
static void inverse_range(Inverse inverse) {
    const T last = std::numeric_limits<T>::max();
    const T tolerance = sizeof(T) == sizeof(float) ? T(1e-6) : T(1e-12);
    const auto close = [tolerance](T value, T expected) {
        return std::fabs(value - expected) <= tolerance;
    };
    const M4 huge{{last, last, 0, 0, -last, last, 0, 0, 0, 0, last, 0,
                   0, 0, 0, 1}};
    M4 out{};
    check(inverse(&huge, &out) == OPENCV_CORE_OK &&
              close(out.values[0] * last, T(0.5)) &&
              close(out.values[1] * last, T(-0.5)) &&
              close(out.values[5] * last, T(0.5)) && out.values[15] == 1,
          "inverse of a near-overflow linear part");
    const M4 distant{{1, 1, 0, last, -1, 1, 0, last, 0, 0, 1, last,
                      0, 0, 0, 1}};
    check(inverse(&distant, &out) == OPENCV_CORE_OK && out.values[3] == 0 &&
              out.values[7] == -last && out.values[11] == -last &&
              out.values[15] == 1,
          "inverse with the largest translation");
    // Ordinary magnitudes are untouched, hence bit-identical to native.
    using A = cv::Affine3<T>;
    const A a(cv::Vec<T, 3>(T(0.3), T(-0.2), T(0.5)), cv::Vec<T, 3>(1, 2, 3));
    const M4 ordinary = abi<M4>(a);
    check(inverse(&ordinary, &out) == OPENCV_CORE_OK &&
              same(out, A(a.matrix.inv(cv::DECOMP_LU))),
          "ordinary inverse parity with native LU");
}

static void singular_values_contract() {
    const opencv_core_float64_matx33 l{{2, 0, 0, 0, 8, 0, 0, 0, 0.5}};
    opencv_core_float64_vec3 out{9, 9, 9};
    check(opencv_core_affine3_linear_singular_values(&l, &out) ==
                  OPENCV_CORE_OK &&
              out.component_0 == 8 && out.component_1 == 2 &&
              out.component_2 == 0.5,
          "singular values largest first");
    check(IS_INVALID(
              opencv_core_affine3_linear_singular_values(nullptr, &out)) &&
              out.component_0 == 0,
          "null singular value source, out zeroed");
}

// No affine operation throws for representable input, so the shared call
// wrapper's translation is exercised with an operation that does.
static void exception_translation() {
    const opencv_core_float64_matx44 in{};
    opencv_core_float64_matx44 out{{1}};
    const auto status = affine_call(
        &out,
        [](const opencv_core_float64_matx44 &) -> opencv_core_float64_matx44 {
            CV_Error(cv::Error::StsError, "probe failure");
        },
        &in);
    check(status == OPENCV_CORE_ERROR_OPENCV && zeroed(out) &&
              std::string(opencv_core_last_error_message())
                      .find("probe failure") != std::string::npos,
          "cv::Exception translated, out zeroed");
}

int main() {
    try {
        static_assert(sizeof(opencv_core_float32_matx44) == 64, "abi");
        static_assert(sizeof(opencv_core_float64_matx44) == 128, "abi");
        abi_contract_opencv_core_float32_affine3();
        abi_contract_opencv_core_float64_affine3();
        parity_opencv_core_float32_affine3();
        parity_opencv_core_float64_affine3();
        singular_values_contract();
        inverse_range<float, opencv_core_float32_matx44>(
            opencv_core_float32_affine3_inverse);
        inverse_range<double, opencv_core_float64_matx44>(
            opencv_core_float64_affine3_inverse);
        exception_translation();
    } catch (const std::exception &error) {
        std::cerr << "FAIL " << error.what() << "\n";
        return 1;
    }
    std::cout << "PASS " << checks << " affine actual-shim checks OpenCV "
              << CV_VERSION << "\n";
    return 0;
}
