// CORE-QUAT-001 actual-shim C ABI parity and sanitizer control.
//
// Compiles the production shim translation unit (as the compat-510 and
// numerical-norms probes do) and exercises the exported quaternion
// functions through the C ABI: null-pointer rejection, output
// initialization on failure, exception translation, bit parity with native
// cv::Quat results computed independently here, and each documented
// compatibility correction. Run natively and under ASan/UBSan by
// scripts/run_quaternion_probes.sh.
#include "../../cpp/opencv_core_shim.cpp"

#include <cmath>
#include <cstring>
#include <iostream>
#include <limits>
#include <stdexcept>

static int checks = 0;

static void check(bool value, const char *message) {
    ++checks;
    if (!value) throw std::runtime_error(message);
}

#if OPENCV_CORE_SHIM_HAS_QUATERNION
static bool near(double a, double b, double tolerance) {
    return std::fabs(a - b) <= tolerance;
}

template <typename Q> static bool near(const Q &a, const Q &b, double tol) {
    // The double casts keep Float32 members on the scalar overload.
    return near(double(a.w), double(b.w), tol) &&
           near(double(a.x), double(b.x), tol) &&
           near(double(a.y), double(b.y), tol) &&
           near(double(a.z), double(b.z), tol);
}
#endif

// Null pointers and output initialization hold on every release, including
// the feature-unavailable build.
static void abi_contract() {
    opencv_core_float64_quaternion q{1, 0, 0, 0};
    opencv_core_float64_quaternion out{9, 9, 9, 9};
    check(opencv_core_float64_quaternion_add(&q, &q, nullptr) ==
              OPENCV_CORE_ERROR_INVALID_ARGUMENT,
          "null out rejected");
    check(opencv_core_float64_quaternion_add(nullptr, &q, &out) ==
                  OPENCV_CORE_ERROR_INVALID_ARGUMENT &&
              out.w == 0 && out.x == 0 && out.y == 0 && out.z == 0,
          "null left rejected, out zeroed");
    opencv_core_float32_vec3 vout{9, 9, 9};
    check(opencv_core_float32_quaternion_rotate(nullptr, nullptr, &vout) ==
                  OPENCV_CORE_ERROR_INVALID_ARGUMENT &&
              vout.component_0 == 0,
          "null rotate operands rejected, out zeroed");
    check(opencv_core_float64_quaternion_slerp(&q, nullptr, 0.5, &out) ==
              OPENCV_CORE_ERROR_INVALID_ARGUMENT,
          "null slerp finish rejected");
    double norm = 9;
    check(opencv_core_float64_quaternion_norm(nullptr, &norm) ==
                  OPENCV_CORE_ERROR_INVALID_ARGUMENT &&
              norm == 0,
          "null norm value rejected, out zeroed");
}

#if OPENCV_CORE_SHIM_HAS_QUATERNION
using Q64 = opencv_core_float64_quaternion;
using Q32 = opencv_core_float32_quaternion;

static Q64 abi(const cv::Quatd &q) { return Q64{q.w, q.x, q.y, q.z}; }

static void native_parity() {
    const cv::Quatd a = cv::Quatd::createFromAngleAxis(0.7, cv::Vec3d(1, 2, 3));
    const cv::Quatd b(0.3, -0.2, 0.9, -0.1);
    const Q64 ca = abi(a), cb = abi(b);
    Q64 out{};
    check(opencv_core_float64_quaternion_multiply(&ca, &cb, &out) ==
                  OPENCV_CORE_OK &&
              near(out, abi(a * b), 0),
          "multiply bit parity with native operator*");
    check(opencv_core_float64_quaternion_inverse(&cb, &out) == OPENCV_CORE_OK &&
              near(out, abi(b.inv()), 0),
          "inverse bit parity");
    opencv_core_float64_matx33 m{};
    check(opencv_core_float64_quaternion_to_rotation_matrix(&cb, &m) ==
              OPENCV_CORE_OK,
          "to matrix");
    const cv::Matx33d native = b.toRotMat3x3();
    for (int k = 0; k < 9; ++k)
        check(m.values[k] == native.val[k], "row-major matrix bit parity");
    const opencv_core_float64_vec3 v{0.25, -1.5, 2.0};
    opencv_core_float64_vec3 rv{};
    check(opencv_core_float64_quaternion_rotate(&cb, &v, &rv) == OPENCV_CORE_OK,
          "rotate");
    const cv::Vec3d nv = native * cv::Vec3d(0.25, -1.5, 2.0);
    check(rv.component_0 == nv[0] && rv.component_1 == nv[1] &&
              rv.component_2 == nv[2],
          "rotate bit parity with toRotMat3x3() * v");
    // Native exceptions become OPENCV_CORE_ERROR_OPENCV with zeroed output.
    const Q64 zero{0, 0, 0, 0};
    out = Q64{9, 9, 9, 9};
    check(opencv_core_float64_quaternion_normalize(&zero, &out) ==
                  OPENCV_CORE_ERROR_OPENCV &&
              out.w == 0 && std::strlen(opencv_core_last_error_message()) > 0,
          "zero normalize translated, diagnostic kept, out zeroed");
    const Q32 zero32{0, 0, 0, 0};
    Q32 out32{9, 9, 9, 9};
    check(opencv_core_float32_quaternion_inverse(&zero32, &out32) ==
                  OPENCV_CORE_ERROR_OPENCV &&
              out32.w == 0,
          "Float32 zero inverse translated");
    check(opencv_core_quaternion_available() == 1, "available");
}

