// CORE-AFFINE-001 independent native probe: installed OpenCV only, no shim.
//
// Asserts, against hand-computed values, the native cv::Affine3 contract the
// binding relies on, and records (without asserting) the native behaviors
// that motivate its corrections. Built and run by
// scripts/run_affine_probes.sh.
#include <opencv2/core.hpp>
#include <opencv2/core/affine.hpp>

#define PROBE_HAS_QUATERNION                                                  \
    (CV_VERSION_MAJOR > 4 ||                                                  \
     (CV_VERSION_MAJOR == 4 &&                                                \
      (CV_VERSION_MINOR > 5 ||                                                \
       (CV_VERSION_MINOR == 5 && CV_VERSION_REVISION >= 1))))
#if PROBE_HAS_QUATERNION
#include <opencv2/core/quaternion.hpp>
#endif

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>

static int checks = 0;

static void check(bool value, const char *precision, const char *message) {
    ++checks;
    if (!value) {
        std::printf("FAIL %s %s\n", precision, message);
        std::exit(1);
    }
}

template <typename T, int N>
static bool near(const cv::Vec<T, N> &a, const cv::Vec<T, N> &b, double tol) {
    return cv::norm(a - b, cv::NORM_INF) <= tol;
}

template <typename T, int M, int N>
static bool near(const cv::Matx<T, M, N> &a, const cv::Matx<T, M, N> &b,
                 double tol) {
    return cv::norm(a - b, cv::NORM_INF) <= tol;
}

// Construction, application, composition order and general linear parts.
template <typename T> static void geometry(const char *p, double tol) {
    using A = cv::Affine3<T>;
    using M3 = cv::Matx<T, 3, 3>;
    using M4 = cv::Matx<T, 4, 4>;
    using V = cv::Vec<T, 3>;
    const T half_pi = static_cast<T>(CV_PI / 2);
    const V x(1, 0, 0), zero(0, 0, 0);

    check(A::Identity().matrix == M4::eye() && A().matrix == M4::eye(), p,
          "identity");

    const A shift(M3::eye(), V(1, 2, 3));
    check(shift * V(10, 20, 30) == V(11, 22, 33), p, "pure translation");
    check(shift.matrix(0, 3) == 1 && shift.matrix(1, 3) == 2 &&
              shift.matrix(2, 3) == 3 && shift.matrix(3, 0) == 0 &&
              shift.matrix(3, 3) == 1,
          p, "translation is column 3; row 3 is 0 0 0 1");

    const A turn(V(0, 0, half_pi), zero);
    check(near(turn * x, V(0, 1, 0), tol), p,
          "+90 degrees about Z carries X to Y");
    check(near(turn.linear(), M3(0, -1, 0, 1, 0, 0, 0, 0, 1), tol), p,
          "column-vector rotation matrix layout");
    const A both(V(0, 0, half_pi), V(5, 0, 0));
    check(near(both * x, V(5, 1, 0), tol), p, "rotation then translation");

    // Product order: in (A * B) * p, B is applied first.
    const A product = shift * turn;
    const A reverse = turn * shift;
    check(near(product * x, V(1, 3, 3), tol), p, "A * B applies B first");
    check(near(reverse * x, V(-2, 2, 3), tol), p, "B * A applies A first");
    check(product.matrix == shift.matrix * turn.matrix, p,
          "operator* is the matrix product");
    check(product.matrix == turn.concatenate(shift).matrix, p,
          "concatenate(other) is other * this");

    // Nonuniform scale plus shear.
    const M3 general(2, 1, 0, 0, 3, 0, 0, 0, 4);
    const A g(general, V(1, 1, 1));
    check(g * V(1, 1, 1) == V(4, 4, 5), p, "nonuniform scale and shear");
    check(g.linear() == general && g.translation() == V(1, 1, 1), p,
          "extraction returns a general linear part unchanged");
    check(g.translate(V(1, 2, 3)).translation() == V(2, 3, 4) &&
              g.translate(V(1, 2, 3)).linear() == general,
          p, "translate adds in the destination frame");
    check(near(g.rotate(turn.linear()).matrix,
               (A(turn.linear(), zero) * g).matrix, tol),
          p, "rotate(R) is (R, 0) * this");

#if PROBE_HAS_QUATERNION
    const cv::Quat<T> q =
        cv::Quat<T>::createFromAngleAxis(half_pi, V(0, 0, 1));
    check(near(A(q.toRotMat3x3(), V(5, 0, 0)).matrix, both.matrix, tol), p,
          "quaternion matrix agrees with rotation vector");
    check(A(q.toRotMat3x3(), zero).matrix ==
              A((-q).toRotMat3x3(), zero).matrix,
          p, "q and -q give one transformation");
#endif
}

