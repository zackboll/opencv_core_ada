/* GNU ld --wrap fault injection for tensor_fault_controls. Every call still
 * reaches the real shim: a forced failure is a real rejection with its real
 * diagnostic, and an allocation failure is a real std::bad_alloc.
 *
 * Only references from this executable, which holds the Ada binding and the
 * static shim, are wrapped. OpenCV keeps its own allocator, except where the
 * dynamic linker binds an inline standard library function of OpenCV to the
 * copy in this executable. */
struct opencv_core_scalar;
#include "opencv_core_shim.h"
#include <stddef.h>
#include <stdint.h>

static int64_t live_handles;
static uint32_t copies;
static uint32_t allocations;
static uint32_t failing_allocation;
static int32_t reject_native;

/* Starts one observation. The failing-th shim allocation from here throws;
 * zero disables that. */
void tensor_fault_arm(uint32_t failing, int32_t reject)
{
    allocations = 0;
    copies = 0;
    failing_allocation = failing;
    reject_native = reject;
}

void tensor_fault_disarm(void)
{
    failing_allocation = 0;
    reject_native = 0;
}

int64_t tensor_fault_live_handles(void) { return live_handles; }
uint32_t tensor_fault_copies(void) { return copies; }
uint32_t tensor_fault_allocations(void) { return allocations; }

/* C++ operator new(std::size_t); compiled with -fexceptions. An impossible
 * request makes the real operator throw. */
extern void *__real__Znwm(size_t size);
void *__wrap__Znwm(size_t size);
void *__wrap__Znwm(size_t size)
{
    ++allocations;
    if (allocations == failing_allocation) return __real__Znwm(SIZE_MAX / 2);
    return __real__Znwm(size);
}

static opencv_core_status acquired(opencv_core_status status,
                                   opencv_core_mat_handle *const *out)
{
    if (status == OPENCV_CORE_OK && *out != NULL) ++live_handles;
    return status;
}

extern opencv_core_status
__real_opencv_core_mat_create(opencv_core_mat_handle **out);
opencv_core_status __wrap_opencv_core_mat_create(opencv_core_mat_handle **out)
{
    return acquired(__real_opencv_core_mat_create(out), out);
}

extern opencv_core_status
__real_opencv_core_mat_copy(const opencv_core_mat_handle *source,
                            opencv_core_mat_handle **out);
opencv_core_status
__wrap_opencv_core_mat_copy(const opencv_core_mat_handle *source,
                            opencv_core_mat_handle **out)
{
    ++copies;
    return acquired(__real_opencv_core_mat_copy(source, out), out);
}

extern void __real_opencv_core_mat_destroy(opencv_core_mat_handle *handle);
void __wrap_opencv_core_mat_destroy(opencv_core_mat_handle *handle)
{
    if (handle != NULL) --live_handles;
    __real_opencv_core_mat_destroy(handle);
}

extern opencv_core_status __real_opencv_core_mat_transpose_nd(
    const opencv_core_mat_handle *source, int32_t ndims, const int32_t *order,
    opencv_core_mat_handle **out);
opencv_core_status __wrap_opencv_core_mat_transpose_nd(
    const opencv_core_mat_handle *source, int32_t ndims, const int32_t *order,
    opencv_core_mat_handle **out)
{
    /* One axis for a Mat of rank two or more: rejected by OpenCV itself. */
    if (reject_native) ndims = 1;
    return acquired(
        __real_opencv_core_mat_transpose_nd(source, ndims, order, out), out);
}

extern opencv_core_status __real_opencv_core_mat_flip_nd(
    const opencv_core_mat_handle *source, int32_t axis,
    opencv_core_mat_handle **out);
opencv_core_status __wrap_opencv_core_mat_flip_nd(
    const opencv_core_mat_handle *source, int32_t axis,
    opencv_core_mat_handle **out)
{
    /* An axis above every rank: rejected by OpenCV itself. */
    if (reject_native) axis = 1000;
    return acquired(__real_opencv_core_mat_flip_nd(source, axis, out), out);
}

extern opencv_core_status __real_opencv_core_mat_broadcast(
    const opencv_core_mat_handle *source, int32_t ndims, const int32_t *sizes,
    opencv_core_mat_handle **out);
opencv_core_status __wrap_opencv_core_mat_broadcast(
    const opencv_core_mat_handle *source, int32_t ndims, const int32_t *sizes,
    opencv_core_mat_handle **out)
{
    /* Fewer target axes than the source has: rejected by OpenCV itself. */
    if (reject_native) ndims = 1;
    return acquired(
        __real_opencv_core_mat_broadcast(source, ndims, sizes, out), out);
}
