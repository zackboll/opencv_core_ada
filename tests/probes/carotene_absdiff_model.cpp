// CORE-COMPAT-510-001-R1: portable model of OpenCV's ARM carotene HAL
// absdiff32f partitioning (hal/carotene/src/vtransform.hpp + absdiff.cpp,
// identical in OpenCV 4.x, 5.0.0 and 5.1.0). It does not include the shim
// and does not call OpenCV: it reproduces the upstream loop structure so the
// Float32 columns that reach the scalar remainder
//     dst = src0 >= src1 ? src0 - src1 : src1 - src0
// (which yields -0 for src0 = +0, src1 = -0) can be identified on any host.
// NEON vabd/vabdq compute |a - b| and never yield -0, so the model uses
// std::fabs for those chunks. The hosted macOS ARM64 lanes confirm the model
// against real carotene through the actual-shim probe and AUnit suite.
#include <cmath>
#include <cstdio>
#include <initializer_list>

static float carotene_scalar(float a, float b) { return a >= b ? a - b : b - a; }

// vtransform: 32-byte body (8 floats), 8-byte tail (2 floats), then scalar.
static void model(int width, const float *a, const float *b, float *d) {
    const int step_base = 32 / 4, step_tail = 8 / 4;
    const int roiw_base = width >= step_base - 1 ? width - step_base + 1 : 0;
    const int roiw_tail = width >= step_tail - 1 ? width - step_tail + 1 : 0;
    int x = 0;
    for (; x < roiw_base; x += step_base)
        for (int k = 0; k < step_base; ++k) d[x + k] = std::fabs(a[x + k] - b[x + k]);
    for (; x < roiw_tail; x += step_tail)
        for (int k = 0; k < step_tail; ++k) d[x + k] = std::fabs(a[x + k] - b[x + k]);
    for (; x < width; ++x) d[x] = carotene_scalar(a[x], b[x]);
}

int main() {
    int failures = 0;
    for (int width : {1, 2, 3, 7, 8, 9, 10, 11, 31, 67}) {
        float a[80], b[80], d[80];
        for (int c = 0; c < width; ++c) {
            // -0 >= +0 holds, so the scalar remainder returns -0 - +0 = -0.
            // This is Abs_Diff (L32, R32) at the even columns of the
            // Compat_510_Tests signed-zero regression.
            a[c] = -0.0f;
            b[c] = 0.0f;
        }
        model(width, a, b, d);
        std::printf("width=%d negative_zero_columns=", width);
        int count = 0;
        for (int c = 0; c < width; ++c)
            if (d[c] == 0 && std::signbit(d[c])) { std::printf("%s%d", count ? "," : "", c); ++count; }
        std::printf("%s\n", count ? "" : "none");
        // Expected: only an odd width has a scalar remainder (last column).
        const int expected = width % 2;
        if (count != expected) ++failures;
    }
    std::printf("%s carotene absdiff32f partition model\n", failures ? "FAIL" : "PASS");
    return failures ? 1 : 0;
}