static void corrections() {
    Q64 out{};
    // Identity and -identity rotation vectors are exactly zero.
    for (double w : {1.0, -1.0, 3.0}) {
        const Q64 id{w, 0, 0, 0};
        opencv_core_float64_vec3 r{9, 9, 9};
        check(opencv_core_float64_quaternion_to_rotation_vector(&id, &r) ==
                      OPENCV_CORE_OK &&
                  r.component_0 == 0 && r.component_1 == 0 &&
                  r.component_2 == 0,
              "identity rotation vector is zero");
    }
    // Small Float32 rotations keep their magnitude.
    const Q32 small32{1.0f, 0, 1.0e-6f, 0};
    opencv_core_float32_vec3 r32{};
    check(opencv_core_float32_quaternion_to_rotation_vector(&small32, &r32) ==
                  OPENCV_CORE_OK &&
              near(r32.component_1, 2.0e-6, 1e-12),
          "Float32 near-identity rotation vector");
    // Sub-epsilon rotation vectors are not rounded to identity.
    const opencv_core_float64_vec3 tiny{0, 0, 1e-8};
    check(opencv_core_float64_quaternion_from_rotation_vector(&tiny, &out) ==
                  OPENCV_CORE_OK &&
              near(out.z, 0.5e-8, 1e-20),
          "tiny rotation vector kept");
    // The identity matrix gives +identity.
    const opencv_core_float64_matx33 eye{{1, 0, 0, 0, 1, 0, 0, 0, 1}};
    check(opencv_core_float64_quaternion_from_rotation_matrix(&eye, &out) ==
                  OPENCV_CORE_OK &&
              out.w == 1,
          "identity matrix gives W = +1");
    // Antipodal slerp/nlerp stay at the start, never NaN.
    const Q64 start =
        abi(cv::Quatd::createFromAngleAxis(0.9, cv::Vec3d(1, -2, 0.5)));
    const Q64 neg{-start.w, -start.x, -start.y, -start.z};
    for (double t : {0.0, 0.5, 1.0}) {
        check(opencv_core_float64_quaternion_slerp(&start, &neg, t, &out) ==
                      OPENCV_CORE_OK &&
                  near(out, start, 1e-12),
              "antipodal slerp stays at start");
        check(opencv_core_float64_quaternion_nlerp(&start, &neg, t, &out) ==
                      OPENCV_CORE_OK &&
                  near(out, start, 1e-12),
              "antipodal nlerp stays at start");
    }
    // Float32 slerp works on every quaternion release.
    const Q32 s32{1, 0, 0, 0};
    const Q32 f32{static_cast<float>(std::sqrt(0.5)), 0, 0,
                  static_cast<float>(std::sqrt(0.5))};
    Q32 out32{};
    check(opencv_core_float32_quaternion_slerp(&s32, &f32, 0.5f, &out32) ==
                  OPENCV_CORE_OK &&
              near(out32.z, std::sin(CV_PI / 8), 1e-6),
          "Float32 slerp halfway");
}

// CORE-QUAT-001-R1: finite components whose sums of squares leave the range.
// (h, 0, 0, h) is a 90 degree rotation about Z for every h.
template <typename T, typename Q, typename V, typename M, typename Unary,
          typename Norm, typename Matrix, typename Rotate>
static void range(T huge, T tiny, Unary normalize, Unary inverse, Norm norm,
                  Matrix to_matrix, Rotate rotate) {
    const T root = std::sqrt(T(0.5));
    const T tolerance = sizeof(T) == sizeof(float) ? T(1e-6) : T(1e-12);
    const auto close = [tolerance](T value, T expected) {
        return std::fabs(value - expected) <= tolerance;
    };
    const Q big{huge, 0, 0, huge};
    Q out{};
    check(normalize(&big, &out) == OPENCV_CORE_OK &&
              near(out, Q{root, 0, 0, root}, tolerance),
          "huge normalize");
    check(inverse(&big, &out) == OPENCV_CORE_OK && out.w > 0 &&
              close(out.w * huge, T(0.5)) && out.z == -out.w,
          "huge inverse");
    T length = 0;
    check(norm(&big, &length) == OPENCV_CORE_OK &&
              close(length / huge, std::sqrt(T(2))),
          "huge norm");
    M matrix{};
    check(to_matrix(&big, &matrix) == OPENCV_CORE_OK &&
              close(matrix.values[0], 0) && close(matrix.values[3], 1),
          "huge matrix is the quarter turn, not the identity");
    const V x{1, 0, 0};
    V moved{};
    check(rotate(&big, &x, &moved) == OPENCV_CORE_OK &&
              close(moved.component_0, 0) && close(moved.component_1, 1),
          "huge rotate moves the vector");
    const Q small{T(3) * tiny, T(4) * tiny, 0, 0};
    check(norm(&small, &length) == OPENCV_CORE_OK &&
              std::fabs(length / tiny - T(5)) <= tolerance * 10,
          "tiny norm is not zero");
    out = Q{9, 9, 9, 9};
    check(normalize(&small, &out) == OPENCV_CORE_ERROR_OPENCV && out.w == 0,
          "tiny quaternion keeps the native rejection");
}

