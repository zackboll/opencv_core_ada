// Independent CPU reference: no binding headers or implementation.
// Build with g++ -std=c++17 depth_native.cpp $(pkg-config --cflags opencv5) -lopencv_core
#include <opencv2/core.hpp>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <tuple>

#if CV_VERSION_MAJOR >= 5
using Types = std::tuple<uint8_t, int8_t, uint16_t, int16_t, int32_t, float,
                         double, cv::hfloat, cv::bfloat, bool, uint64_t,
                         int64_t, uint32_t
#ifdef CV_8F_E4M3FN
                         , cv::fp8_t, cv::fp8a_t
#endif
                         >;

template<class F> char measure(F operation) {
    try { return operation() ? '+' : '!'; }
    catch (const cv::Exception &) { return '-'; }
}

template<int D = 0> cv::Mat ones(int d) {
    if (d == D) {
        using T = std::tuple_element_t<D, Types>;
        cv::Mat src(3, 9, d);
        for (int i = 0; i < 27; ++i) src.at<T>(i) = T(1.f);
        return src;
    }
    if constexpr (D + 1 < CV_DEPTH_CURR_MAX) return ones<D + 1>(d);
    throw std::runtime_error("unknown depth");
}

template<int D> void inspect() {
    using T = std::tuple_element_t<D, Types>;
    static_assert(cv::DataType<T>::depth == D);
    static_assert(sizeof(T) == CV_ELEM_SIZE1(D));
    const T one(1.0f);
    cv::Mat a(3, 11, D);
    for (int i = 0; i < 33; ++i) a.at<T>(i) = one;
    const cv::Mat roi = a(cv::Rect(1, 0, 9, 3));
    const int shape[] = {2, 3, 4};
    cv::Mat n(3, shape, CV_MAKETYPE(D, 3));
    const int index[] = {1, 2, 3};
    n.ptr<T>(index)[2] = one;
    cv::Mat copy = n.clone();
    if (roi.isContinuous() || roi.clone().at<T>(2, 8) != one ||
        copy.ptr<T>(index)[2] != one || n.elemSize() != 3 * sizeof(T) ||
        n.depth() != D || n.channels() != 3 || n.step[0] != 36 * sizeof(T))
        throw std::runtime_error("storage mismatch");
    std::cout << "depth=" << D << " size/align=" << sizeof(T) << '/' << alignof(T)
              << " C3=" << n.type() << " storage=+ out=";
    cv::Mat b;
    for (int d = 0; d < CV_DEPTH_CURR_MAX; ++d) {
        std::cout << measure([&] {
            roi.convertTo(b, d);
            cv::Mat values = ones(d);
            return b.depth() == d && b.size() == roi.size() &&
                   !std::memcmp(b.data, values.data, b.total() * b.elemSize());
        });
    }
    std::cout << " in=";
    for (int d = 0; d < CV_DEPTH_CURR_MAX; ++d) {
        std::cout << measure([&] {
            cv::Mat src = ones(d);
            src.convertTo(b, D);
            return b.depth() == D && b.at<T>(2, 8) == one;
        });
    }
    std::cout << " add/sub/mul/div/sum/mean/reduce=";
    std::cout << measure([&]{ cv::add(a,a,b); return b.depth()==D && b.at<T>(0)==T(2.f); })
              << measure([&]{ cv::subtract(a,a,b); return b.depth()==D && b.at<T>(0)==T(0.f); })
              << measure([&]{ cv::multiply(a,a,b); return b.depth()==D && b.at<T>(0)==one; })
              << measure([&]{ cv::divide(a,a,b); return b.depth()==D && b.at<T>(0)==one; })
              << measure([&]{ return cv::sum(a)[0]==33; })
              << measure([&]{ return cv::mean(a)[0]==1; })
              << measure([&]{ cv::reduce(a,b,0,cv::REDUCE_SUM,CV_64F); return b.at<double>(0)==3; })
              << std::endl;
}
#endif

int main() {
    std::cout << CV_VERSION << " shift=" << CV_CN_SHIFT << " max=" << CV_CN_MAX << std::endl;
#if CV_VERSION_MAJOR >= 5
    cv::Mat flags(1, 2, CV_Bool);
    flags.at<bool>(0) = false;
    flags.at<bool>(1) = true;
    std::cout << "bool bytes=" << +flags.data[0] << ',' << +flags.data[1] << std::endl;
    for (uint32_t word : {0u,0x80000000u,0x10000u,0x3f808000u,0x3f818000u,
                          0x7f7fffffu,0x7f800000u,0x7fc10000u,0x7f800001u}) {
        float x;
        std::memcpy(&x, &word, 4);
        cv::bfloat value(x);
        uint16_t bits;
        std::memcpy(&bits, &value, 2);
        std::cout << std::hex << word << ':' << bits << ' ' << std::dec;
    }
    std::cout << std::endl;
    cv::Mat floats(1, 12, CV_32F);
    const uint32_t words[] = {0,0x80000000,0x10000,0x3f808000,0x3f818000,
        0x7f7fffff,0x7f800000,0x7fc10000,0x7f800001,0x3f880000,0x3f980000,0x3b000000};
    std::memcpy(floats.data, words, sizeof(words));
    for (int d = CV_16BF; d < CV_DEPTH_CURR_MAX; ++d) {
        if (d >= CV_64U && d <= CV_32U) continue;
        cv::Mat encoded;
        floats.convertTo(encoded, d);
        std::cout << "convertTo " << d << std::hex;
        for (int i = 0; i < floats.cols; ++i) {
            uint16_t word = 0;
            if (d == CV_16BF) std::memcpy(&word, encoded.ptr()+2*i, 2);
            else word = encoded.data[i];
            std::cout << ' ' << word;
        }
        std::cout << std::dec << std::endl;
    }
    cv::Mat wide(1, 1, CV_64U), signed_wide;
    wide.at<uint64_t>(0) = (uint64_t{1} << 53) + 1;
    wide.convertTo(signed_wide, CV_64S);
    std::cout << "64U->64S: " << signed_wide.at<int64_t>(0) << std::endl;
    inspect<CV_16BF>(); inspect<CV_Bool>(); inspect<CV_64U>();
    inspect<CV_64S>(); inspect<CV_32U>();
#ifdef CV_8F_E4M3FN
    inspect<CV_8F_E4M3FN>(); inspect<CV_8F_E4M3FNUZ>();
#endif
#else
    static_assert(CV_DEPTH_MAX == 8);
    std::cout << "additional depths unavailable\n";
#endif
}