// Inversion, singular and non-finite behavior.
template <typename T> static void numerics(const char *p, double tol) {
    using A = cv::Affine3<T>;
    using M3 = cv::Matx<T, 3, 3>;
    using M4 = cv::Matx<T, 4, 4>;
    using V = cv::Vec<T, 3>;
    const V x(1, 0, 0), zero(0, 0, 0);

    const A g(M3(2, 1, 0, 0, 3, 0, 0, 0, 4), V(1, 1, 1));
    const A inverse = g.inv(cv::DECOMP_LU);
    check(near(inverse * (g * V(3, -2, 5)), V(3, -2, 5), tol * 8), p,
          "LU inverse round trip");
    check(inverse.matrix(3, 0) == 0 && inverse.matrix(3, 1) == 0 &&
              inverse.matrix(3, 2) == 0 && inverse.matrix(3, 3) == 1,
          p, "LU inverse keeps the affine row exactly");

    // Record why the binding does not use the default DECOMP_SVD method.
    const A distant(M3::eye(), V(T(1e8), 0, 0));
    std::printf("%s native_svd_inverse_t1e8_m33=%g lu_m33=%g\n", p,
                static_cast<double>(distant.inv().matrix(3, 3)),
                static_cast<double>(distant.inv(cv::DECOMP_LU).matrix(3, 3)));
    check(distant.inv(cv::DECOMP_LU).matrix(0, 3) == T(-1e8) &&
              distant.inv(cv::DECOMP_LU).matrix(3, 3) == 1,
          p, "LU inverse is independent of translation magnitude");

    // LU rejects a pivot below its absolute floor with an all-zero matrix.
    const A tiny(M3::eye() * (std::numeric_limits<T>::epsilon() / 4), zero);
    check(tiny.inv(cv::DECOMP_LU).matrix == M4::zeros(), p,
          "LU returns zeros for a sub-floor pivot");
    const A singular(M3(1, 0, 0, 0, 1, 0, 0, 0, 0), zero);
    check(singular.inv(cv::DECOMP_LU).matrix == M4::zeros(), p,
          "LU returns zeros for a singular matrix");

    // CORE-AFFINE-001-R1: LU overflows near the largest finite value. Recorded,
    // not asserted: h * inverse(0, 0) should be 0.5 and the y translation
    // should be -h.
    const T last = std::numeric_limits<T>::max();
    const A turned(M3(last, last, 0, -last, last, 0, 0, 0, last), zero);
    const A moved(M3(1, 1, 0, -1, 1, 0, 0, 0, 1), V(last, last, last));
    std::printf(
        "%s native_lu_max_linear_h_inv00=%g native_lu_max_translation_y=%g\n",
        p, static_cast<double>(turned.inv(cv::DECOMP_LU).matrix(0, 0) * last),
        static_cast<double>(moved.inv(cv::DECOMP_LU).matrix(1, 3)));

    cv::Matx31d w;
    cv::SVD::compute(cv::Matx33d(2, 0, 0, 0, 8, 0, 0, 0, 0.5), w);
    check(w(0) == 8 && w(1) == 2 && w(2) == 0.5, p,
          "singular values are returned largest first");

    const A bad(M3::eye(), V(std::numeric_limits<T>::quiet_NaN(), 0, 0));
    check(std::isnan(static_cast<double>((bad * x)[0])), p,
          "native arithmetic propagates NaN without raising");

    // rotate(Vec3) evaluates the rotation through Affine3f on all releases.
    const V r(T(0.1), T(0.2), T(0.3));
    const double drift = cv::norm(
        A::Identity().rotate(r).matrix - A(r, zero).matrix, cv::NORM_INF);
    std::printf("%s native_rotate_rvec_drift=%g\n", p, drift);
    check(A::Identity().rotate(A(r, zero).linear()).matrix ==
              A(r, zero).matrix,
          p, "rotate(Mat3) keeps the transform's precision");
}

int main() {
    std::printf("OpenCV %s affine native probe\n", CV_VERSION);
    geometry<float>("f32", 4e-6);
    geometry<double>("f64", 1e-12);
    numerics<float>("f32", 4e-6);
    numerics<double>("f64", 1e-12);
    std::printf("PASS %d checks quaternion_interop=%s\n", checks,
                PROBE_HAS_QUATERNION ? "checked" : "unavailable");
    return 0;
}