// Power-of-two rescaling is exact: values that native cv::Quat handles give
// bit-identical results even though the shim rescales them.
static void exact_rescaling() {
    const cv::Quatd q(3.0, -5.0, 7.0, 11.0);
    const Q64 cq = abi(q);
    Q64 out{};
    check(opencv_core_float64_quaternion_normalize(&cq, &out) ==
                  OPENCV_CORE_OK &&
              near(out, abi(q.normalize()), 0),
          "rescaled normalize bit parity");
    check(opencv_core_float64_quaternion_inverse(&cq, &out) == OPENCV_CORE_OK &&
              near(out, abi(q.inv()), 0),
          "rescaled inverse bit parity");
    double length = 0;
    check(opencv_core_float64_quaternion_norm(&cq, &length) ==
                  OPENCV_CORE_OK &&
              length == q.norm(),
          "rescaled norm bit parity");
    opencv_core_float64_matx33 m{};
    check(opencv_core_float64_quaternion_to_rotation_matrix(&cq, &m) ==
              OPENCV_CORE_OK,
          "rescaled matrix");
    const cv::Matx33d native = q.toRotMat3x3();
    for (int k = 0; k < 9; ++k)
        check(m.values[k] == native.val[k], "rescaled matrix bit parity");
}

static void extreme_construction() {
    Q32 out{};
    const opencv_core_float32_vec3 huge_axis{0, 0, 1e30f};
    check(opencv_core_float32_quaternion_from_axis_angle(
              static_cast<float>(CV_PI / 2), &huge_axis, &out) ==
                  OPENCV_CORE_OK &&
              near(out.z, std::sqrt(0.5), 1e-6),
          "huge axis");
    const opencv_core_float32_vec3 tiny_rotation{0, 0, 1e-30f};
    check(opencv_core_float32_quaternion_from_rotation_vector(
              &tiny_rotation, &out) == OPENCV_CORE_OK &&
              out.w == 1.0f && out.z == 0.5f * 1e-30f,
          "tiny rotation vector kept");
    const float last = std::numeric_limits<float>::max();
    const opencv_core_float32_vec3 unrepresentable{last, last, last};
    // The thick layer rejects every non-finite native result.
    check(opencv_core_float32_quaternion_from_rotation_vector(
              &unrepresentable, &out) == OPENCV_CORE_OK &&
              !std::isfinite(out.w),
          "unrepresentable angle is not published as a plausible value");
}

static void parity() {
    native_parity();
    corrections();
    range<float, Q32, opencv_core_float32_vec3, opencv_core_float32_matx33>(
        1e30f, 1e-30f, opencv_core_float32_quaternion_normalize,
        opencv_core_float32_quaternion_inverse,
        opencv_core_float32_quaternion_norm,
        opencv_core_float32_quaternion_to_rotation_matrix,
        opencv_core_float32_quaternion_rotate);
    range<double, Q64, opencv_core_float64_vec3, opencv_core_float64_matx33>(
        1e200, 1e-200, opencv_core_float64_quaternion_normalize,
        opencv_core_float64_quaternion_inverse,
        opencv_core_float64_quaternion_norm,
        opencv_core_float64_quaternion_to_rotation_matrix,
        opencv_core_float64_quaternion_rotate);
    exact_rescaling();
    extreme_construction();
}
#else
static void parity() {
    opencv_core_float32_quaternion q{1, 0, 0, 0}, out{9, 9, 9, 9};
    check(opencv_core_quaternion_available() == 0, "unavailable reported");
    check(opencv_core_float32_quaternion_multiply(&q, &q, &out) ==
                  OPENCV_CORE_ERROR_OPENCV &&
              out.w == 0 &&
              std::strstr(opencv_core_last_error_message(), "4.5.1") != nullptr,
          "unavailable operation reports OpenCV error");
}
#endif

int main() {
    try {
        abi_contract();
        parity();
    } catch (const std::exception &error) {
        std::cerr << "quaternion shim probe FAILED: " << error.what() << "\n";
        return 1;
    }
    std::cout << "quaternion shim probe: " << checks << " checks passed ("
              << CV_VERSION << ", quaternion "
              << (OPENCV_CORE_SHIM_HAS_QUATERNION ? "available" : "unavailable")
              << ")\n";
    return 0;
}
