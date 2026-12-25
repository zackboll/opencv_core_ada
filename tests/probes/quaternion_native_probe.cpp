// CORE-QUAT-001 independent native quaternion probe.
//
// Uses only installed OpenCV (no production shim) to record the native
// cv::Quat behavior that the Ada binding relies on or deliberately corrects,
// for the linked OpenCV release. Expected rotation results are independent
// hand values (textbook 90-degree rotations, Hamilton basis products), not
// values produced by the shim. Output lines are "name|value" so reports
// from different releases can be diffed.
//
// On OpenCV < 4.5.1, <opencv2/core/quaternion.hpp> does not exist; the probe
// records "quaternion|unavailable" and exits 0 so the feature-unavailable
// lane is captured as evidence rather than as a build failure.
#include <opencv2/core.hpp>
#include <opencv2/core/version.hpp>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

#if CV_VERSION_MAJOR > 4 ||                                                  \
    (CV_VERSION_MAJOR == 4 &&                                                \
     (CV_VERSION_MINOR > 5 ||                                                \
      (CV_VERSION_MINOR == 5 && CV_VERSION_REVISION >= 1)))
#define PROBE_HAS_QUATERNION 1
#include <opencv2/core/quaternion.hpp>
#else
#define PROBE_HAS_QUATERNION 0
#endif

static int failures = 0;

#if PROBE_HAS_QUATERNION
static void expect(bool condition, const std::string &name) {
    std::printf("%s|%s\n", name.c_str(), condition ? "ok" : "FAIL");
    if (!condition) ++failures;
}

template <typename T> static bool close(T a, T b, T tolerance) {
    return std::fabs(a - b) <= tolerance;
}

template <typename T>
static bool close(const cv::Quat<T> &a, const cv::Quat<T> &b, T tolerance) {
    return close(a.w, b.w, tolerance) && close(a.x, b.x, tolerance) &&
           close(a.y, b.y, tolerance) && close(a.z, b.z, tolerance);
}

template <typename T>
static bool close(const cv::Vec<T, 3> &a, const cv::Vec<T, 3> &b,
                  T tolerance) {
    return close(a[0], b[0], tolerance) && close(a[1], b[1], tolerance) &&
           close(a[2], b[2], tolerance);
}

template <typename T> static std::string precision() {
    return sizeof(T) == sizeof(float) ? "f32_" : "f64_";
}

template <typename F> static bool throws_cv(F f) {
    try {
        f();
    } catch (const cv::Exception &) {
        return true;
    }
    return false;
}

// Native contract the binding relies on, for one precision.
template <typename T> static void relied_upon(T tolerance) {
    using Q = cv::Quat<T>;
    using V = cv::Vec<T, 3>;
    using M = cv::Matx<T, 3, 3>;
    const T half_pi = static_cast<T>(CV_PI / 2.0);
    const std::string p = precision<T>();

    // Hamilton basis: i * j = k, j * i = -k.
    const Q i(0, 1, 0, 0), j(0, 0, 1, 0);
    expect(close(i * j, Q(0, 0, 0, 1), tolerance), p + "hamilton_ij_k");
    expect(close(j * i, Q(0, 0, 0, -1), tolerance), p + "hamilton_ji_minus_k");

    // Active right-handed rotations about each axis, column vectors.
    const V x(1, 0, 0), y(0, 1, 0), z(0, 0, 1);
    const Q about_z = Q::createFromAngleAxis(half_pi, z);
    const Q about_x = Q::createFromAngleAxis(half_pi, x);
    const Q about_y = Q::createFromAngleAxis(half_pi, y);
    expect(close(V(about_z.toRotMat3x3() * x), y, tolerance), p + "rot_z_x_to_y");
    expect(close(V(about_x.toRotMat3x3() * y), z, tolerance), p + "rot_x_y_to_z");
    expect(close(V(about_y.toRotMat3x3() * z), x, tolerance), p + "rot_y_z_to_x");
    const M rz = about_z.toRotMat3x3();
    expect(close(rz(0, 1), T(-1), tolerance) && close(rz(1, 0), T(1), tolerance),
           p + "matrix_column_vector_layout");

    // Composition: X * Z applies Z first, carrying x to z.
    expect(close(V((about_x * about_z).toRotMat3x3() * x), z, tolerance),
           p + "compose_right_factor_first");

    // Inverse, conjugate, normalize, norm.
    const Q q4(1, 2, -3, 4);
    expect(close(q4 * q4.inv(), Q(1, 0, 0, 0), tolerance), p + "inverse");
    expect(close(q4.conjugate(), Q(1, -2, 3, -4), T(0)), p + "conjugate");
    expect(close(q4.norm(), T(std::sqrt(30.0)), tolerance * T(10)), p + "norm");
    expect(close(q4.normalize().norm(), T(1), tolerance), p + "normalize");

    // q and -q give the same matrix.
    const Q q = Q::createFromAngleAxis(T(1.1), V(1, 1, 0));
    const M a = q.toRotMat3x3(), b = (-q).toRotMat3x3();
    bool same = true;
    for (int k = 0; k < 9; ++k)
        same = same && close(a.val[k], b.val[k], tolerance);
    expect(same, p + "negated_same_matrix");

    // Native rejections the binding translates into OpenCV_Error.
    expect(throws_cv([] { Q(0, 0, 0, 0).normalize(); }), p + "zero_normalize_throws");
    expect(throws_cv([] { Q(0, 0, 0, 0).inv(); }), p + "zero_inverse_throws");
    expect(throws_cv([] { Q(0, 0, 0, 0).toRotMat3x3(); }), p + "zero_matrix_throws");
    expect(throws_cv([] { Q::createFromAngleAxis(T(1), V(0, 0, 0)); }),
           p + "zero_axis_throws");

    // Native exp() keeps sub-epsilon rotation vectors (used by the shim).
    const Q e = Q(0, T(0.5e-7), 0, 0).exp();
    expect(close(e.x, T(0.5e-7), T(1e-12)), p + "exp_small");
}

