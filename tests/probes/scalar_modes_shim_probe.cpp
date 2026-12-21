// Compile standalone with sanitizers; tests actual ABI, no Ada imports repeated.
#include "../../cpp/opencv_core_shim.cpp"
#include <iostream>
#include <sstream>
#include <string>

// Every failure names the probe step, the OpenCV version and the last shim
// diagnostic so a hosted log identifies the operation and input.
static void require(bool condition, const std::string& message) {
    if (!condition) {
        std::cerr << "FAIL scalar shim probe (OpenCV " << CV_VERSION << "): "
                  << message << "; last shim error: "
                  << opencv_core_last_error_message() << '\n';
        throw std::runtime_error(message);
    }
}
static void native_scalar(const cv::Mat& source, const cv::Scalar& scalar,
                          int operation, cv::Mat& destination) {
    const int depth = source.depth();
    switch (operation) {
    case 0: cv::add(source, scalar, destination, cv::noArray(), depth); break;
    case 1: cv::subtract(source, scalar, destination, cv::noArray(), depth); break;
    case 2: cv::multiply(source, scalar, destination, 1.0, depth); break;
    case 3: cv::divide(source, scalar, destination, 1.0, depth); break;
    case 4: cv::subtract(scalar, source, destination, cv::noArray(), depth); break;
    default: cv::divide(scalar, source, destination, 1.0, depth); break;
    }
}
// The public Ada API rejects more than four channels before the ABI. A raw
// C caller reaches native OpenCV, whose acceptance changed: OpenCV 4.1-5.0
// reject every Scalar operation on a >4-channel array, while OpenCV 5.1
// broadcasts the 4-element Scalar as a 4x1 array, accepting 1- and 4-row
// sources (4-row result) and rejecting the rest (CORE-COMPAT-510-001-R1).
// The shim owns no semantic policy here, so require exact parity with
// native behavior for each configuration: a native rejection must be
// contained as OPENCV_CORE_ERROR_OPENCV with a null output, and a native
// result must be published unchanged. Returns true for a native rejection.
static bool wide_channel_parity(int depth, int channels, int rows, int op) {
    cv::Mat source(rows, 10, CV_MAKETYPE(depth, channels));
    source.reshape(1).setTo(8);
    const cv::Scalar value(2, 3, 4, 5);
    const opencv_core_scalar abi{2, 3, 4, 5};
    std::ostringstream at;
    at << "op=" << op << " depth=" << depth << " channels=" << channels
       << " rows=" << rows << " cols=10";
    cv::Mat expected;
    bool native_rejected = false;
    try {
        native_scalar(source, value, op, expected);
    } catch (const cv::Exception&) {
        native_rejected = true;
    }
    opencv_core_mat_handle handle(source);
    opencv_core_mat_handle* output = &handle;
    const opencv_core_status status =
        opencv_core_mat_scalar_arithmetic(&handle, &abi, op, &output);
    if (native_rejected) {
        require(status == OPENCV_CORE_ERROR_OPENCV && output == nullptr,
                "native rejection contained as OpenCV error, " + at.str());
    } else {
        require(status == OPENCV_CORE_OK && output != nullptr,
                "native acceptance published, " + at.str());
        require(output->value.type() == expected.type() &&
                    output->value.size == expected.size &&
                    cv::norm(output->value, expected, cv::NORM_INF) == 0,
                "published result equals native, " + at.str());
        opencv_core_mat_destroy(output);
    }
    return native_rejected;
}
int main() {
    opencv_core_scalar scalar{2,3,4,5};
    opencv_core_mat_handle source(cv::Mat(2,257,CV_64FC1,cv::Scalar(8)));
    opencv_core_mat_handle destination;
    opencv_core_mat_handle* output=&source;
    for (int op=0; op<6; ++op) {
        require(opencv_core_mat_scalar_arithmetic(nullptr,&scalar,op,&output)!=0
                && output==nullptr,"null source resets output");
        require(opencv_core_mat_scalar_arithmetic(&source,nullptr,op,&output)!=0,
                "null scalar");
        require(opencv_core_mat_scalar_arithmetic(&source,&scalar,op,nullptr)!=0,
                "null output");
        require(opencv_core_mat_scalar_arithmetic_into(&source,&scalar,op,nullptr)!=0,
                "null destination");
        require(opencv_core_mat_scalar_arithmetic(&source,&scalar,op,&output)==0,
                "published owned result");
        opencv_core_mat_destroy(output);
        require(opencv_core_mat_scalar_arithmetic_into(&source,&scalar,op,&destination)==0,
                "valid default destination");
    }
    require(opencv_core_mat_scalar_arithmetic(&source,&scalar,99,&output)!=0
            && output==nullptr,"operation selector");
    require(opencv_core_mat_compare_scalar(&source,1.5,99,&output)!=0
            && output==nullptr,"comparison selector");
    destination.temporary_external_view=true;
    require(opencv_core_mat_scalar_arithmetic_into(&source,&scalar,0,&destination)!=0,
            "temporary destination capability");
    opencv_core_mat_handle half(cv::Mat(1,1,CV_16FC1));
    require(opencv_core_mat_scalar_arithmetic(&half,&scalar,0,&output)!=0
            && output==nullptr,"unsafe half dispatch contained");
    require(opencv_core_mat_compare_scalar(&half,1.0,0,&output)!=0
            && output==nullptr,"half comparison contained");
    for (int depth : {CV_8U, CV_8S, CV_16U, CV_16S, CV_32S}) {
        opencv_core_mat_handle parent(cv::Mat(4,263,CV_MAKETYPE(depth,4),
                                              cv::Scalar::all(8)));
        opencv_core_mat_handle roi(parent.value(cv::Rect(2,1,257,2)));
        opencv_core_mat_handle dst(cv::Mat(2,257,roi.value.type(),cv::Scalar::all(91)));
        auto* retained = dst.value.data;
        const opencv_core_scalar zero{2,4,8,0};
        require(opencv_core_mat_scalar_arithmetic(&roi,&zero,3,&output)!=0
                && output==nullptr,"integer scalar zero resets output");
        require(opencv_core_mat_scalar_arithmetic_into(&roi,&zero,3,&dst)!=0
                && retained==dst.value.data
                && cv::norm(dst.value,cv::NORM_INF)==91,"scalar zero preflight");
        roi.value(cv::Rect(256,1,1,1)).setTo(cv::Scalar(8,8,8,0));
        require(opencv_core_mat_scalar_arithmetic(&roi,&scalar,5,&output)!=0
                && output==nullptr,"last ROI pixel/channel zero");
        require(opencv_core_mat_scalar_arithmetic_into(&roi,&scalar,5,&dst)!=0
                && retained==dst.value.data
                && cv::norm(dst.value,cv::NORM_INF)==91,"Mat zero preflight");
        roi.value.setTo(cv::Scalar::all(8));
        require(opencv_core_mat_scalar_arithmetic(&roi,&scalar,5,&output)==0,
                "nonzero integer denominators accepted");
        opencv_core_mat_destroy(output);
        output=nullptr;
    }
    const opencv_core_scalar unsafe{NAN,0,0,0};
    require(opencv_core_mat_scalar_arithmetic(&source,&unsafe,0,&output)!=0
            && output==nullptr,"unsafe scalar conversion");
    require(opencv_core_mat_compare_scalar(nullptr,1,0,&output)!=0
            && output==nullptr,"null comparison source");
    require(opencv_core_mat_compare_scalar(&source,1,0,nullptr)!=0,
            "null comparison output");
    require(opencv_core_mat_compare_scalar_into(&source,1,0,nullptr)!=0,
            "null comparison destination");
    require(opencv_core_mat_compare_scalar_into(&source,1,0,&destination)!=0,
            "temporary comparison destination");
    require(opencv_core_mat_scalar_arithmetic_into(nullptr,&scalar,0,&destination)!=0,
            "null into source");
    require(opencv_core_mat_scalar_arithmetic_into(&source,nullptr,0,&destination)!=0,
            "null into scalar");
    // Safe invalid semantic input reaches native and is translated, not
    // thrown; native acceptance (OpenCV 5.1 broadcasting) is published
    // unchanged. Every version must still exercise at least one contained
    // native exception: the 2-row sources are rejected by 4.1 through 5.1.
    int contained = 0, accepted = 0;
    for (int depth : {CV_8U, CV_16S, CV_32F, CV_64F})
        for (int channels : {5, 8})
            for (int rows : {1, 2, 4})
                for (int op = 0; op < 6; ++op) {
                    if (wide_channel_parity(depth, channels, rows, op)) ++contained;
                    else ++accepted;
                }
    require(contained > 0, "no native OpenCV exception was exercised");
    std::cout<<"PASS scalar shim ABI safety "<<CV_VERSION<<": >4-channel native parity "
             <<contained<<" contained, "<<accepted<<" native-accepted\n";
}