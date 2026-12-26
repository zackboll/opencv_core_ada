// Actual-shim sanitizer companion to the independent depth_native probe.
#include "opencv_core_shim.h"
#include <opencv2/core.hpp>
#include <cassert>
#include <cstring>

int main() {
    const int bytes[] = {1,1,2,2,4,4,8,2,2,1,8,8,4,1,1};
    for (int d = 0; d < 15; ++d) {
        opencv_core_mat_handle *m = nullptr, *copy = nullptr;
        const auto status = opencv_core_mat_create_2d(2, 3, d, 3, &m);
#if CV_VERSION_MAJOR < 5
        constexpr int count = 8;
#else
        constexpr int count = CV_DEPTH_CURR_MAX;
#endif
        if (d >= count) {
            assert(status == OPENCV_CORE_ERROR_INVALID_ARGUMENT && !m);
            continue;
        }
        assert(status == OPENCV_CORE_OK && m);
        int32_t depth, channels;
        uint64_t width, size;
        assert(!opencv_core_mat_depth(m, &depth) && depth == d);
        assert(!opencv_core_mat_channels(m, &channels) && channels == 3);
        assert(!opencv_core_mat_channel_size(m, &width) && width == uint64_t(bytes[d]));
        assert(!opencv_core_mat_element_size(m, &size) && size == width * 3);
        void *data = nullptr;
        uint64_t length;
        assert(!opencv_core_mat_borrow_contiguous_data(m, &data, &length));
        assert(length == 6 * size);
        std::memset(data, d == OPENCV_CORE_DEPTH_BOOL ? 1 : 0xa5, length);
        assert(!opencv_core_mat_convert_to(m, d, 1, 0, &copy));
        void *row = nullptr;
        assert(!opencv_core_mat_borrow_row_data(copy, 1, &row, &length));
        assert(length == 3 * size && !std::memcmp(data, row, length));
        opencv_core_mat_destroy(copy);
        opencv_core_mat_destroy(m);
        assert(opencv_core_mat_create_2d(1, 1, d, CV_CN_MAX + 1, &m));
        assert(!m);
    }
}