// Native behavior the binding corrects. Recorded rather than asserted,
// because it differs between releases; the report is the evidence.
template <typename T> static void corrected() {
    using Q = cv::Quat<T>;
    using V = cv::Vec<T, 3>;
    const std::string p = precision<T>();
    auto record = [&](const char *what, double value) {
        std::printf("%s%s|%.17g\n", p.c_str(), what, value);
    };
    record("native_torotvec_identity_x", Q(1, 0, 0, 0).toRotVec()[0]);
    record("native_torotvec_angle_1e-4_x",
           Q::createFromAngleAxis(T(1e-4), V(1, 0, 0)).toRotVec()[0]);
    record("native_createfromrvec_1e-7_x",
           Q::createFromRvec(V(T(1e-7), 0, 0)).x);
    record("native_createfromrotmat_identity_w",
           Q::createFromRotMat(cv::Matx<T, 3, 3>::eye()).w);
    const Q start(1, 0, 0, 0);
    const Q finish = -Q::createFromAngleAxis(T(CV_PI / 2), V(0, 0, 1));
    record("native_nlerp_negative_dot_t0_w", Q::nlerp(start, finish, 0).w);
    // CORE-QUAT-001-R1: sums of squares of finite components that leave the
    // range. A native rejection is recorded as nan.
    auto attempt = [&](const char *what, auto compute) {
        double value = 0;
        try {
            value = compute();
        } catch (const cv::Exception &) {
            value = std::nan("");
        }
        record(what, value);
    };
    const T huge = static_cast<T>(sizeof(T) == sizeof(float) ? 1e30 : 1e200);
    const T tiny = static_cast<T>(sizeof(T) == sizeof(float) ? 1e-30 : 1e-200);
    const Q big(huge, 0, 0, huge);
    attempt("native_huge_normalize_w",
            [&] { return double(big.normalize().w); });
    attempt("native_huge_rotmat_r00",
            [&] { return double(big.toRotMat3x3()(0, 0)); });
    attempt("native_huge_inverse_w", [&] { return double(big.inv().w); });
    attempt("native_huge_norm", [&] { return double(big.norm()); });
    attempt("native_tiny_norm",
            [&] { return double(Q(tiny, 0, 0, 0).norm()); });
    attempt("native_huge_axis_z", [&] {
        return double(Q::createFromAngleAxis(T(CV_PI / 2), V(0, 0, huge)).z);
    });
    attempt("native_tiny_rvec_z",
            [&] { return double(Q::createFromRvec(V(0, 0, tiny)).z); });
}
#endif

int main() {
    std::printf("opencv|%s\n", CV_VERSION);
#if PROBE_HAS_QUATERNION
    std::printf("quaternion|available\n");
    relied_upon<double>(1e-12);
    relied_upon<float>(1e-5f);
    corrected<double>();
    corrected<float>();
    // Quatd::slerp is used for both precisions; Quatf::slerp does not
    // compile on 4.5.1-4.7.
    const cv::Quatd q =
        cv::Quatd::createFromAngleAxis(0.9, cv::Vec3d(1, -2, 0.5));
    std::printf("f64_native_slerp_antipodal_w|%.17g\n",
                cv::Quatd::slerp(q, -q, 0.5).w);
    const cv::Quatd half = cv::Quatd::slerp(
        cv::Quatd(1, 0, 0, 0),
        cv::Quatd::createFromAngleAxis(CV_PI / 2, cv::Vec3d(0, 0, 1)), 0.5,
        cv::QUAT_ASSUME_NOT_UNIT, false);
    expect(close(half,
                 cv::Quatd::createFromAngleAxis(CV_PI / 4, cv::Vec3d(0, 0, 1)),
                 1e-12),
           "f64_slerp_halfway_45");
#else
    std::printf("quaternion|unavailable\n");
#endif
    std::printf("failures|%d\n", failures);
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
