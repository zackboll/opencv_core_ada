// Independent audit of the installed OpenCV DualQuat implementation.
#include <opencv2/core.hpp>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <type_traits>

#if __has_include(<opencv2/core/dualquaternion.hpp>)
#include <opencv2/core/dualquaternion.hpp>

static void check(bool condition, const char *message)
{
    if (!condition)
        throw std::runtime_error(message);
}

template<class T, int N>
static bool finite(const cv::Vec<T, N>& value)
{
    for (int i = 0; i < N; ++i)
        if (!std::isfinite(value[i]))
            return false;
    return true;
}

template<class T>
static void audit()
{
    using D = cv::DualQuat<T>;
    using Q = cv::Quat<T>;
    using V = cv::Vec<T, 3>;
    constexpr auto unit = cv::QUAT_ASSUME_UNIT;
    const T epsilon = std::is_same<T, float>::value ? T(2e-5) : T(1e-12);
    const V axis(0, 0, 1), offset(1, 2, 3);
    const D identity(1, 0, 0, 0, 0, 0, 0, 0);
    const D shift = D::createFromAngleAxisTrans(T(0), axis, offset);
    const D turn = D::createFromAngleAxisTrans(T(CV_PI / 2), axis, V());
    const D pose = shift * turn;
    const auto near = [=](V actual, V expected) {
        return cv::norm(actual - expected) < epsilon;
    };

    check(near(pose.getTranslation(unit), offset), "shift * turn");
    check(near((turn * shift).getTranslation(unit), V(-2, 1, 3)), "turn * shift");
    check(near((pose * pose.inv(unit)).getTranslation(unit), V()), "unit inverse");
    check(near((-pose).getTranslation(unit), offset), "sign equivalence");
    check(near((T(3) * pose).getTranslation(), offset), "non-unit extraction");
    check(near((T(3) * pose).normalize().getTranslation(unit), offset), "normalize");
    check(std::abs((T(3) * pose).norm().w - T(3)) < epsilon, "real norm");
    check(cv::norm(pose.toMat(unit) - pose.toAffine3(unit).matrix) < epsilon,
          "affine and homogeneous parity");
    check(near(D::createFromAffine3(pose.toAffine3(unit)).getTranslation(), offset),
          "affine round trip");
    check(near(D::sclerp(identity, shift, T(0.5), true, unit).getTranslation(unit),
               offset * T(0.5)), "pure-translation ScLERP");
    check(near(D::dqblend(identity, -shift, T(0.5), unit).getTranslation(unit),
               offset * T(0.5)), "sign-aware binary blend");
    check(near(D::sclerp(identity, -pose, T(1), true, unit).getTranslation(), offset),
          "ScLERP endpoint as pose");
    check(near(D::sclerp(identity, pose, T(0), true, unit).getTranslation(), V()),
          "ScLERP start as pose");

    auto non_rigid = pose.toMat(unit);
    non_rigid(2, 2) = T(2);
    non_rigid(3, 3) = T(4);
    const auto discarded = D::createFromMat(non_rigid).toMat();
    check(discarded(3, 3) == T(1), "native conversion ignored bottom row");

    bool zero_rejected = false;
    try {
        static_cast<void>(D().normalize());
    } catch (const cv::Exception&) {
        zero_rejected = true;
    }
    check(zero_rejected, "zero normalization");

    const T tiny = std::numeric_limits<T>::denorm_min();
    const T huge = std::numeric_limits<T>::max();
    const T nan = std::numeric_limits<T>::quiet_NaN();
    const T infinity = std::numeric_limits<T>::infinity();
    const D small_real = D::createFromQuat(Q(tiny, 0, 0, 0), Q());
    const D large_real = D::createFromQuat(Q(huge, huge, 0, 0), Q());
    const D huge_shift = D::createFromAngleAxisTrans(T(0), axis, V(huge, 0, 0));
    const D contaminated(nan, 0, 0, 0, 0, 0, 0, 0);
    const D infinite(1, 0, 0, 0, 0, infinity, 0, 0);
    bool tiny_rejected = false;
    try {
        static_cast<void>(small_real.normalize());
    } catch (const cv::Exception&) {
        tiny_rejected = true;
    }
    std::cout << (std::is_same<T, float>::value ? "binary32" : "binary64")
              << " tiny-normalize-rejected=" << tiny_rejected
              << " huge-normalize-real=" << large_real.normalize().w
              << " huge-translation-finite=" << finite(huge_shift.getTranslation(unit))
              << " nan-normalize-finite=" << finite(contaminated.normalize().toVec())
              << " infinite-translation-finite=" << finite(infinite.getTranslation(unit))
              << " native-zero-division-finite=" << finite((identity / T(0)).toVec())
              << '\n';
    for (const T angle : {T(1e-8), T(CV_PI) - T(1e-5), T(CV_PI)}) {
        const D end = D::createFromAngleAxisTrans(angle, axis, offset);
        const D mid = D::sclerp(identity, end, T(0.5), true, unit);
        check(finite(mid.toVec()), "finite ScLERP near zero and pi");
        std::cout << " angle=" << angle << " midpoint=" << mid.getTranslation()
                  << " / " << mid.getRotation() << '\n';
    }
}
#endif

int main()
{
    std::cout << "OpenCV " << CV_VERSION << '\n';
#if __has_include(<opencv2/core/dualquaternion.hpp>)
    audit<float>();
    audit<double>();
    std::cout << "DUALQUAT_NATIVE_AUDIT_PASS\n";
#else
    std::cout << "DUALQUAT_NATIVE_UNAVAILABLE\n";
#endif
}
