// CORE-TENSOR-001 native reference probe. Calls OpenCV directly and never
// includes the shim. Usage: native-probe CASE_LIST [MUTATION]; a mutation is
// one deliberate fault, for the controls in scripts/run_tensor_probes.sh.
#include "tensor_probe_support.hpp"

#include "tensor_probe_gate.hpp"

#include <opencv2/core/utility.hpp>

#include <memory>

static std::unique_ptr<Gate> gate;

// Error codes of CV_Check... and CV_Assert.
constexpr int check_failed = cv::Error::StsError;
constexpr int assertion_failed = cv::Error::StsAssert;

// verify, with the native result first falsified when a control asks for it.
static std::string confirm(const cv::Mat &source, cv::Mat result,
                           const Shape &shape, const Map &origin) {
    const std::string &fault = active_fault();
    if (fault == "wrong-bytes") result.data[0] ^= 1;
    if (fault == "wrong-shape") result = make({1, 1}, source.type());
    if (fault == "wrong-type") result = make(shape, CV_16SC2);
    if (fault == "shared-storage") result = source;
    return verify(source, result, shape, origin);
}

// Each operation has its own guard: a release may declare only some of them.
#if HAVE_TRANSPOSE_ND
#include "tensor_native_transpose.hpp"
#endif
#if HAVE_FLIP_ND
#include "tensor_native_flip.hpp"
#endif
#if HAVE_BROADCAST
#include "tensor_native_broadcast.hpp"
#endif

static int quiet(int, const char *, const char *, const char *, int, void *) {
    return 0;
}

// One positive and one rejected case that every release can run, so that the
// harness controls have a subject even without any tensor operation.
static void control_cases() {
    gate->run("control clone (2,3,4)", correct(), [] {
        const cv::Mat source = make({2, 3, 4}, CV_8UC1);
        return confirm(source, source.clone(), {2, 3, 4}, same);
    });
    const int mismatch = PROBE_VERSION >= 50100 ? assertion_failed
                                                : cv::Error::StsUnmatchedSizes;
    gate->run("control rejection", rejected(mismatch), [] {
        cv::Mat result;
        cv::add(make({2, 3}, CV_8UC1), make({3, 2}, CV_8UC1), result);
        return accepted(result);
    });
}

// OpenCV 5 cannot build a Mat of more than 10 dimensions at all.
static void rank_limit_cases() {
    for (int rank : {11, 32})
        if (rank > native_rank_limit)
            gate->run("create rank " + std::to_string(rank),
                      rejected(assertion_failed), [=] {
                const Shape shape = long_shape(rank);
                return accepted(cv::Mat(rank, shape.data(), CV_8UC1));
            });
}

int main(int argc, char **argv) {
    if (argc < 2 || argc > 3) return 2;
    cv::redirectError(quiet);
    std::printf("opencv|%s\n", CV_VERSION);
    // The outcomes below belong to the headers' release, so the library that
    // was actually loaded must be the same one.
    if (cv::getVersionString() != CV_VERSION) {
        std::printf("FAIL|loaded library|%s\n", cv::getVersionString().c_str());
        return 2;
    }
    std::printf("declared|transposeND=%d flipND=%d broadcast=%d\n",
                HAVE_TRANSPOSE_ND, HAVE_FLIP_ND, HAVE_BROADCAST);
    gate.reset(new Gate(argv[1], PROBE_VERSION, argc == 3 ? argv[2] : ""));
    control_cases();
#if HAVE_TRANSPOSE_ND
    transpose_cases();
#endif
#if HAVE_FLIP_ND
    flip_cases();
#endif
#if HAVE_BROADCAST
    broadcast_cases();
#endif
    rank_limit_cases();
    return gate->finish();
}
