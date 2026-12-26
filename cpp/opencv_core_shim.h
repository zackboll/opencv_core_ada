#ifndef OPENCV_CORE_SHIM_H
#define OPENCV_CORE_SHIM_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef int32_t opencv_core_status;

#define OPENCV_CORE_OK ((opencv_core_status)0)
#define OPENCV_CORE_ERROR_OPENCV ((opencv_core_status)1)
#define OPENCV_CORE_ERROR_STD ((opencv_core_status)2)
#define OPENCV_CORE_ERROR_UNKNOWN ((opencv_core_status)3)
#define OPENCV_CORE_ERROR_INVALID_ARGUMENT ((opencv_core_status)4)

/* Runtime text copied into caller-owned storage; no native pointer escapes.
 * required/written are distinct, mandatory outputs, initialized to zero before
 * validation. Counts exclude NUL. Query: buffer == NULL, capacity == 0; written
 * is zero. Copy: capacity >= required + 1; exact payload plus NUL on success.
 * Insufficient capacity reports required, written == 0, and leaves buffer
 * untouched. Other failures leave written == 0; no partial payload is copied.
 * Capacity and payload+NUL must fit size_t and PTRDIFF_MAX as well as uint64_t.
 * Caller supplies valid, nonoverlapping count/buffer objects of stated capacity.
 * No ownership transfer, shared scratch buffer, or shim cache. Each call queries
 * the linked OpenCV runtime. Exceptions use the ordinary status/diagnostic API. */
opencv_core_status opencv_core_native_version_string(
    char *buffer, uint64_t capacity, uint64_t *required, uint64_t *written);
opencv_core_status opencv_core_native_build_information(
    char *buffer, uint64_t capacity, uint64_t *required, uint64_t *written);

/* Stable linear-program result identifiers, translated from cv::SolveLPResult. */
#define OPENCV_CORE_LP_UNIQUE ((int32_t)0)
#define OPENCV_CORE_LP_MULTIPLE ((int32_t)1)
#define OPENCV_CORE_LP_UNBOUNDED ((int32_t)2)
#define OPENCV_CORE_LP_INFEASIBLE ((int32_t)3)
#define OPENCV_CORE_LP_NUMERICAL_LOSS ((int32_t)4)

typedef struct opencv_core_mat_handle opencv_core_mat_handle;
typedef struct opencv_core_umat_handle opencv_core_umat_handle;

/* Owned UMat wrappers; copies and views own distinct, shallow native headers.
 * All handle results are null on failure. Allocations use USAGE_DEFAULT.
 * Native Mat/UMat values remain available inside the shim for future
 * InputArray/OutputArray dispatch without changing this opaque C ABI. */
opencv_core_status opencv_core_umat_create(opencv_core_umat_handle **out);
opencv_core_status opencv_core_umat_create_2d(int32_t rows, int32_t columns,
    int32_t depth, int32_t channels, opencv_core_umat_handle **out);
opencv_core_status opencv_core_umat_create_nd(int32_t dims, const int32_t *sizes,
    int32_t depth, int32_t channels, opencv_core_umat_handle **out);
opencv_core_status opencv_core_umat_copy(const opencv_core_umat_handle *source,
    opencv_core_umat_handle **out);
opencv_core_status opencv_core_umat_clone(const opencv_core_umat_handle *source,
    opencv_core_umat_handle **out);
void opencv_core_umat_destroy(opencv_core_umat_handle *self);
opencv_core_status opencv_core_mat_to_umat(const opencv_core_mat_handle *source,
    opencv_core_umat_handle **out);
opencv_core_status opencv_core_umat_to_mat(const opencv_core_umat_handle *source,
    opencv_core_mat_handle **out);
opencv_core_status opencv_core_umat_copy_to(const opencv_core_umat_handle *source,
    opencv_core_umat_handle **out);
opencv_core_status opencv_core_umat_convert_to(const opencv_core_umat_handle *source,
    int32_t depth, double scale, double offset, opencv_core_umat_handle **out);
/* Uses the actual destination header; matching storage (including Regions)
 * is reused, mismatched storage may be reallocated. Exact self is supported,
 * arbitrary partial overlap is not. Empty metadata is version-dependent.
 * Pre-native validation failures leave destination unchanged; exceptions
 * after conversion begins do not carry a failure-atomicity guarantee. */
opencv_core_status opencv_core_umat_convert_to_into(
    const opencv_core_umat_handle *source, opencv_core_umat_handle *destination,
    int32_t depth, double scale, double offset);
opencv_core_status opencv_core_umat_set_to(opencv_core_umat_handle *self,
    const struct opencv_core_scalar *value);
opencv_core_status opencv_core_umat_region(const opencv_core_umat_handle *source,
    int32_t x, int32_t y, int32_t width, int32_t height,
    opencv_core_umat_handle **out);
/* Required outputs are cleared on failure. Nonempty 2-D native headers only. */
opencv_core_status opencv_core_umat_locate_roi(
    const opencv_core_umat_handle *source, int32_t *whole_width,
    int32_t *whole_height, int32_t *offset_x, int32_t *offset_y);
/* Failure-atomic shallow header adjustment; no mapping or pixel copy. */
opencv_core_status opencv_core_umat_adjust_roi(opencv_core_umat_handle *self,
    int32_t top, int32_t bottom, int32_t left, int32_t right);
opencv_core_status opencv_core_umat_slice_nd(const opencv_core_umat_handle *source,
    int32_t dims, const int32_t *starts, const int32_t *stops,
    opencv_core_umat_handle **out);
opencv_core_status opencv_core_umat_is_empty(const opencv_core_umat_handle *self,
    uint8_t *out);
opencv_core_status opencv_core_umat_is_continuous(const opencv_core_umat_handle *self,
    uint8_t *out);
opencv_core_status opencv_core_umat_is_submatrix(const opencv_core_umat_handle *self,
    uint8_t *out);
opencv_core_status opencv_core_umat_dimension_count(const opencv_core_umat_handle *self,
    int32_t *out);
opencv_core_status opencv_core_umat_extent(const opencv_core_umat_handle *self,
    int32_t axis, int32_t *out);
opencv_core_status opencv_core_umat_rows(const opencv_core_umat_handle *self,
    int32_t *out);
opencv_core_status opencv_core_umat_columns(const opencv_core_umat_handle *self,
    int32_t *out);
opencv_core_status opencv_core_umat_depth(const opencv_core_umat_handle *self,
    int32_t *out);
opencv_core_status opencv_core_umat_channels(const opencv_core_umat_handle *self,
    int32_t *out);
opencv_core_status opencv_core_umat_total(const opencv_core_umat_handle *self,
    uint64_t *out);
opencv_core_status opencv_core_umat_element_size(const opencv_core_umat_handle *self,
    uint64_t *out);
opencv_core_status opencv_core_umat_channel_size(const opencv_core_umat_handle *self,
    uint64_t *out);
typedef struct opencv_core_sparse_mat_handle opencv_core_sparse_mat_handle;
typedef struct opencv_core_sparse_const_iterator_handle opencv_core_sparse_const_iterator_handle;
/* The iterator retains a shallow owner header. Destroy after traversal; do not
   structurally mutate the source or its shallow aliases while it is active. */
opencv_core_status opencv_core_sparse_const_iterator_create(
    const opencv_core_sparse_mat_handle *source,
    opencv_core_sparse_const_iterator_handle **out);
void opencv_core_sparse_const_iterator_destroy(opencv_core_sparse_const_iterator_handle *self);
#define OPENCV_CORE_SPARSE_ITERATOR_NEXT(name, scalar) \
opencv_core_status opencv_core_sparse_const_iterator_next_##name( \
    opencv_core_sparse_const_iterator_handle *iterator, int32_t dims, \
    int32_t *indices, scalar *value, uint8_t *has_value);
OPENCV_CORE_SPARSE_ITERATOR_NEXT(uint8, uint8_t)
OPENCV_CORE_SPARSE_ITERATOR_NEXT(int8, int8_t)
OPENCV_CORE_SPARSE_ITERATOR_NEXT(uint16, uint16_t)
OPENCV_CORE_SPARSE_ITERATOR_NEXT(int16, int16_t)
OPENCV_CORE_SPARSE_ITERATOR_NEXT(int32, int32_t)
OPENCV_CORE_SPARSE_ITERATOR_NEXT(float16, uint16_t)
OPENCV_CORE_SPARSE_ITERATOR_NEXT(float32, float)
OPENCV_CORE_SPARSE_ITERATOR_NEXT(float64, double)
#undef OPENCV_CORE_SPARSE_ITERATOR_NEXT
opencv_core_status opencv_core_sparse_create(opencv_core_sparse_mat_handle **out);
opencv_core_status opencv_core_sparse_create_nd(int32_t dims, const int32_t *sizes,
    int32_t depth, int32_t channels, opencv_core_sparse_mat_handle **out);
opencv_core_status opencv_core_sparse_from_dense(const opencv_core_mat_handle *source,
    opencv_core_sparse_mat_handle **out);
opencv_core_status opencv_core_sparse_to_dense(const opencv_core_sparse_mat_handle *source,
    opencv_core_mat_handle **out);
/* Numeric SparseMat::convertTo into an independently owned SparseMat.
   output_depth is an OPENCV_CORE_DEPTH_* identifier, not a packed type.
   scale is applied to every stored node; there is no offset. */
opencv_core_status opencv_core_sparse_convert_to_sparse(
    const opencv_core_sparse_mat_handle *source, int32_t output_depth,
    double scale, opencv_core_sparse_mat_handle **out);
/* Numeric SparseMat::convertTo into an independently owned dense Mat.
   Missing positions become offset; stored positions become
   source * scale + offset, then native saturate conversion.
   On OpenCV 5, dimension counts above MatShape::MAX_DIMS are rejected
   before native construction. */
opencv_core_status opencv_core_sparse_convert_to_dense(
    const opencv_core_sparse_mat_handle *source, int32_t output_depth,
    double scale, double offset, opencv_core_mat_handle **out);
/* Stored-node L1, L2, or infinity norm. norm_kind is an OPENCV_CORE_NORM_*
   identifier. Only stored nodes participate. */
opencv_core_status opencv_core_sparse_norm(
    const opencv_core_sparse_mat_handle *source, int32_t norm_kind,
    double *result);
/* Norm-based SparseMat::normalize into an independently owned SparseMat.
   target_norm may be negative; OpenCV scales by target_norm / norm when the
   source norm exceeds DBL_EPSILON, otherwise by 0. norm_kind is an
   OPENCV_CORE_NORM_* identifier. NORM_MINMAX is not a sparse operation. */
opencv_core_status opencv_core_sparse_normalize(
    const opencv_core_sparse_mat_handle *source, double target_norm,
    int32_t norm_kind, opencv_core_sparse_mat_handle **out);
/* Stored-node extrema. minimum, maximum, has_minimum, and has_maximum are
   required. minimum_indices and maximum_indices each receive one zero-based
   coordinate per dimension when that extremum was established; index_count
   must equal the matrix dimension count. Each has_* flag is 1 only when
   native OpenCV wrote that location. The flags are independent. Only the
   exact native types CV_32FC1 and CV_64FC1 are accepted. */
opencv_core_status opencv_core_sparse_min_max_loc(
    const opencv_core_sparse_mat_handle *source, double *minimum,
    double *maximum, int32_t *minimum_indices, int32_t *maximum_indices,
    int32_t index_count, uint8_t *has_minimum, uint8_t *has_maximum);
opencv_core_status opencv_core_sparse_copy(const opencv_core_sparse_mat_handle *source,
    opencv_core_sparse_mat_handle **out);
opencv_core_status opencv_core_sparse_clone(const opencv_core_sparse_mat_handle *source,
    opencv_core_sparse_mat_handle **out);
void opencv_core_sparse_destroy(opencv_core_sparse_mat_handle *self);
opencv_core_status opencv_core_sparse_clear(opencv_core_sparse_mat_handle *self);
opencv_core_status opencv_core_sparse_metadata(const opencv_core_sparse_mat_handle *self,
    int32_t *dims, int32_t *depth, int32_t *channels, uint64_t *element_bytes,
    uint64_t *channel_bytes, uint64_t *nodes);
opencv_core_status opencv_core_sparse_extent(const opencv_core_sparse_mat_handle *self,
    int32_t axis, int32_t *extent);
opencv_core_status opencv_core_sparse_contains(const opencv_core_sparse_mat_handle *self,
    int32_t dims, const int32_t *indices, uint8_t *found);
opencv_core_status opencv_core_sparse_erase(opencv_core_sparse_mat_handle *self,
    int32_t dims, const int32_t *indices);
#define OPENCV_CORE_SPARSE_ACCESS(name, scalar) \
opencv_core_status opencv_core_sparse_get_##name(const opencv_core_sparse_mat_handle *self, \
    int32_t dims, const int32_t *indices, scalar *value); \
opencv_core_status opencv_core_sparse_set_##name(opencv_core_sparse_mat_handle *self, \
    int32_t dims, const int32_t *indices, scalar value)
OPENCV_CORE_SPARSE_ACCESS(uint8, uint8_t);
OPENCV_CORE_SPARSE_ACCESS(int8, int8_t);
OPENCV_CORE_SPARSE_ACCESS(uint16, uint16_t);
OPENCV_CORE_SPARSE_ACCESS(int16, int16_t);
OPENCV_CORE_SPARSE_ACCESS(int32, int32_t);
OPENCV_CORE_SPARSE_ACCESS(float16, uint16_t);
OPENCV_CORE_SPARSE_ACCESS(float32, float);
OPENCV_CORE_SPARSE_ACCESS(float64, double);
#undef OPENCV_CORE_SPARSE_ACCESS
typedef struct opencv_core_file_storage_handle
    opencv_core_file_storage_handle;

typedef struct opencv_core_point {
    int32_t x;
    int32_t y;
} opencv_core_point;

typedef struct opencv_core_scalar {
    double component_0;
    double component_1;
    double component_2;
    double component_3;
} opencv_core_scalar;

/* Scalar arithmetic selectors: source op scalar, then scalar op source. */
#define OPENCV_CORE_SCALAR_ADD ((int32_t)0)
#define OPENCV_CORE_SCALAR_SUBTRACT ((int32_t)1)
#define OPENCV_CORE_SCALAR_MULTIPLY ((int32_t)2)
#define OPENCV_CORE_SCALAR_DIVIDE ((int32_t)3)
#define OPENCV_CORE_SCALAR_SUBTRACT_FROM ((int32_t)4)
#define OPENCV_CORE_SCALAR_DIVIDE_INTO ((int32_t)5)
/* relation: 0 disjoint byte spans; 1 identical layout; 2 possible overlap.
 * Conservative observation only; public alias policy belongs to Ada. */
opencv_core_status opencv_core_mat_storage_relation(
    const opencv_core_mat_handle *source,
    const opencv_core_mat_handle *destination, int32_t *relation);
opencv_core_status opencv_core_mat_scalar_arithmetic(
    const opencv_core_mat_handle *source, const opencv_core_scalar *scalar,
    int32_t operation, opencv_core_mat_handle **out);
opencv_core_status opencv_core_mat_scalar_arithmetic_into(
    const opencv_core_mat_handle *source, const opencv_core_scalar *scalar,
    int32_t operation, opencv_core_mat_handle *destination);
opencv_core_status opencv_core_mat_compare_scalar(
    const opencv_core_mat_handle *source, double scalar, int32_t comparison,
    opencv_core_mat_handle **out);
opencv_core_status opencv_core_mat_compare_scalar_into(
    const opencv_core_mat_handle *source, double scalar, int32_t comparison,
    opencv_core_mat_handle *destination);

/*
 * Sets the calling thread's OpenCV default RNG state.  The state is owned by
 * OpenCV and is consumed by subsequent random operations on that thread.
 */
opencv_core_status opencv_core_set_rng_seed(int32_t seed);

/* Draws cv::RNG::next() from caller-owned state. */
opencv_core_status
opencv_core_rng_next(uint64_t *rng_state, uint32_t *out_value);

/* Draws cv::RNG::uniform(double, double) from caller-owned state. */
opencv_core_status
opencv_core_rng_uniform_double(uint64_t *rng_state, double lower_bound,
                               double upper_bound, double *out_value);

typedef struct {
    uint8_t component_0;
    uint8_t component_1;
    uint8_t component_2;
} opencv_core_uint8_vec3;

typedef struct {
    uint16_t component_0;
    uint16_t component_1;
    uint16_t component_2;
} opencv_core_uint16_vec3;

typedef struct {
    int16_t component_0;
    int16_t component_1;
    int16_t component_2;
} opencv_core_int16_vec3;

typedef struct {
    int32_t component_0;
    int32_t component_1;
    int32_t component_2;
} opencv_core_int32_vec3;

typedef struct {
    float component_0;
    float component_1;
    float component_2;
} opencv_core_float32_vec3;

typedef struct {
    double component_0;
    double component_1;
    double component_2;
} opencv_core_float64_vec3;

typedef struct {
    uint8_t component_0;
    uint8_t component_1;
    uint8_t component_2;
    uint8_t component_3;
} opencv_core_uint8_vec4;

typedef struct {
    uint16_t component_0;
    uint16_t component_1;
    uint16_t component_2;
    uint16_t component_3;
} opencv_core_uint16_vec4;

typedef struct {
    int16_t component_0;
    int16_t component_1;
    int16_t component_2;
    int16_t component_3;
} opencv_core_int16_vec4;

typedef struct {
    int32_t component_0;
    int32_t component_1;
    int32_t component_2;
    int32_t component_3;
} opencv_core_int32_vec4;

typedef struct {
    float component_0;
    float component_1;
    float component_2;
    float component_3;
} opencv_core_float32_vec4;

typedef struct {
    double component_0;
    double component_1;
    double component_2;
    double component_3;
} opencv_core_float64_vec4;

typedef struct {
    float component_0;
    float component_1;
} opencv_core_float32_vec2;

typedef struct {
    double component_0;
    double component_1;
} opencv_core_float64_vec2;

typedef struct {
    uint8_t component_0;
    uint8_t component_1;
} opencv_core_uint8_vec2;

typedef struct {
    uint16_t component_0;
    uint16_t component_1;
} opencv_core_uint16_vec2;

typedef struct {
    int16_t component_0;
    int16_t component_1;
} opencv_core_int16_vec2;

typedef struct {
    int32_t component_0;
    int32_t component_1;
} opencv_core_int32_vec2;

/*
 * Signed 8-bit complete CV_8SC2 / CV_8SC3 / CV_8SC4 elements. Components are
 * fixed-width int8_t values in OpenCV channel order. OpenCV stores these
 * channels as its native schar; the shim converts each component explicitly
 * and never aliases int8_t storage as cv::Vec<schar, N>. OpenCV defines no
 * named signed-8 Vec alias (Vec2b/Vec3b/Vec4b are unsigned uchar vectors).
 */
typedef struct {
    int8_t component_0;
    int8_t component_1;
} opencv_core_int8_vec2;

typedef struct {
    int8_t component_0;
    int8_t component_1;
    int8_t component_2;
} opencv_core_int8_vec3;

typedef struct {
    int8_t component_0;
    int8_t component_1;
    int8_t component_2;
    int8_t component_3;
} opencv_core_int8_vec4;

/*
 * Raw IEEE-754 binary16 encodings for a three-channel CV_16F pixel.
 * Each uint16_t member is the stored 16-bit pattern, not an integer
 * channel value and not a numeric conversion through float.
 */
typedef struct {
    uint16_t component_0;
    uint16_t component_1;
    uint16_t component_2;
} opencv_core_float16_vec3;

/*
 * Raw IEEE-754 binary16 encodings for a two-channel CV_16F element
 * (4 bytes). Each uint16_t member is the stored 16-bit pattern, not an
 * integer channel value and not a numeric conversion result.
 */
typedef struct {
    uint16_t component_0;
    uint16_t component_1;
} opencv_core_float16_vec2;

/*
 * Raw IEEE-754 binary16 encodings for a four-channel CV_16F element
 * (8 bytes). Each uint16_t member is the stored 16-bit pattern, not an
 * integer channel value and not a numeric conversion result.
 */
typedef struct {
    uint16_t component_0;
    uint16_t component_1;
    uint16_t component_2;
    uint16_t component_3;
} opencv_core_float16_vec4;
/*
 * SparseMat C2/C3/C4 element access. Each record is exactly one complete
 * CV_<depth>C<N> element in channel order; Float16 components are raw
 * binary16 encodings. Get never creates a node and returns an all-zero record
 * for a missing node; Set creates the node if absent. Depth, channel count and
 * element size must match the SparseMat exactly.
 */
#define OPENCV_CORE_SPARSE_VECTOR_ACCESS(name, width) \
opencv_core_status opencv_core_sparse_get_##name##_vec##width( \
    const opencv_core_sparse_mat_handle *self, int32_t dims, \
    const int32_t *indices, opencv_core_##name##_vec##width *value); \
opencv_core_status opencv_core_sparse_set_##name##_vec##width( \
    opencv_core_sparse_mat_handle *self, int32_t dims, \
    const int32_t *indices, const opencv_core_##name##_vec##width *value); \
opencv_core_status opencv_core_sparse_const_iterator_next_##name##_vec##width( \
    opencv_core_sparse_const_iterator_handle *iterator, int32_t dims, \
    int32_t *indices, opencv_core_##name##_vec##width *value, uint8_t *has_value);
#define OPENCV_CORE_SPARSE_VECTOR_ACCESS_ALL(name) \
OPENCV_CORE_SPARSE_VECTOR_ACCESS(name, 2) \
OPENCV_CORE_SPARSE_VECTOR_ACCESS(name, 3) \
OPENCV_CORE_SPARSE_VECTOR_ACCESS(name, 4)
OPENCV_CORE_SPARSE_VECTOR_ACCESS_ALL(uint8)
OPENCV_CORE_SPARSE_VECTOR_ACCESS_ALL(int8)
OPENCV_CORE_SPARSE_VECTOR_ACCESS_ALL(uint16)
OPENCV_CORE_SPARSE_VECTOR_ACCESS_ALL(int16)
OPENCV_CORE_SPARSE_VECTOR_ACCESS_ALL(int32)
OPENCV_CORE_SPARSE_VECTOR_ACCESS_ALL(float16)
OPENCV_CORE_SPARSE_VECTOR_ACCESS_ALL(float32)
OPENCV_CORE_SPARSE_VECTOR_ACCESS_ALL(float64)
#undef OPENCV_CORE_SPARSE_VECTOR_ACCESS_ALL
#undef OPENCV_CORE_SPARSE_VECTOR_ACCESS
/*
 * Stable depth identifiers for the C ABI. These are translated explicitly to
 * OpenCV depth constants by the shim and are not OpenCV's encoded Mat types.
 */
#define OPENCV_CORE_DEPTH_UINT8 ((int32_t)0)
#define OPENCV_CORE_DEPTH_INT8 ((int32_t)1)
#define OPENCV_CORE_DEPTH_UINT16 ((int32_t)2)
#define OPENCV_CORE_DEPTH_INT16 ((int32_t)3)
#define OPENCV_CORE_DEPTH_INT32 ((int32_t)4)
#define OPENCV_CORE_DEPTH_FLOAT32 ((int32_t)5)
#define OPENCV_CORE_DEPTH_FLOAT64 ((int32_t)6)
#define OPENCV_CORE_DEPTH_FLOAT16 ((int32_t)7)

#define OPENCV_CORE_MAX_CHANNELS ((int32_t)512)

/*
 * Stable norm identifiers for the C ABI. These are translated explicitly to
 * OpenCV norm constants by the shim.
 */
#define OPENCV_CORE_NORM_L1 ((int32_t)1)
#define OPENCV_CORE_NORM_L2 ((int32_t)2)
#define OPENCV_CORE_NORM_INF ((int32_t)3)

/* Stable normalization identifiers, translated explicitly by the shim. */
#define OPENCV_CORE_NORMALIZE_L1 ((int32_t)1)
#define OPENCV_CORE_NORMALIZE_L2 ((int32_t)2)
#define OPENCV_CORE_NORMALIZE_INF ((int32_t)3)
#define OPENCV_CORE_NORMALIZE_MIN_MAX ((int32_t)4)

/*
 * Stable comparison-kind identifiers for the C ABI. These are translated
 * explicitly to OpenCV CmpTypes by the shim and are not cv::CmpTypes values.
 */
#define OPENCV_CORE_COMPARE_EQUAL ((int32_t)0)
#define OPENCV_CORE_COMPARE_NOT_EQUAL ((int32_t)1)
#define OPENCV_CORE_COMPARE_LESS_THAN ((int32_t)2)
#define OPENCV_CORE_COMPARE_LESS_OR_EQUAL ((int32_t)3)
#define OPENCV_CORE_COMPARE_GREATER_THAN ((int32_t)4)
#define OPENCV_CORE_COMPARE_GREATER_OR_EQUAL ((int32_t)5)

/* Stable flip identifiers with the documented cv::flip sign semantics. */
#define OPENCV_CORE_FLIP_VERTICAL ((int32_t)0)
#define OPENCV_CORE_FLIP_HORIZONTAL ((int32_t)1)
#define OPENCV_CORE_FLIP_BOTH_AXES ((int32_t)-1)

/* Stable border identifiers, translated explicitly to cv::BorderTypes. */
#define OPENCV_CORE_BORDER_CONSTANT ((int32_t)0)
#define OPENCV_CORE_BORDER_REPLICATE ((int32_t)1)
#define OPENCV_CORE_BORDER_REFLECT ((int32_t)2)
#define OPENCV_CORE_BORDER_REFLECT_101 ((int32_t)3)
#define OPENCV_CORE_BORDER_WRAP ((int32_t)4)

/*
 * Maps a zero-based one-dimensional coordinate through a stable border kind.
 * On success, out_index is a source coordinate or -1 for an out-of-range
 * constant border coordinate.
 */
opencv_core_status opencv_core_border_interpolate(int32_t position,
                                                  int32_t length,
                                                  int32_t border_kind,
                                                  int32_t *out_index);

/* Stable rotation identifiers, translated explicitly to cv::RotateFlags. */
#define OPENCV_CORE_ROTATE_90_CLOCKWISE ((int32_t)0)
#define OPENCV_CORE_ROTATE_180 ((int32_t)1)
#define OPENCV_CORE_ROTATE_90_COUNTERCLOCKWISE ((int32_t)2)

/* Stable reduction identifiers, translated explicitly by the shim. */
#define OPENCV_CORE_REDUCE_ACROSS_ROWS ((int32_t)0)
#define OPENCV_CORE_REDUCE_ACROSS_COLUMNS ((int32_t)1)
#define OPENCV_CORE_REDUCE_SUM ((int32_t)0)
#define OPENCV_CORE_REDUCE_AVERAGE ((int32_t)1)
#define OPENCV_CORE_REDUCE_MAXIMUM ((int32_t)2)
#define OPENCV_CORE_REDUCE_MINIMUM ((int32_t)3)
#define OPENCV_CORE_REDUCE_SUM_OF_SQUARES ((int32_t)4)
#define OPENCV_CORE_DEFAULT_OUTPUT_DEPTH ((int32_t)-1)

#define OPENCV_CORE_TRANSPOSED_PRODUCT_TRANSPOSE_TIMES_SELF ((uint8_t)0)
#define OPENCV_CORE_TRANSPOSED_PRODUCT_SELF_TIMES_TRANSPOSE ((uint8_t)1)

#define OPENCV_CORE_SAMPLE_ORIENTATION_ROWS ((int32_t)0)
#define OPENCV_CORE_SAMPLE_ORIENTATION_COLUMNS ((int32_t)1)

#define OPENCV_CORE_COVARIANCE_SCALING_UNSCALED ((int32_t)0)
#define OPENCV_CORE_COVARIANCE_SCALING_BY_SAMPLE_COUNT ((int32_t)1)

/*
 * Stable DFT transform-kind identifiers for the C ABI. These are
 * translated explicitly to OpenCV DftFlags by the shim and are not
 * a raw cv::DftFlags mask.
 */
#define OPENCV_CORE_DFT_FORWARD_COMPLEX ((int32_t)0)
#define OPENCV_CORE_DFT_INVERSE_COMPLEX ((int32_t)1)
#define OPENCV_CORE_DFT_INVERSE_REAL ((int32_t)2)
#define OPENCV_CORE_DFT_ROWS_FORWARD_COMPLEX ((int32_t)3)
#define OPENCV_CORE_DFT_ROWS_INVERSE_COMPLEX ((int32_t)4)
#define OPENCV_CORE_DFT_ROWS_INVERSE_REAL ((int32_t)5)
#define OPENCV_CORE_DFT_FORWARD_PACKED ((int32_t)6)
#define OPENCV_CORE_DFT_INVERSE_PACKED ((int32_t)7)
#define OPENCV_CORE_DFT_ROWS_FORWARD_PACKED ((int32_t)8)
#define OPENCV_CORE_DFT_ROWS_INVERSE_PACKED ((int32_t)9)

/*
 * Stable DCT transform-kind identifiers for the C ABI. These are
 * translated explicitly to OpenCV DCT flags by the shim and are not
 * a raw cv::DftFlags / DCT_* mask.
 */
#define OPENCV_CORE_DCT_FORWARD ((int32_t)0)
#define OPENCV_CORE_DCT_INVERSE ((int32_t)1)
#define OPENCV_CORE_DCT_ROWS_FORWARD ((int32_t)2)
#define OPENCV_CORE_DCT_ROWS_INVERSE ((int32_t)3)

/*
 * Stable spectrum-product identifiers for the C ABI. These are
 * translated explicitly to cv::mulSpectrums conjB by the shim and
 * are not a raw OpenCV flag or Boolean.
 */
#define OPENCV_CORE_SPECTRUM_PRODUCT_ORDINARY ((int32_t)0)
#define OPENCV_CORE_SPECTRUM_PRODUCT_CONJUGATE_RIGHT ((int32_t)1)

/* Stable spectrum-representation identifiers for the C ABI. */
#define OPENCV_CORE_SPECTRUM_REPRESENTATION_FULL_COMPLEX ((int32_t)0)
#define OPENCV_CORE_SPECTRUM_REPRESENTATION_PACKED_CCS ((int32_t)1)
#define OPENCV_CORE_SPECTRUM_REPRESENTATION_PACKED_CCS_ROWS ((int32_t)2)

/*
 * Returns a borrowed pointer to the diagnostic for the most recent failed shim
 * operation on the calling thread. The pointer remains valid only until a
 * subsequent shim operation changes that thread's error state. The caller must
 * not free it and must copy it to retain the message.
 */
const char *opencv_core_last_error_message(void);

opencv_core_status
opencv_core_mat_create(opencv_core_mat_handle **out_mat);

opencv_core_status
opencv_core_mat_create_2d(int32_t rows, int32_t columns, int32_t depth,
                          int32_t channels,
                          opencv_core_mat_handle **out_mat);

/*
 * Creates an N-dimensional Mat. ndims is the number of extents in sizes, in
 * iteration order. sizes must be non-null when ndims is positive. Depth and
 * channel identifiers follow the stable C ABI, not OpenCV packed type codes.
 * ndims must not exceed 32 nor the linked OpenCV's native Mat dimension
 * capacity (MatShape::MAX_DIMS = 10 on OpenCV 5.0); a larger count returns
 * OPENCV_CORE_ERROR_INVALID_ARGUMENT before native construction.
 */
opencv_core_status
opencv_core_mat_create_nd(int32_t ndims, const int32_t *sizes, int32_t depth,
                          int32_t channels,
                          opencv_core_mat_handle **out_mat);

/*
 * Creates a temporary 2-D Mat header over caller-owned storage. The header
 * does not allocate, copy, or own the supplied buffer. rows and columns must
 * be positive. byte_count must equal rows * columns * elemSize() for the
 * selected depth and channel count. data must be non-null and aligned to
 * the selected scalar depth. The resulting handle is a temporary
 * external-buffer view: operations that would publish another header
 * sharing that storage are rejected. clone() remains allowed because it
 * allocates independent storage.
 */
opencv_core_status
opencv_core_mat_create_external_2d(int32_t rows, int32_t columns,
                                   int32_t depth, int32_t channels,
                                   void *data, uint64_t byte_count,
                                   opencv_core_mat_handle **out_mat);

/*
 * Creates a temporary 2-D Mat header over caller-owned storage with an
 * explicit row step. byte_count is the accessible capacity beginning at data
 * and must cover rows * row_stride_bytes. OpenCV sets
 * datalimit = datastart + step * rows, so padding after the final logical
 * row is part of the header extent and must exist. row_stride_bytes is the
 * distance between starts of logical rows and must describe a valid Mat step.
 * The resulting handle has the same temporary external-view lifetime rules as
 * opencv_core_mat_create_external_2d. The shim cannot discover the real
 * allocation size; the caller must supply a truthful capacity and live storage.
 */
opencv_core_status
opencv_core_mat_create_external_2d_strided(
    int32_t rows, int32_t columns, int32_t depth, int32_t channels,
    void *data, uint64_t byte_count, uint64_t row_stride_bytes,
    opencv_core_mat_handle **out_mat);

/*
 * Creates a temporary packed N-dimensional Mat header over caller-owned
 * storage. ndims must be in 2 .. 32 and must not exceed the linked OpenCV's
 * native Mat dimension capacity (MatShape::MAX_DIMS = 10 on OpenCV 5.0);
 * sizes must hold ndims positive extents in dimension order. OpenCV computes
 * packed continuous steps; the final dimension varies fastest. byte_count
 * must equal product(sizes) * elemSize() exactly. data must be non-null and
 * aligned to the selected scalar depth. The header does not allocate, copy,
 * or own the buffer, and has the same temporary external-view lifetime rules
 * as opencv_core_mat_create_external_2d. The shim cannot discover the real
 * allocation size; the caller must supply truthful, live storage.
 */
opencv_core_status
opencv_core_mat_create_external_nd(int32_t ndims, const int32_t *sizes,
                                   int32_t depth, int32_t channels,
                                   void *data, uint64_t byte_count,
                                   opencv_core_mat_handle **out_mat);

/*
 * Creates a temporary strided N-dimensional Mat header over caller-owned
 * storage. ndims must be in 2 .. 32 and must not exceed the linked OpenCV's
 * native Mat dimension capacity (MatShape::MAX_DIMS = 10 on OpenCV 5.0).
 * sizes holds ndims positive extents; element_strides holds ndims positive
 * strides measured in COMPLETE Mat elements (elemSize() bytes), not bytes
 * and not scalar channels. The final stride must be 1, and for every
 * i < ndims-1, element_strides[i] >= element_strides[i+1] * sizes[i+1]
 * (non-overlapping, nested layout). Zero-based index (i0, .., in) addresses
 * element data + sum(ik * element_strides[k]) * elemSize().
 *
 * OpenCV sets datalimit = datastart + size[0] * step[0], so byte_count must
 * cover sizes[0] * element_strides[0] complete elements, including padding
 * after the final logical outer block; extra trailing capacity is allowed.
 * data must be non-null and aligned to the selected scalar depth. The shim
 * builds its own full ndims-entry native step array (the final entry is
 * elemSize()); no native size_t array crosses this ABI. The header does not
 * allocate, copy, or own the buffer and has the same temporary external-view
 * lifetime rules as opencv_core_mat_create_external_2d. The shim cannot
 * discover the real allocation size; the caller must supply truthful, live
 * storage.
 */
opencv_core_status opencv_core_mat_create_external_nd_strided(
    int32_t ndims, const int32_t *sizes, const uint64_t *element_strides,
    int32_t depth, int32_t channels, void *data, uint64_t byte_count,
    opencv_core_mat_handle **out_mat);

opencv_core_status
opencv_core_mat_copy(const opencv_core_mat_handle *source,
                     opencv_core_mat_handle **out_mat);

/*
 * Creates an internal callback-scoped lifetime lease. Unlike public Mat copy
 * construction, this is permitted for temporary external-buffer views. The
 * returned header preserves the temporary-view restriction and must not escape
 * the internal borrowing operation that requested it.
 */
opencv_core_status
opencv_core_mat_acquire_borrow_lease(const opencv_core_mat_handle *source,
                                     opencv_core_mat_handle **out_mat);

/*
 * Implementation ABI for cooperating OpenCV Ada module shims. The successful
 * result is a borrowed native cv::Mat pointer represented as void *. Core
 * retains ownership of both the opaque handle and the cv::Mat header. It must
 * not be deleted or retained after the corresponding Ada callback/call scope.
 */
opencv_core_status
opencv_core_mat_resolve_input(const opencv_core_mat_handle *source,
                              void **out_native_mat);

/*
 * As above, but returns a structurally mutable header for OutputArray-like
 * operations. Temporary external-buffer views are rejected because rebinding
 * their header could detach it from caller-owned storage.
 */
opencv_core_status
opencv_core_mat_resolve_output(opencv_core_mat_handle *destination,
                               void **out_native_mat);

/* Borrowed original cv::UMat headers, valid only during the Ada callback/call.
 * Core retains wrapper/header ownership; never delete or retain these pointers.
 * Output resolution permits rebinding the actual header, including Regions.
 * No host Mat conversion or mapping is performed. */
opencv_core_status
opencv_core_umat_resolve_input(const opencv_core_umat_handle *source,
                              void **out_native_umat);

opencv_core_status
opencv_core_umat_resolve_output(opencv_core_umat_handle *destination,
                               void **out_native_umat);

/*
 * Implementation ABI for cooperating OpenCV Ada module shims. The successful
 * result is a borrowed native cv::SparseMat pointer represented as void *.
 * Core retains ownership of both the opaque handle and the cv::SparseMat
 * header. It must not be deleted or retained after the corresponding Ada
 * callback/call scope. There is no temporary external-buffer SparseMat view.
 */
opencv_core_status
opencv_core_sparse_resolve_input(const opencv_core_sparse_mat_handle *source,
                                  void **out_native_sparse_mat);

/*
 * As above, but returns a structurally mutable header. calcHist and other
 * SparseMat& outputs may call SparseMat::create on this header in place.
 */
opencv_core_status
opencv_core_sparse_resolve_output(opencv_core_sparse_mat_handle *destination,
                                   void **out_native_sparse_mat);

opencv_core_status
opencv_core_mat_clone(const opencv_core_mat_handle *source,
                      opencv_core_mat_handle **out_mat);

/*
 * Clusters borrowed Float32 samples with cv::kmeans. Initialization is the
 * stable ABI identifier 0 (random centers) or 1 (k-means++ centers), not an
 * OpenCV flag. All output pointers must be non-null and labels/centers output
 * pointer locations must be distinct. Each supplied output is initialized to
 * null/null/0 before validation or work. Both independently owned handles are
 * allocated before either is published, so every failure leaves safe values in
 * all supplied outputs. The shim rejects arithmetic ranges that cv::kmeans
 * evaluates with signed int before allocation or parallel work.
 */
opencv_core_status
opencv_core_mat_kmeans(const opencv_core_mat_handle *samples,
                       int32_t cluster_count, int32_t maximum_iterations,
                       double epsilon, int32_t attempts,
                       int32_t initialization,
                       opencv_core_mat_handle **out_labels,
                       opencv_core_mat_handle **out_centers,
                       double *out_compactness);

/*
 * Clusters borrowed Float32 samples using borrowed Int32 C1 initial labels.
 * The labels must be a row or column vector with one label per sample. The
 * shim clones and canonicalizes labels before cv::kmeans, so the caller's Mat
 * is never used as its mutable InputOutputArray. subsequent_initialization is
 * the stable ABI identifier 0 (random centers) or 1 (k-means++ centers), not
 * an OpenCV flag. Output initialization, alias rejection, and ownership
 * publication follow opencv_core_mat_kmeans.
 */
opencv_core_status
opencv_core_mat_kmeans_with_initial_labels(
    const opencv_core_mat_handle *samples,
    const opencv_core_mat_handle *initial_labels, int32_t cluster_count,
    int32_t maximum_iterations, double epsilon, int32_t attempts,
    int32_t subsequent_initialization, opencv_core_mat_handle **out_labels,
    opencv_core_mat_handle **out_centers, double *out_compactness);

/*
 * Finds K nearest rows with cv::batchDistance. Queries and candidates are
 * borrowed. kind is the stable ABI identifier 0..4 for L1, L2, squared L2,
 * Hamming, and Hamming2. Each supplied output is initialized to null before
 * validation; output pointer locations must be distinct. On success both
 * independently owned handles are published together. On failure every
 * supplied output remains null. Mask, update, crosscheck, and K=0 mode are
 * intentionally unavailable through this ABI.
 */
opencv_core_status
opencv_core_mat_batch_distance(const opencv_core_mat_handle *queries,
                               const opencv_core_mat_handle *candidates,
                               int32_t neighbor_count, int32_t kind,
                               opencv_core_mat_handle **out_distances,
                               opencv_core_mat_handle **out_indices);

/*
 * Returns a newly allocated, independent Mat with rows and columns exchanged.
 * The result preserves source type, including depth and channel count.
 */
opencv_core_status
opencv_core_mat_transpose(const opencv_core_mat_handle *source,
                          opencv_core_mat_handle **out_mat);

/*
 * Returns a newly allocated, independent Mat with source dimensions and type.
 * flip_kind reverses rows (VERTICAL), columns (HORIZONTAL), or both axes.
 */
opencv_core_status
opencv_core_mat_flip(const opencv_core_mat_handle *source, int32_t flip_kind,
                     opencv_core_mat_handle **out_mat);

/*
 * Returns a newly allocated, independent Mat with source dimensions and type.
 * axis is 0 (each row) or 1 (each column). descending is 0 (ascending) or 1
 * (descending). source is borrowed. The result does not share storage with
 * source. cv::sort requires a single-channel source of a supported depth.
 */
opencv_core_status
opencv_core_mat_sort(const opencv_core_mat_handle *source, uint8_t axis,
                     uint8_t descending, opencv_core_mat_handle **out_mat);

/*
 * Returns a newly allocated, independent Int32 single-channel Mat of source
 * size. axis is 0 (each row) or 1 (each column). descending is 0 (ascending)
 * or 1 (descending). source is borrowed. The result stores zero-based original
 * column indices when axis is 0 and original row indices when axis is 1.
 * cv::sortIdx requires a single-channel source of a supported depth.
 */
opencv_core_status
opencv_core_mat_sort_indices(const opencv_core_mat_handle *source, uint8_t axis,
                             uint8_t descending,
                             opencv_core_mat_handle **out_mat);

/*
 * Returns a newly allocated, independent Mat with the requested border. The
 * border kind is a stable ABI identifier. isolated is uint8_t false (0) or
 * true (1); true restricts Region extrapolation to Region boundaries.
 */
opencv_core_status
opencv_core_mat_copy_make_border(const opencv_core_mat_handle *source,
                                 int32_t top, int32_t bottom, int32_t left,
                                 int32_t right, int32_t border_kind,
                                 const opencv_core_scalar *value,
                                 uint8_t isolated,
                                 opencv_core_mat_handle **out_mat);

/*
 * Returns a newly allocated, independent Mat rotated by a multiple of 90
 * degrees. The result preserves source type; 90-degree rotations exchange
 * rows and columns, while a 180-degree rotation preserves source dimensions.
 */
opencv_core_status
opencv_core_mat_rotate(const opencv_core_mat_handle *source, int32_t rotation_kind,
                       opencv_core_mat_handle **out_mat);

/*
 * Returns a newly allocated, independent Mat containing row_repetitions by
 * column_repetitions tiles of source. Both counts must be positive. Source
 * type is preserved, including depth and channel count.
 */
opencv_core_status
opencv_core_mat_repeat(const opencv_core_mat_handle *source,
                       int32_t row_repetitions, int32_t column_repetitions,
                       opencv_core_mat_handle **out_mat);

/*
 * Reduces a two-dimensional Mat along the requested axis. output_depth is a
 * stable depth identifier, or OPENCV_CORE_DEFAULT_OUTPUT_DEPTH to use cv::reduce
 * default dtype behavior. The result is a newly owned Mat handle.
 */
opencv_core_status
opencv_core_mat_reduce(const opencv_core_mat_handle *source, int32_t axis,
                       int32_t reduction_kind, int32_t output_depth,
                       opencv_core_mat_handle **out_mat);

/*
 * Returns a newly owned CV_32SC1 Mat of zero-based extremum indices. axis uses
 * OPENCV_CORE_REDUCE_ACROSS_ROWS or OPENCV_CORE_REDUCE_ACROSS_COLUMNS;
 * last_index is 0 for first occurrence and 1 for last occurrence.
 */
opencv_core_status
opencv_core_mat_reduce_arg_min(const opencv_core_mat_handle *source,
                               int32_t axis, uint8_t last_index,
                               opencv_core_mat_handle **out_mat);

opencv_core_status
opencv_core_mat_reduce_arg_max(const opencv_core_mat_handle *source,
                               int32_t axis, uint8_t last_index,
                               opencv_core_mat_handle **out_mat);

/*
 * Horizontally concatenates count borrowed source Mats in input order. Inputs
 * must have identical row counts and complete types. An empty input collection
 * produces an empty Mat. On success out_mat receives one independently owned
 * Mat handle.
 */
opencv_core_status
opencv_core_mat_hconcat(const opencv_core_mat_handle *const *sources,
                        int32_t count, opencv_core_mat_handle **out_mat);

/*
 * Vertically concatenates count borrowed source Mats in input order. Inputs
 * must have identical column counts and complete types. An empty input
 * collection produces an empty Mat. On success out_mat receives one
 * independently owned Mat handle.
 */
opencv_core_status
opencv_core_mat_vconcat(const opencv_core_mat_handle *const *sources,
                        int32_t count, opencv_core_mat_handle **out_mat);

/*
 * Splits a non-empty Mat into count independently owned, single-channel Mat
 * handles. count must equal source's channel count. out_mats must reference
 * count writable handle slots; all slots are initialized to null before work
 * begins. The caller owns each returned handle and must destroy it. For an
 * empty source, count must be zero and no output handles are returned.
 */
opencv_core_status
opencv_core_mat_split(const opencv_core_mat_handle *source,
                      opencv_core_mat_handle **out_mats, int32_t count);

/*
 * Extracts the zero-based channel from source into one independently owned,
 * single-channel Mat handle. channel must be less than source's channel count.
 * source may be empty; it then has one channel and channel must be zero.
 */
opencv_core_status
opencv_core_mat_extract_channel(const opencv_core_mat_handle *source,
                                int32_t channel,
                                opencv_core_mat_handle **out_mat);

/*
 * Copies the single channel in source into the zero-based channel of the
 * preallocated destination. Source and destination must have identical
 * dimensions and depth; channel must be less than destination's channel count.
 * Destination storage is modified in place.
 */
opencv_core_status
opencv_core_mat_insert_channel(const opencv_core_mat_handle *source,
                                opencv_core_mat_handle *destination,
                                int32_t channel);

/*
 * Mixes channels between preallocated Mat collections. sources and
 * destinations are borrowed arrays of handles. from_to contains pair_count
 * flattened source/destination channel pairs; a negative source channel
 * zero-fills its destination channel.
 */
opencv_core_status
opencv_core_mat_mix_channels(const opencv_core_mat_handle *const *sources,
                             int32_t source_count,
                             opencv_core_mat_handle *const *destinations,
                             int32_t destination_count,
                             const int32_t *from_to, int32_t pair_count);

/*
 * Merges count non-empty Mats with identical dimensions and depth. Each input
 * may have multiple channels; their channels are concatenated in input order.
 * sources is borrowed and remains owned by the caller. count must be positive
 * and the total channel count must not exceed OPENCV_CORE_MAX_CHANNELS. On
 * success out_mat receives one independently owned Mat handle.
 */
opencv_core_status
opencv_core_mat_merge(const opencv_core_mat_handle *const *sources,
                      int32_t count, opencv_core_mat_handle **out_mat);

/*
 * Copies source into destination. Destination is allocated or reallocated to
 * source's shape and type when necessary. Exact self-copy is supported;
 * partially overlapping source and destination storage is not supported.
 */
opencv_core_status
opencv_core_mat_copy_to(const opencv_core_mat_handle *source,
                        opencv_core_mat_handle *destination);

/*
 * Copies source elements selected by mask into destination. Mask must be a
 * same-sized single-channel UInt8 Mat; any nonzero value selects the complete
 * source element, including every channel. If destination is allocated or
 * reallocated, unselected elements are initialized to zero; otherwise they
 * retain their previous values. Exact self-copy is supported; partially
 * overlapping source and destination storage is not supported.
 */
opencv_core_status
opencv_core_mat_copy_to_masked(const opencv_core_mat_handle *source,
                               opencv_core_mat_handle *destination,
                               const opencv_core_mat_handle *mask);

/*
 * Converts source data to the requested depth, preserving its channel count,
 * using OpenCV's saturating alpha * source + beta transformation.
 */
opencv_core_status
opencv_core_mat_convert_to(const opencv_core_mat_handle *source,
                           int32_t depth, double scale, double offset,
                           opencv_core_mat_handle **out_mat);

/* Destination reuse/reallocation, overlap, empty and failure conventions are
 * as for umat_convert_to_into above. Temporary external/selected destinations
 * are rejected before native mutation; temporary sources are allowed. */
opencv_core_status opencv_core_mat_convert_to_into(
    const opencv_core_mat_handle *source, opencv_core_mat_handle *destination,
    int32_t depth, double scale, double offset);

/*
 * Returns a newly allocated UInt8 Mat with source's shape and channel count.
 * Each component is converted by OpenCV as saturate_cast<uchar>(abs(source *
 * scale + offset)).
 */
opencv_core_status
opencv_core_mat_convert_scale_abs(const opencv_core_mat_handle *source,
                                  double scale, double offset,
                                  opencv_core_mat_handle **out_mat);

/*
 * Applies a 256-entry lookup table with cv::LUT. Source must have CV_8U
 * or CV_8S depth. The table must contain exactly 256 continuous elements
 * and either one channel or the same channel count as source. The result
 * has source's shape and channel count, the table's depth, and newly
 * owned independent storage. CV_16F tables are not supported.
 */
opencv_core_status
opencv_core_mat_apply_lut(const opencv_core_mat_handle *source,
                          const opencv_core_mat_handle *lut,
                          opencv_core_mat_handle **out_mat);

/*
 * Returns a newly allocated, independent Mat containing the per-element
 * square root of source via cv::sqrt. Source must have CV_32F or CV_64F
 * depth. The result has source's shape, depth, and channel count.
 */
opencv_core_status
opencv_core_mat_sqrt(const opencv_core_mat_handle *source,
                     opencv_core_mat_handle **out_mat);

/*
 * Returns a newly allocated, independent Mat containing the per-element
 * exponential of source via cv::exp. Source must have CV_32F or CV_64F
 * depth. The result has source's shape, depth, and channel count.
 */
opencv_core_status
opencv_core_mat_exp(const opencv_core_mat_handle *source,
                    opencv_core_mat_handle **out_mat);

/*
 * Returns a newly allocated, independent Mat containing the per-element
 * natural logarithm of source via cv::log. Source must have CV_32F or
 * CV_64F depth. The result has source's shape, depth, and channel count.
 */
opencv_core_status
opencv_core_mat_log(const opencv_core_mat_handle *source,
                    opencv_core_mat_handle **out_mat);

/*
 * Returns a newly allocated, independent Mat containing each source
 * element raised to power via cv::pow. Integer powers support the
 * integer and floating depths that OpenCV implements; non-integer
 * powers require CV_32F or CV_64F. The result has source's shape,
 * depth, and channel count.
 */
opencv_core_status
opencv_core_mat_pow(const opencv_core_mat_handle *source, double power,
                    opencv_core_mat_handle **out_mat);

/*
 * Returns a newly allocated, independent Mat containing the per-element
 * magnitude of matching (x, y) pairs via cv::magnitude. X and Y must have
 * CV_32F or CV_64F depth and identical size and type. The result has X's
 * shape, depth, and channel count.
 */
opencv_core_status opencv_core_mat_magnitude_into(
    const opencv_core_mat_handle *x, const opencv_core_mat_handle *y,
    opencv_core_mat_handle *destination);
opencv_core_status opencv_core_mat_phase_into(
    const opencv_core_mat_handle *x, const opencv_core_mat_handle *y,
    uint8_t angle_in_degrees, opencv_core_mat_handle *destination);
opencv_core_status opencv_core_umat_magnitude_into(
    const opencv_core_umat_handle *x, const opencv_core_umat_handle *y,
    opencv_core_umat_handle *destination);
opencv_core_status opencv_core_umat_phase_into(
    const opencv_core_umat_handle *x, const opencv_core_umat_handle *y,
    uint8_t angle_in_degrees, opencv_core_umat_handle *destination);

opencv_core_status
opencv_core_mat_magnitude(const opencv_core_mat_handle *x,
                          const opencv_core_mat_handle *y,
                          opencv_core_mat_handle **out_mat);

/*
 * Returns a newly allocated, independent Mat containing the per-element
 * phase of matching (x, y) pairs via cv::phase. X and Y must have
 * CV_32F or CV_64F depth and identical size and type. angle_in_degrees
 * is uint8_t false (0) or true (1). The result has X's shape, depth,
 * and channel count.
 */
opencv_core_status
opencv_core_mat_phase(const opencv_core_mat_handle *x,
                      const opencv_core_mat_handle *y,
                      uint8_t angle_in_degrees,
                      opencv_core_mat_handle **out_mat);

/*
 * Returns two newly allocated, independent Mats containing the per-element
 * magnitude and phase of matching (x, y) pairs via cv::cartToPolar. X and Y
 * must have CV_32F or CV_64F depth and identical size and type.
 * angle_in_degrees is uint8_t false (0) or true (1). Both results have X's
 * shape, depth, and channel count. Both output pointer arguments must be
 * non-null and distinct. On success both returned handles are independently
 * owned. On any failure both outputs remain null.
 */
opencv_core_status
opencv_core_mat_cart_to_polar(const opencv_core_mat_handle *x,
                              const opencv_core_mat_handle *y,
                              uint8_t angle_in_degrees,
                              opencv_core_mat_handle **out_magnitude,
                              opencv_core_mat_handle **out_angle);

/*
 * Returns two newly allocated, independent Mats containing the per-element
 * Cartesian coordinates of matching (magnitude, angle) pairs via
 * cv::polarToCart. Angle must have CV_32F or CV_64F depth and determines
 * both output sizes and types. An empty Magnitude is treated as unit
 * magnitude; a non-empty Magnitude must have the same size and type as
 * Angle. angle_in_degrees is uint8_t false (0) or true (1). Both output
 * pointer arguments must be non-null and distinct. On success both
 * returned handles are independently owned. On any failure both outputs
 * remain null.
 */
opencv_core_status
opencv_core_mat_polar_to_cart(const opencv_core_mat_handle *magnitude,
                              const opencv_core_mat_handle *angle,
                              uint8_t angle_in_degrees,
                              opencv_core_mat_handle **out_x,
                              opencv_core_mat_handle **out_y);

/*
 * Returns a newly allocated, independent Mat normalized with no mask and the
 * same depth as source. For norm modes beta is ignored by OpenCV; for min/max
 * mode alpha and beta define the destination range.
 */
opencv_core_status
opencv_core_mat_normalize(const opencv_core_mat_handle *source,
                          int32_t normalize_kind, double alpha, double beta,
                          opencv_core_mat_handle **out_mat);

/* Uses the actual mutable destination header and dense_normalize compatibility.
 * Matching storage (including Regions) is reused; mismatches may reallocate.
 * Null handles, invalid kinds, and temporary Mat destinations reject before
 * mutation. Native failures do not guarantee destination preservation. Exact
 * self/same-layout aliases are supported, not arbitrary partial overlap. */
opencv_core_status opencv_core_mat_normalize_into(
    const opencv_core_mat_handle *source, opencv_core_mat_handle *destination,
    int32_t kind, double alpha, double beta);

/*
 * Adds or subtracts two Mats with identical dimensions and type. Each returns
 * a newly allocated, independent result with the same type as its operands.
 */
opencv_core_status
opencv_core_mat_add(const opencv_core_mat_handle *left,
                    const opencv_core_mat_handle *right,
                    opencv_core_mat_handle **out_mat);

opencv_core_status
opencv_core_mat_subtract(const opencv_core_mat_handle *left,
                         const opencv_core_mat_handle *right,
                         opencv_core_mat_handle **out_mat);

/* Actual native output headers: compatible storage (including Regions) is
 * reused; mismatches may reallocate/detach. Exact same-layout input/output
 * aliases are supported, not arbitrary partial overlaps. Null handles and
 * temporary Mat destinations reject before mutation. Native errors need not
 * preserve the destination. Float16/empty compatibility follows add/subtract.
 * UMat remains native at this boundary; OpenCV controls execution/fallback. */
opencv_core_status opencv_core_mat_add_into(
    const opencv_core_mat_handle *left, const opencv_core_mat_handle *right,
    opencv_core_mat_handle *destination);
opencv_core_status opencv_core_mat_subtract_into(
    const opencv_core_mat_handle *left, const opencv_core_mat_handle *right,
    opencv_core_mat_handle *destination);
opencv_core_status opencv_core_umat_add_into(
    const opencv_core_umat_handle *left, const opencv_core_umat_handle *right,
    opencv_core_umat_handle *destination);
opencv_core_status opencv_core_umat_subtract_into(
    const opencv_core_umat_handle *left, const opencv_core_umat_handle *right,
    opencv_core_umat_handle *destination);

/*
 * Multiplies or divides two Mats with identical dimensions and type using an
 * OpenCV scale of 1.0. Each returns an independent result of the same type.
 */
opencv_core_status
opencv_core_mat_multiply(const opencv_core_mat_handle *left,
                         const opencv_core_mat_handle *right,
                         opencv_core_mat_handle **out_mat);

/* Actual native multiplication destination; scale=1, dtype=-1. Reuse,
 * aliasing and pre-native failure rules match add_into/subtract_into above.
 * Float16 and empty compatibility follow the allocation-returning multiply. */
opencv_core_status opencv_core_mat_multiply_into(
    const opencv_core_mat_handle *left, const opencv_core_mat_handle *right,
    opencv_core_mat_handle *destination);
opencv_core_status opencv_core_umat_multiply_into(
    const opencv_core_umat_handle *left, const opencv_core_umat_handle *right,
    opencv_core_umat_handle *destination);

/* Same destination/alias/capability rules; compute old left / old right.
 * Zero denominators and Float16/empty behavior follow the existing helper. */
opencv_core_status opencv_core_mat_divide_into(
    const opencv_core_mat_handle *left, const opencv_core_mat_handle *right,
    opencv_core_mat_handle *destination);
opencv_core_status opencv_core_umat_divide_into(
    const opencv_core_umat_handle *left, const opencv_core_umat_handle *right,
    opencv_core_umat_handle *destination);

opencv_core_status
opencv_core_mat_divide(const opencv_core_mat_handle *left,
                       const opencv_core_mat_handle *right,
                       opencv_core_mat_handle **out_mat);

/*
 * Calculates the OpenCV absolute difference of two Mats with identical
 * dimensions and type, returning an independently allocated result.
 */
opencv_core_status
opencv_core_mat_abs_diff(const opencv_core_mat_handle *left,
                         const opencv_core_mat_handle *right,
                         opencv_core_mat_handle **out_mat);

/* Actual native outputs: compatible whole/Region storage is reused;
 * mismatches may reallocate. Exact/same-layout aliases are supported, not
 * arbitrary partial overlap. Temporary Mat destinations are forbidden.
 * Null/capability failures preserve destination; native failures need not. */
opencv_core_status opencv_core_mat_abs_diff_into(
    const opencv_core_mat_handle *left, const opencv_core_mat_handle *right,
    opencv_core_mat_handle *destination);
opencv_core_status opencv_core_umat_abs_diff_into(
    const opencv_core_umat_handle *left, const opencv_core_umat_handle *right,
    opencv_core_umat_handle *destination);

/*
 * Calculates the OpenCV per-element minimum or maximum of two Mats with
 * identical dimensions and type, returning an independently allocated result.
 */
opencv_core_status
opencv_core_mat_minimum(const opencv_core_mat_handle *left,
                        const opencv_core_mat_handle *right,
                        opencv_core_mat_handle **out_mat);

opencv_core_status
opencv_core_mat_maximum(const opencv_core_mat_handle *left,
                        const opencv_core_mat_handle *right,
                        opencv_core_mat_handle **out_mat);

/* Actual native destination, with the same reuse/capability/failure boundary
 * as abs_diff_into. Exact aliases retain native floating SIMD/tail semantics,
 * not unconditional NaN/zero-sign parity with independent output. */
opencv_core_status opencv_core_mat_minimum_into(
    const opencv_core_mat_handle *left, const opencv_core_mat_handle *right,
    opencv_core_mat_handle *destination);
opencv_core_status opencv_core_mat_maximum_into(
    const opencv_core_mat_handle *left, const opencv_core_mat_handle *right,
    opencv_core_mat_handle *destination);
opencv_core_status opencv_core_umat_minimum_into(
    const opencv_core_umat_handle *left, const opencv_core_umat_handle *right,
    opencv_core_umat_handle *destination);
opencv_core_status opencv_core_umat_maximum_into(
    const opencv_core_umat_handle *left, const opencv_core_umat_handle *right,
    opencv_core_umat_handle *destination);

/* Owned, independently computed UMat results; operands remain UMat-native. */
#define OPENCV_CORE_DECLARE_UMAT_ARITHMETIC(NAME)                         \
opencv_core_status opencv_core_umat_##NAME(                                \
    const opencv_core_umat_handle *left,                                    \
    const opencv_core_umat_handle *right,                                   \
    opencv_core_umat_handle **out);
OPENCV_CORE_DECLARE_UMAT_ARITHMETIC(add)
OPENCV_CORE_DECLARE_UMAT_ARITHMETIC(subtract)
OPENCV_CORE_DECLARE_UMAT_ARITHMETIC(multiply)
OPENCV_CORE_DECLARE_UMAT_ARITHMETIC(divide)
OPENCV_CORE_DECLARE_UMAT_ARITHMETIC(abs_diff)
OPENCV_CORE_DECLARE_UMAT_ARITHMETIC(minimum)
OPENCV_CORE_DECLARE_UMAT_ARITHMETIC(maximum)
#undef OPENCV_CORE_DECLARE_UMAT_ARITHMETIC

/*
 * Returns alpha * left + beta * right + gamma for two Mats with identical
 * dimensions and type, using the same output type and independent storage.
 * CV_16F operands use native cv::addWeighted on OpenCV 5.0. On supported
 * OpenCV 4.x releases they are widened to CV_32F, OpenCV's optimized
 * CV_32F addWeighted is executed, and the result is narrowed to CV_16F.
 * Exact CV_16F bits are not promised across OpenCV versions, architectures,
 * SIMD dispatch, or scalar-tail placement.
 */
opencv_core_status
opencv_core_mat_add_weighted(const opencv_core_mat_handle *left, double alpha,
                             const opencv_core_mat_handle *right, double beta,
                             double gamma, opencv_core_mat_handle **out_mat);

/*
 * Returns scale * left + right for two Mats with identical dimensions and
 * type, using cv::scaleAdd. The result has the same type and independent
 * storage. Depths below CV_32F use OpenCV's addWeighted path: 8- and
 * 16-bit integer depths saturate; CV_32S does not. CV_16F operands are
 * handled internally as CV_16F -> CV_32F -> cv::scaleAdd -> CV_16F, with
 * the scalar coefficient narrowed to Float32 before execution.
 */
opencv_core_status
opencv_core_mat_scale_add(const opencv_core_mat_handle *left, double scale,
                          const opencv_core_mat_handle *right,
                          opencv_core_mat_handle **out_mat);

/* Owned UMat results. Float16 compatibility uses UMat temporaries only;
 * addWeighted retains double coefficients, scaleAdd narrows scale to float. */
opencv_core_status opencv_core_umat_add_weighted(
    const opencv_core_umat_handle *left, double alpha,
    const opencv_core_umat_handle *right, double beta, double gamma,
    opencv_core_umat_handle **out);
opencv_core_status opencv_core_umat_scale_add(
    const opencv_core_umat_handle *left, double scale,
    const opencv_core_umat_handle *right, opencv_core_umat_handle **out);

/* Write into the actual destination through the allocation forms' helpers.
 * Compatible storage/Regions are reused; mismatches detach. Exact/same-layout
 * aliases are supported, arbitrary partial overlap is not. Null handles and
 * temporary Mat destinations fail before execution without changing output.
 * No arbitrary post-native failure atomicity is promised. Source semantic
 * policy belongs to Ada, not these raw ABI functions. */
opencv_core_status opencv_core_mat_add_weighted_into(
    const opencv_core_mat_handle *left, double alpha,
    const opencv_core_mat_handle *right, double beta, double gamma,
    opencv_core_mat_handle *destination);
opencv_core_status opencv_core_umat_add_weighted_into(
    const opencv_core_umat_handle *left, double alpha,
    const opencv_core_umat_handle *right, double beta, double gamma,
    opencv_core_umat_handle *destination);
opencv_core_status opencv_core_mat_scale_add_into(
    const opencv_core_mat_handle *left, double scale,
    const opencv_core_mat_handle *right, opencv_core_mat_handle *destination);
opencv_core_status opencv_core_umat_scale_add_into(
    const opencv_core_umat_handle *left, double scale,
    const opencv_core_umat_handle *right, opencv_core_umat_handle *destination);

/* Unmasked bitwise operations preserve the complete stored bit pattern. */
/* UMat-only bitwise operations: sources, masks and results remain UMat. */
/* Into calls retain native masked reuse/reallocation semantics. Required
 * handles are nonnull; temporary Mat destinations are forbidden. Exact and
 * same-layout source aliases are supported, not partial overlap or mask aliases.
 * Pre-native rejection does not modify destination; native failures need not
 * be atomic. No ownership transfer occurs. */
#define OPENCV_CORE_DECLARE_BITWISE_INTO(KIND, NAME) \
opencv_core_status opencv_core_##KIND##_bitwise_##NAME##_into( \
    const opencv_core_##KIND##_handle *left, \
    const opencv_core_##KIND##_handle *right, \
    opencv_core_##KIND##_handle *destination); \
opencv_core_status opencv_core_##KIND##_bitwise_##NAME##_masked_into( \
    const opencv_core_##KIND##_handle *left, \
    const opencv_core_##KIND##_handle *right, \
    const opencv_core_##KIND##_handle *mask, \
    opencv_core_##KIND##_handle *destination);
OPENCV_CORE_DECLARE_BITWISE_INTO(mat, and)
OPENCV_CORE_DECLARE_BITWISE_INTO(mat, or)
OPENCV_CORE_DECLARE_BITWISE_INTO(mat, xor)
OPENCV_CORE_DECLARE_BITWISE_INTO(umat, and)
OPENCV_CORE_DECLARE_BITWISE_INTO(umat, or)
OPENCV_CORE_DECLARE_BITWISE_INTO(umat, xor)
#undef OPENCV_CORE_DECLARE_BITWISE_INTO
opencv_core_status opencv_core_mat_bitwise_not_into(
    const opencv_core_mat_handle *source, opencv_core_mat_handle *destination);
opencv_core_status opencv_core_mat_bitwise_not_masked_into(
    const opencv_core_mat_handle *source, const opencv_core_mat_handle *mask,
    opencv_core_mat_handle *destination);
opencv_core_status opencv_core_umat_bitwise_not_into(
    const opencv_core_umat_handle *source, opencv_core_umat_handle *destination);
opencv_core_status opencv_core_umat_bitwise_not_masked_into(
    const opencv_core_umat_handle *source, const opencv_core_umat_handle *mask,
    opencv_core_umat_handle *destination);

opencv_core_status opencv_core_umat_bitwise_and(const opencv_core_umat_handle *left,
    const opencv_core_umat_handle *right, opencv_core_umat_handle **out);
opencv_core_status opencv_core_umat_bitwise_or(const opencv_core_umat_handle *left,
    const opencv_core_umat_handle *right, opencv_core_umat_handle **out);
opencv_core_status opencv_core_umat_bitwise_xor(const opencv_core_umat_handle *left,
    const opencv_core_umat_handle *right, opencv_core_umat_handle **out);
opencv_core_status opencv_core_umat_bitwise_not(const opencv_core_umat_handle *source,
    opencv_core_umat_handle **out);
opencv_core_status opencv_core_umat_bitwise_and_masked(
    const opencv_core_umat_handle *left, const opencv_core_umat_handle *right,
    const opencv_core_umat_handle *mask, opencv_core_umat_handle **out);
opencv_core_status opencv_core_umat_bitwise_or_masked(
    const opencv_core_umat_handle *left, const opencv_core_umat_handle *right,
    const opencv_core_umat_handle *mask, opencv_core_umat_handle **out);
opencv_core_status opencv_core_umat_bitwise_xor_masked(
    const opencv_core_umat_handle *left, const opencv_core_umat_handle *right,
    const opencv_core_umat_handle *mask, opencv_core_umat_handle **out);
opencv_core_status opencv_core_umat_bitwise_not_masked(
    const opencv_core_umat_handle *source, const opencv_core_umat_handle *mask,
    opencv_core_umat_handle **out);
opencv_core_status opencv_core_umat_in_range_scalar(
    const opencv_core_umat_handle *source, const opencv_core_scalar *lower,
    const opencv_core_scalar *upper, opencv_core_umat_handle **out);
opencv_core_status opencv_core_umat_normalize(
    const opencv_core_umat_handle *source, int32_t kind, double alpha,
    double beta, opencv_core_umat_handle **out);
/* Same destination/alias/failure contract as mat_normalize_into; UMat-native. */
opencv_core_status opencv_core_umat_normalize_into(
    const opencv_core_umat_handle *source, opencv_core_umat_handle *destination,
    int32_t kind, double alpha, double beta);
/* Reusable unary outputs: native creation reuses compatible storage and
 * detaches mismatched storage. Temporary Mat destinations are prohibited. */
opencv_core_status opencv_core_mat_sqrt_into(
    const opencv_core_mat_handle *source, opencv_core_mat_handle *destination);
opencv_core_status opencv_core_mat_exp_into(
    const opencv_core_mat_handle *source, opencv_core_mat_handle *destination);
opencv_core_status opencv_core_mat_log_into(
    const opencv_core_mat_handle *source, opencv_core_mat_handle *destination);
opencv_core_status opencv_core_mat_pow_into(
    const opencv_core_mat_handle *source, double power,
    opencv_core_mat_handle *destination);
opencv_core_status opencv_core_umat_sqrt_into(
    const opencv_core_umat_handle *source, opencv_core_umat_handle *destination);
opencv_core_status opencv_core_umat_exp_into(
    const opencv_core_umat_handle *source, opencv_core_umat_handle *destination);
opencv_core_status opencv_core_umat_log_into(
    const opencv_core_umat_handle *source, opencv_core_umat_handle *destination);
opencv_core_status opencv_core_umat_pow_into(
    const opencv_core_umat_handle *source, double power,
    opencv_core_umat_handle *destination);

opencv_core_status opencv_core_umat_sqrt(
    const opencv_core_umat_handle *source, opencv_core_umat_handle **out);
opencv_core_status opencv_core_umat_exp(
    const opencv_core_umat_handle *source, opencv_core_umat_handle **out);
opencv_core_status opencv_core_umat_log(
    const opencv_core_umat_handle *source, opencv_core_umat_handle **out);
opencv_core_status opencv_core_umat_pow(
    const opencv_core_umat_handle *source, double power,
    opencv_core_umat_handle **out);
opencv_core_status opencv_core_umat_magnitude(
    const opencv_core_umat_handle *x, const opencv_core_umat_handle *y,
    opencv_core_umat_handle **out);
opencv_core_status opencv_core_umat_phase(
    const opencv_core_umat_handle *x, const opencv_core_umat_handle *y,
    uint8_t degrees, opencv_core_umat_handle **out);
/* Both output locations must be distinct. Failure clears both outputs;
 * success transfers two independently owned UMat headers to the caller. */
opencv_core_status opencv_core_umat_cart_to_polar(
    const opencv_core_umat_handle *x, const opencv_core_umat_handle *y,
    uint8_t degrees, opencv_core_umat_handle **m, opencv_core_umat_handle **a);
opencv_core_status opencv_core_umat_polar_to_cart(
    const opencv_core_umat_handle *m, const opencv_core_umat_handle *a,
    uint8_t degrees, opencv_core_umat_handle **x, opencv_core_umat_handle **y);

/* Paired reusable outputs: all handles are required, outputs must differ
 * from each other and both sources. Overlapping storage through distinct
 * headers is unsupported. Temporary Mat outputs are forbidden. Flags are
 * 0/1. Preflight failure preserves both outputs; native failure does not
 * promise rollback. Empty (not null) magnitude means unit magnitude. */
opencv_core_status opencv_core_mat_cart_to_polar_into(
    const opencv_core_mat_handle *x, const opencv_core_mat_handle *y,
    uint8_t angle_in_degrees,
    opencv_core_mat_handle *magnitude_destination,
    opencv_core_mat_handle *angle_destination);
opencv_core_status opencv_core_mat_polar_to_cart_into(
    const opencv_core_mat_handle *magnitude, const opencv_core_mat_handle *angle,
    uint8_t angle_in_degrees, opencv_core_mat_handle *x_destination,
    opencv_core_mat_handle *y_destination);
opencv_core_status opencv_core_umat_cart_to_polar_into(
    const opencv_core_umat_handle *x, const opencv_core_umat_handle *y,
    uint8_t angle_in_degrees,
    opencv_core_umat_handle *magnitude_destination,
    opencv_core_umat_handle *angle_destination);
opencv_core_status opencv_core_umat_polar_to_cart_into(
    const opencv_core_umat_handle *magnitude, const opencv_core_umat_handle *angle,
    uint8_t angle_in_degrees, opencv_core_umat_handle *x_destination,
    opencv_core_umat_handle *y_destination);

opencv_core_status opencv_core_umat_compare(
    const opencv_core_umat_handle *left, const opencv_core_umat_handle *right,
    int32_t comparison_kind, opencv_core_umat_handle **out);

opencv_core_status
opencv_core_mat_bitwise_and(const opencv_core_mat_handle *left,
                            const opencv_core_mat_handle *right,
                            opencv_core_mat_handle **out_mat);

opencv_core_status
opencv_core_mat_bitwise_or(const opencv_core_mat_handle *left,
                           const opencv_core_mat_handle *right,
                           opencv_core_mat_handle **out_mat);

opencv_core_status
opencv_core_mat_bitwise_xor(const opencv_core_mat_handle *left,
                            const opencv_core_mat_handle *right,
                            opencv_core_mat_handle **out_mat);

opencv_core_status
opencv_core_mat_bitwise_not(const opencv_core_mat_handle *source,
                            opencv_core_mat_handle **out_mat);

/* Masked operations accept a same-sized, single-channel UInt8 mask. */
opencv_core_status
opencv_core_mat_bitwise_and_masked(const opencv_core_mat_handle *left,
                                   const opencv_core_mat_handle *right,
                                   const opencv_core_mat_handle *mask,
                                   opencv_core_mat_handle **out_mat);

opencv_core_status
opencv_core_mat_bitwise_or_masked(const opencv_core_mat_handle *left,
                                  const opencv_core_mat_handle *right,
                                  const opencv_core_mat_handle *mask,
                                  opencv_core_mat_handle **out_mat);

opencv_core_status
opencv_core_mat_bitwise_xor_masked(const opencv_core_mat_handle *left,
                                   const opencv_core_mat_handle *right,
                                   const opencv_core_mat_handle *mask,
                                   opencv_core_mat_handle **out_mat);

opencv_core_status
opencv_core_mat_bitwise_not_masked(const opencv_core_mat_handle *source,
                                   const opencv_core_mat_handle *mask,
                                   opencv_core_mat_handle **out_mat);

/* Produces a UInt8 single-channel inclusive range mask for one to four channels. */
opencv_core_status
opencv_core_mat_in_range_scalar(const opencv_core_mat_handle *source,
                                const opencv_core_scalar *lower,
                                const opencv_core_scalar *upper,
                                opencv_core_mat_handle **out_mat);

/*
 * Compares two single-channel Mats with identical rows, columns, and depth.
 * Returns an independently allocated UInt8 single-channel mask with 255 where
 * the comparison is true and 0 otherwise. Non-contiguous views are supported.
 */
opencv_core_status
opencv_core_mat_compare(const opencv_core_mat_handle *left,
                        const opencv_core_mat_handle *right,
                        int32_t comparison_kind,
                        opencv_core_mat_handle **out_mat);

/* Reuses compatible native output storage; mismatches rebind only destination.
 * Temporary Mat destinations are rejected. No post-native failure atomicity
 * or arbitrary partial-overlap guarantee. Float16 requires OpenCV 5.0+.
 */
opencv_core_status opencv_core_mat_compare_into(
    const opencv_core_mat_handle *left, const opencv_core_mat_handle *right,
    int32_t comparison_kind, opencv_core_mat_handle *destination);
opencv_core_status opencv_core_umat_compare_into(
    const opencv_core_umat_handle *left, const opencv_core_umat_handle *right,
    int32_t comparison_kind, opencv_core_umat_handle *destination);
opencv_core_status opencv_core_mat_in_range_scalar_into(
    const opencv_core_mat_handle *source, const opencv_core_scalar *lower,
    const opencv_core_scalar *upper, opencv_core_mat_handle *destination);
opencv_core_status opencv_core_umat_in_range_scalar_into(
    const opencv_core_umat_handle *source, const opencv_core_scalar *lower,
    const opencv_core_scalar *upper, opencv_core_umat_handle *destination);

/*
 * Creates a distinct Mat header for the indicated non-empty 2D region. The
 * header shares source storage through OpenCV reference counting.
 */
opencv_core_status
opencv_core_mat_region(const opencv_core_mat_handle *source, int32_t x,
                       int32_t y, int32_t width, int32_t height,
                       opencv_core_mat_handle **out_mat);

/* Required outputs are cleared on failure. Temporary Mat views are rejected. */
opencv_core_status opencv_core_mat_locate_roi(
    const opencv_core_mat_handle *source, int32_t *whole_width,
    int32_t *whole_height, int32_t *offset_x, int32_t *offset_y);
/* Failure-atomic shallow header adjustment, not a clone or allocation. */
opencv_core_status opencv_core_mat_adjust_roi(opencv_core_mat_handle *self,
    int32_t top, int32_t bottom, int32_t left, int32_t right);

/*
 * Create distinct Mat headers for a single row, single column, or half-open
 * row/column range. The headers share source storage through OpenCV reference
 * counting and do not copy data. Range start is inclusive and range stop is
 * exclusive; equal endpoints are accepted and yield an empty Mat.
 */
opencv_core_status
opencv_core_mat_row_view(const opencv_core_mat_handle *source, int32_t row,
                         opencv_core_mat_handle **out_mat);

opencv_core_status
opencv_core_mat_column_view(const opencv_core_mat_handle *source,
                            int32_t column,
                            opencv_core_mat_handle **out_mat);

opencv_core_status
opencv_core_mat_row_range_view(const opencv_core_mat_handle *source,
                               int32_t start, int32_t stop,
                               opencv_core_mat_handle **out_mat);

opencv_core_status
opencv_core_mat_column_range_view(const opencv_core_mat_handle *source,
                                  int32_t start, int32_t stop,
                                  opencv_core_mat_handle **out_mat);

/*
 * Creates a distinct Mat header for the indicated N-dimensional half-open
 * ranges. The header shares source storage through OpenCV reference counting
 * and does not copy data. ndims is the number of values in starts and stops,
 * in iteration order. starts and stops must be non-null when ndims is
 * positive. Range start is inclusive and range stop is exclusive.
 */
opencv_core_status
opencv_core_mat_slice_nd(const opencv_core_mat_handle *source, int32_t ndims,
                         const int32_t *starts, const int32_t *stops,
                         opencv_core_mat_handle **out_mat);

/*
 * Creates a temporary dimension-dropping selected view of an OpenCV-owned
 * N-dimensional source. ndims must equal the source dimension count. For
 * each source dimension i:
 *
 *   drop_flags[i] == 0: retain [starts[i], stops[i]) as a result dimension;
 *   drop_flags[i] == 1: select index starts[i] and drop the dimension;
 *                        stops[i] must equal starts[i] + 1.
 *
 * Every interval must satisfy 0 <= start < stop <= source extent. At least
 * one dimension must be dropped, at least two must be retained, and the final
 * source dimension must be retained (OpenCV's final native step is always
 * elemSize()). Retained dimensions keep source order and source byte steps;
 * the base is data + sum(starts[i] * step[i]).
 *
 * The result shares source storage without copying. It is built over the
 * source datastart with a full result_dims-entry step array and then
 * retargeted like an OpenCV ROI: data is the selected base and
 * datastart/dataend/datalimit are inherited from the source, with the
 * submatrix flag set. The handle privately retains the source allocation, and
 * borrow leases taken from it retain that allocation too. The result carries
 * the temporary external-view restriction: shallow copies, slices, reshapes,
 * and output resolution are rejected; clone is the escape path. Temporary
 * external sources and sources without OpenCV reference-counted storage are
 * rejected. *out_mat is null on every failure.
 */
opencv_core_status opencv_core_mat_select_nd_view(
    const opencv_core_mat_handle *source, int32_t ndims,
    const uint8_t *drop_flags, const int32_t *starts, const int32_t *stops,
    opencv_core_mat_handle **out_mat);

/*
 * Creates a distinct two-dimensional Mat header by invoking Mat::reshape.
 * channels must be in 1 .. OPENCV_CORE_MAX_CHANNELS. A rows value of zero
 * preserves the source row count; otherwise it is the requested positive row
 * count. The returned header shares source storage and never copies data.
 */
opencv_core_status
opencv_core_mat_reshape(const opencv_core_mat_handle *source, int32_t channels,
                        int32_t rows, opencv_core_mat_handle **out_mat);

/*
 * Creates a distinct Mat header by invoking the native N-D Mat::reshape
 * overload. channels must be in 1 .. OPENCV_CORE_MAX_CHANNELS. ndims is the
 * number of extents in sizes and must be in 2 .. 32, and must not exceed the
 * linked OpenCV's native Mat dimension capacity (MatShape::MAX_DIMS = 10 on
 * OpenCV 5.0), checked before native reshape. sizes must be non-null,
 * and every extent must be positive: a zero extent is not an OpenCV
 * preserve-dimension sentinel. The source must be continuous and nonempty,
 * and the target scalar count (product of sizes, times channels) must equal
 * the source scalar count. The returned header shares source storage and
 * never copies data.
 */
opencv_core_status
opencv_core_mat_reshape_nd(const opencv_core_mat_handle *source,
                            int32_t channels, int32_t ndims,
                            const int32_t *sizes,
                            opencv_core_mat_handle **out_mat);

/*
 * Creates an independent square diagonal matrix from a row or column vector.
 * The result has the source element type, including channel count, and its
 * off-diagonal elements are zero. Source and result do not share storage.
 */
opencv_core_status
opencv_core_mat_diagonal_matrix(const opencv_core_mat_handle *diagonal,
                                opencv_core_mat_handle **out_mat);

/*
 * Creates a distinct single-column Mat header for a non-empty source diagonal.
 * Offset zero selects the main diagonal; positive offsets select diagonals
 * above it and negative offsets select diagonals below it. The header shares
 * source storage through OpenCV reference counting and does not copy data.
 */
opencv_core_status
opencv_core_mat_diagonal_view(const opencv_core_mat_handle *source,
                              int32_t offset,
                              opencv_core_mat_handle **out_mat);

/* Null-safe and non-throwing. */
void opencv_core_mat_destroy(opencv_core_mat_handle *mat);

opencv_core_status
opencv_core_mat_is_empty(const opencv_core_mat_handle *mat,
                         uint8_t *out_is_empty);

opencv_core_status
opencv_core_mat_rows(const opencv_core_mat_handle *mat, int32_t *out_rows);

opencv_core_status
opencv_core_mat_columns(const opencv_core_mat_handle *mat,
                        int32_t *out_columns);

opencv_core_status
opencv_core_mat_dimension_count(const opencv_core_mat_handle *mat,
                                int32_t *out_dims);

/*
 * Returns the extent of a zero-based OpenCV dimension. axis 0 is the first
 * OpenCV dimension. The value is a nonnegative size, never OpenCV's 2-D
 * rows/cols sentinel.
 */
opencv_core_status
opencv_core_mat_extent(const opencv_core_mat_handle *mat, int32_t axis,
                       int32_t *out_extent);

opencv_core_status
opencv_core_mat_channels(const opencv_core_mat_handle *mat,
                         int32_t *out_channels);

opencv_core_status
opencv_core_mat_depth(const opencv_core_mat_handle *mat, int32_t *out_depth);

opencv_core_status
opencv_core_mat_total(const opencv_core_mat_handle *mat, uint64_t *out_total);

opencv_core_status
opencv_core_mat_element_size(const opencv_core_mat_handle *mat,
                             uint64_t *out_element_size);

opencv_core_status
opencv_core_mat_channel_size(const opencv_core_mat_handle *mat,
                             uint64_t *out_channel_size);

opencv_core_status
opencv_core_mat_is_continuous(const opencv_core_mat_handle *mat,
                              uint8_t *out_is_continuous);

opencv_core_status
opencv_core_mat_is_submatrix(const opencv_core_mat_handle *mat,
                             uint8_t *out_is_submatrix);

/*
 * Read or write one element of a two-dimensional, single-channel Mat with the
 * indicated storage type. Row and column are zero-based. These functions
 * validate the handle, type, channel count, and bounds before access.
 */
opencv_core_status
opencv_core_mat_get_uint8(const opencv_core_mat_handle *mat, int32_t row,
                          int32_t column, uint8_t *out_value);

opencv_core_status
opencv_core_mat_set_uint8(opencv_core_mat_handle *mat, int32_t row,
                          int32_t column, uint8_t value);

opencv_core_status
opencv_core_mat_get_int8(const opencv_core_mat_handle *mat, int32_t row,
                         int32_t column, int8_t *out_value);

opencv_core_status
opencv_core_mat_set_int8(opencv_core_mat_handle *mat, int32_t row,
                         int32_t column, int8_t value);

opencv_core_status
opencv_core_mat_get_uint16(const opencv_core_mat_handle *mat, int32_t row,
                           int32_t column, uint16_t *out_value);

opencv_core_status
opencv_core_mat_set_uint16(opencv_core_mat_handle *mat, int32_t row,
                           int32_t column, uint16_t value);

opencv_core_status
opencv_core_mat_get_int16(const opencv_core_mat_handle *mat, int32_t row,
                          int32_t column, int16_t *out_value);

opencv_core_status
opencv_core_mat_set_int16(opencv_core_mat_handle *mat, int32_t row,
                          int32_t column, int16_t value);

opencv_core_status
opencv_core_mat_get_int32(const opencv_core_mat_handle *mat, int32_t row,
                          int32_t column, int32_t *out_value);

opencv_core_status
opencv_core_mat_set_int32(opencv_core_mat_handle *mat, int32_t row,
                          int32_t column, int32_t value);

opencv_core_status
opencv_core_mat_get_float32(const opencv_core_mat_handle *mat, int32_t row,
                            int32_t column, float *out_value);

/* Stable Float32 classification identifiers. */
#define OPENCV_CORE_FLOAT32_FINITE ((int32_t)0)
#define OPENCV_CORE_FLOAT32_POSITIVE_INFINITY ((int32_t)1)
#define OPENCV_CORE_FLOAT32_NEGATIVE_INFINITY ((int32_t)2)
#define OPENCV_CORE_FLOAT32_NOT_A_NUMBER ((int32_t)3)

opencv_core_status
opencv_core_mat_classify_float32(const opencv_core_mat_handle *mat,
                                 int32_t row, int32_t column,
                                 int32_t *out_classification);

opencv_core_status
opencv_core_mat_set_float32(opencv_core_mat_handle *mat, int32_t row,
                            int32_t column, float value);

opencv_core_status
opencv_core_mat_get_float64(const opencv_core_mat_handle *mat, int32_t row,
                            int32_t column, double *out_value);

/* Stable Float64 classification identifiers. */
#define OPENCV_CORE_FLOAT64_FINITE ((int32_t)0)
#define OPENCV_CORE_FLOAT64_POSITIVE_INFINITY ((int32_t)1)
#define OPENCV_CORE_FLOAT64_NEGATIVE_INFINITY ((int32_t)2)
#define OPENCV_CORE_FLOAT64_NOT_A_NUMBER ((int32_t)3)

opencv_core_status
opencv_core_mat_classify_float64(const opencv_core_mat_handle *mat,
                                 int32_t row, int32_t column,
                                 int32_t *out_classification);

opencv_core_status
opencv_core_mat_set_float64(opencv_core_mat_handle *mat, int32_t row,
                            int32_t column, double value);

/*
 * Read or write one IEEE-754 binary16 encoding from a two-dimensional,
 * single-channel CV_16F Mat. The uint16_t argument is the stored 16-bit
 * pattern, not an integer-valued pixel. Row and column are zero-based.
 */
opencv_core_status
opencv_core_mat_get_float16(const opencv_core_mat_handle *mat, int32_t row,
                            int32_t column, uint16_t *out_value);

opencv_core_status
opencv_core_mat_set_float16(opencv_core_mat_handle *mat, int32_t row,
                            int32_t column, uint16_t value);


/*
 * Read or write one element of a single-channel Mat using N-dimensional
 * zero-based indices. ndims is the number of values in indices, in iteration
 * order. indices must be non-null when ndims is positive. These functions
 * validate ABI-safe handle, pointer, index-count, and index-range conditions
 * before using OpenCV's unchecked N-D accessors.
 */
opencv_core_status
opencv_core_mat_get_uint8_nd(const opencv_core_mat_handle *mat, int32_t ndims,
                             const int32_t *indices, uint8_t *out_value);

opencv_core_status
opencv_core_mat_set_uint8_nd(opencv_core_mat_handle *mat, int32_t ndims,
                             const int32_t *indices, uint8_t value);

opencv_core_status
opencv_core_mat_get_int8_nd(const opencv_core_mat_handle *mat, int32_t ndims,
                            const int32_t *indices, int8_t *out_value);

opencv_core_status
opencv_core_mat_set_int8_nd(opencv_core_mat_handle *mat, int32_t ndims,
                            const int32_t *indices, int8_t value);

opencv_core_status
opencv_core_mat_get_uint16_nd(const opencv_core_mat_handle *mat, int32_t ndims,
                              const int32_t *indices, uint16_t *out_value);

opencv_core_status
opencv_core_mat_set_uint16_nd(opencv_core_mat_handle *mat, int32_t ndims,
                              const int32_t *indices, uint16_t value);

opencv_core_status
opencv_core_mat_get_int16_nd(const opencv_core_mat_handle *mat, int32_t ndims,
                             const int32_t *indices, int16_t *out_value);

opencv_core_status
opencv_core_mat_set_int16_nd(opencv_core_mat_handle *mat, int32_t ndims,
                             const int32_t *indices, int16_t value);

opencv_core_status
opencv_core_mat_get_int32_nd(const opencv_core_mat_handle *mat, int32_t ndims,
                             const int32_t *indices, int32_t *out_value);

opencv_core_status
opencv_core_mat_set_int32_nd(opencv_core_mat_handle *mat, int32_t ndims,
                             const int32_t *indices, int32_t value);

opencv_core_status
opencv_core_mat_get_float32_nd(const opencv_core_mat_handle *mat,
                               int32_t ndims, const int32_t *indices,
                               float *out_value);

opencv_core_status
opencv_core_mat_set_float32_nd(opencv_core_mat_handle *mat, int32_t ndims,
                               const int32_t *indices, float value);

opencv_core_status
opencv_core_mat_get_float64_nd(const opencv_core_mat_handle *mat,
                               int32_t ndims, const int32_t *indices,
                               double *out_value);

opencv_core_status
opencv_core_mat_set_float64_nd(opencv_core_mat_handle *mat, int32_t ndims,
                               const int32_t *indices, double value);

/*
 * Read or write one IEEE-754 binary16 encoding from a single-channel
 * CV_16F Mat using N-dimensional zero-based indices. The uint16_t
 * argument is the stored 16-bit pattern, not an integer-valued pixel.
 */
opencv_core_status
opencv_core_mat_get_float16_nd(const opencv_core_mat_handle *mat,
                               int32_t ndims, const int32_t *indices,
                               uint16_t *out_value);

opencv_core_status
opencv_core_mat_set_float16_nd(opencv_core_mat_handle *mat, int32_t ndims,
                               const int32_t *indices, uint16_t value);



/*
 * Copy one complete row of a two-dimensional, single-channel Mat. The caller
 * supplies exactly mat columns elements. Each row may be copied independently;
 * whole-Mat continuity is not required.
 */
opencv_core_status
opencv_core_mat_read_uint8_row(const opencv_core_mat_handle *mat, int32_t row,
                               uint8_t *data, uint64_t element_count);

opencv_core_status
opencv_core_mat_write_uint8_row(opencv_core_mat_handle *mat, int32_t row,
                                const uint8_t *data, uint64_t element_count);

opencv_core_status
opencv_core_mat_read_int8_row(const opencv_core_mat_handle *mat, int32_t row,
                              int8_t *data, uint64_t element_count);

opencv_core_status
opencv_core_mat_write_int8_row(opencv_core_mat_handle *mat, int32_t row,
                               const int8_t *data, uint64_t element_count);

opencv_core_status
opencv_core_mat_read_uint16_row(const opencv_core_mat_handle *mat, int32_t row,
                                uint16_t *data, uint64_t element_count);

opencv_core_status
opencv_core_mat_write_uint16_row(opencv_core_mat_handle *mat, int32_t row,
                                 const uint16_t *data, uint64_t element_count);

opencv_core_status
opencv_core_mat_read_int16_row(const opencv_core_mat_handle *mat, int32_t row,
                               int16_t *data, uint64_t element_count);

opencv_core_status
opencv_core_mat_write_int16_row(opencv_core_mat_handle *mat, int32_t row,
                                const int16_t *data, uint64_t element_count);

opencv_core_status
opencv_core_mat_read_int32_row(const opencv_core_mat_handle *mat, int32_t row,
                               int32_t *data, uint64_t element_count);

opencv_core_status
opencv_core_mat_write_int32_row(opencv_core_mat_handle *mat, int32_t row,
                                const int32_t *data, uint64_t element_count);


opencv_core_status
opencv_core_mat_read_float32_row(const opencv_core_mat_handle *mat,
                                 int32_t row, float *data,
                                 uint64_t element_count);

opencv_core_status
opencv_core_mat_write_float32_row(opencv_core_mat_handle *mat,
                                  int32_t row, const float *data,
                                  uint64_t element_count);

opencv_core_status
opencv_core_mat_read_float64_row(const opencv_core_mat_handle *mat,
                                 int32_t row, double *data,
                                 uint64_t element_count);

opencv_core_status
opencv_core_mat_write_float64_row(opencv_core_mat_handle *mat,
                                  int32_t row, const double *data,
                                  uint64_t element_count);

/*
 * Copy one complete row of a two-dimensional, single-channel CV_16F Mat.
 * Each uint16_t is the stored IEEE-754 binary16 encoding, not an
 * integer-valued pixel. Whole-Mat continuity is not required. The
 * implementation copies exact object bits and does not convert through
 * a floating-point type.
 */
opencv_core_status
opencv_core_mat_read_float16_row(const opencv_core_mat_handle *mat,
                                 int32_t row, uint16_t *data,
                                 uint64_t element_count);

opencv_core_status
opencv_core_mat_write_float16_row(opencv_core_mat_handle *mat, int32_t row,
                                  const uint16_t *data,
                                  uint64_t element_count);

/*
 * Borrow the start of one logical 2-D Mat row without copying pixels.
 * out_data is the address of the first active element of that row.
 * out_byte_count is columns * elemSize(), never the possibly padded
 * step[0] stride. The returned address is valid only while the caller's
 * Mat handle (or another header sharing the same storage) remains alive.
 * The Mat header is not mutated and no pixel storage is allocated.
 */
opencv_core_status
opencv_core_mat_borrow_row_data(opencv_core_mat_handle *mat, int32_t row,
                                void **out_data, uint64_t *out_byte_count);

/*
 * Borrow the complete logical element storage of a continuous Mat of any
 * dimensionality without copying pixels. This is an implementation
 * operation for callback-scoped typed buffer borrowing; it is not a row
 * API and does not transfer or extend ownership.
 *
 * On success for a Mat with at least one element, out_data is mat.data
 * and out_byte_count is exactly product(all extents) * elemSize(),
 * computed with checked size_t arithmetic. The Mat must be continuous and
 * must have storage. A Mat with zero logical elements (including a
 * default Mat with zero dimensions) succeeds with out_data = NULL and
 * out_byte_count = 0; no storage is invented. On failure both outputs are
 * NULL / 0. The returned address is valid only while the caller's Mat
 * handle (or another header sharing the same storage) remains alive. The
 * Mat header is not mutated and no pixel storage is allocated.
 */
opencv_core_status
opencv_core_mat_borrow_contiguous_data(opencv_core_mat_handle *mat,
                                       void **out_data,
                                       uint64_t *out_byte_count);

/*
 * Read or write one element of a two-dimensional, exactly three-channel Mat.

 * Row, column, and component numbering are zero-based. The ABI Vec structs
 * are converted explicitly to/from cv::Vec; their layouts are independent.
 */
opencv_core_status
opencv_core_mat_get_uint8_vec3(const opencv_core_mat_handle *mat, int32_t row,
                               int32_t column,
                               opencv_core_uint8_vec3 *out_value);

opencv_core_status
opencv_core_mat_set_uint8_vec3(opencv_core_mat_handle *mat, int32_t row,
                               int32_t column,
                               const opencv_core_uint8_vec3 *value);

opencv_core_status
opencv_core_mat_get_uint16_vec3(const opencv_core_mat_handle *mat, int32_t row,
                                int32_t column,
                                opencv_core_uint16_vec3 *out_value);
opencv_core_status
opencv_core_mat_set_uint16_vec3(opencv_core_mat_handle *mat, int32_t row,
                                int32_t column,
                                const opencv_core_uint16_vec3 *value);

opencv_core_status
opencv_core_mat_get_int16_vec3(const opencv_core_mat_handle *mat, int32_t row,
                               int32_t column, opencv_core_int16_vec3 *out_value);
opencv_core_status
opencv_core_mat_set_int16_vec3(opencv_core_mat_handle *mat, int32_t row,
                               int32_t column, const opencv_core_int16_vec3 *value);

opencv_core_status
opencv_core_mat_get_int32_vec3(const opencv_core_mat_handle *mat, int32_t row,
                               int32_t column, opencv_core_int32_vec3 *out_value);
opencv_core_status
opencv_core_mat_set_int32_vec3(opencv_core_mat_handle *mat, int32_t row,
                               int32_t column, const opencv_core_int32_vec3 *value);

opencv_core_status
opencv_core_mat_get_float32_vec3(const opencv_core_mat_handle *mat,
                                 int32_t row, int32_t column,
                                 opencv_core_float32_vec3 *out_value);

opencv_core_status
opencv_core_mat_get_float64_vec3(const opencv_core_mat_handle *mat,
                                 int32_t row, int32_t column,
                                 opencv_core_float64_vec3 *out_value);
opencv_core_status
opencv_core_mat_set_float64_vec3(opencv_core_mat_handle *mat,
                                 int32_t row, int32_t column,
                                 const opencv_core_float64_vec3 *value);

#define OPENCV_CORE_DECLARE_VEC2_ACCESS(name, scalar)                         \
    opencv_core_status opencv_core_mat_get_##name##_vec2(                     \
        const opencv_core_mat_handle *mat, int32_t row, int32_t column,        \
        opencv_core_##name##_vec2 *out_value);                                 \
    opencv_core_status opencv_core_mat_set_##name##_vec2(                     \
        opencv_core_mat_handle *mat, int32_t row, int32_t column,              \
        const opencv_core_##name##_vec2 *value);                               \
    opencv_core_status opencv_core_mat_get_##name##_vec2_nd(                  \
        const opencv_core_mat_handle *mat, int32_t ndims,                      \
        const int32_t *indices, opencv_core_##name##_vec2 *out_value);         \
    opencv_core_status opencv_core_mat_set_##name##_vec2_nd(                  \
        opencv_core_mat_handle *mat, int32_t ndims, const int32_t *indices,    \
        const opencv_core_##name##_vec2 *value);                               \
    opencv_core_status opencv_core_mat_read_##name##_vec2_row(                \
        const opencv_core_mat_handle *mat, int32_t row, scalar *data,          \
        uint64_t element_count);                                               \
    opencv_core_status opencv_core_mat_write_##name##_vec2_row(               \
        opencv_core_mat_handle *mat, int32_t row, const scalar *data,          \
        uint64_t element_count);

OPENCV_CORE_DECLARE_VEC2_ACCESS(float32, float)
OPENCV_CORE_DECLARE_VEC2_ACCESS(float64, double)
OPENCV_CORE_DECLARE_VEC2_ACCESS(uint8, uint8_t)
OPENCV_CORE_DECLARE_VEC2_ACCESS(uint16, uint16_t)
OPENCV_CORE_DECLARE_VEC2_ACCESS(int16, int16_t)
OPENCV_CORE_DECLARE_VEC2_ACCESS(int32, int32_t)
OPENCV_CORE_DECLARE_VEC2_ACCESS(int8, int8_t)
#undef OPENCV_CORE_DECLARE_VEC2_ACCESS

/* A Vec4 is one complete C4 Mat element; row buffers contain four scalars
 * per element, and element_count counts complete elements. */
#define OPENCV_CORE_DECLARE_VEC4_ACCESS(name, scalar)                         \
    opencv_core_status opencv_core_mat_get_##name##_vec4(                     \
        const opencv_core_mat_handle *mat, int32_t row, int32_t column,        \
        opencv_core_##name##_vec4 *out_value);                                 \
    opencv_core_status opencv_core_mat_set_##name##_vec4(                     \
        opencv_core_mat_handle *mat, int32_t row, int32_t column,              \
        const opencv_core_##name##_vec4 *value);                               \
    opencv_core_status opencv_core_mat_get_##name##_vec4_nd(                  \
        const opencv_core_mat_handle *mat, int32_t ndims,                      \
        const int32_t *indices, opencv_core_##name##_vec4 *out_value);         \
    opencv_core_status opencv_core_mat_set_##name##_vec4_nd(                  \
        opencv_core_mat_handle *mat, int32_t ndims, const int32_t *indices,    \
        const opencv_core_##name##_vec4 *value);                               \
    opencv_core_status opencv_core_mat_read_##name##_vec4_row(                \
        const opencv_core_mat_handle *mat, int32_t row, scalar *data,          \
        uint64_t element_count);                                               \
    opencv_core_status opencv_core_mat_write_##name##_vec4_row(               \
        opencv_core_mat_handle *mat, int32_t row, const scalar *data,          \
        uint64_t element_count);

OPENCV_CORE_DECLARE_VEC4_ACCESS(uint8, uint8_t)
OPENCV_CORE_DECLARE_VEC4_ACCESS(uint16, uint16_t)
OPENCV_CORE_DECLARE_VEC4_ACCESS(int16, int16_t)
OPENCV_CORE_DECLARE_VEC4_ACCESS(int32, int32_t)
OPENCV_CORE_DECLARE_VEC4_ACCESS(float32, float)
OPENCV_CORE_DECLARE_VEC4_ACCESS(float64, double)
OPENCV_CORE_DECLARE_VEC4_ACCESS(int8, int8_t)
#undef OPENCV_CORE_DECLARE_VEC4_ACCESS

/*
 * Signed 8-bit CV_8SC3 complete-element access. Get zeroes the complete
 * output record before any failure after output-pointer validation. Row
 * buffers are flat int8_t scalars ordered column0.component0,
 * column0.component1, column0.component2, column1.component0, ...;
 * element_count counts complete Vec3 elements and must equal mat columns.
 */
opencv_core_status
opencv_core_mat_get_int8_vec3(const opencv_core_mat_handle *mat, int32_t row,
                              int32_t column, opencv_core_int8_vec3 *out_value);
opencv_core_status
opencv_core_mat_set_int8_vec3(opencv_core_mat_handle *mat, int32_t row,
                              int32_t column, const opencv_core_int8_vec3 *value);
opencv_core_status
opencv_core_mat_get_int8_vec3_nd(const opencv_core_mat_handle *mat,
                                 int32_t ndims, const int32_t *indices,
                                 opencv_core_int8_vec3 *out_value);
opencv_core_status
opencv_core_mat_set_int8_vec3_nd(opencv_core_mat_handle *mat, int32_t ndims,
                                 const int32_t *indices,
                                 const opencv_core_int8_vec3 *value);
opencv_core_status
opencv_core_mat_read_int8_vec3_row(const opencv_core_mat_handle *mat,
                                   int32_t row, int8_t *data,
                                   uint64_t element_count);
opencv_core_status
opencv_core_mat_write_int8_vec3_row(opencv_core_mat_handle *mat, int32_t row,
                                    const int8_t *data,
                                    uint64_t element_count);

opencv_core_status
opencv_core_mat_set_float32_vec3(opencv_core_mat_handle *mat,
                                 int32_t row, int32_t column,
                                 const opencv_core_float32_vec3 *value);

/*
 * Read or write one three-channel CV_16F pixel as raw binary16 encodings.
 * Row, column, and component numbering are zero-based. Each uint16_t
 * member is the stored 16-bit pattern. The implementation copies six
 * bytes of native Mat storage and does not depend on OpenCV's public
 * half C++ type name.
 */
opencv_core_status
opencv_core_mat_get_float16_vec3(const opencv_core_mat_handle *mat,
                                 int32_t row, int32_t column,
                                 opencv_core_float16_vec3 *out_value);

opencv_core_status
opencv_core_mat_set_float16_vec3(opencv_core_mat_handle *mat,
                                 int32_t row, int32_t column,
                                 const opencv_core_float16_vec3 *value);

/*
 * Read or write one three-channel element using N-dimensional zero-based
 * indices. ndims is the number of values in indices, in iteration order.
 * indices must be non-null when ndims is positive. One Vec3 value is one
 * complete OpenCV element. Depth and channel layout are validated before
 * pointer formation; element size alone is not accepted.
 */
opencv_core_status
opencv_core_mat_get_uint8_vec3_nd(const opencv_core_mat_handle *mat,
                                  int32_t ndims, const int32_t *indices,
                                  opencv_core_uint8_vec3 *out_value);

opencv_core_status
opencv_core_mat_set_uint8_vec3_nd(opencv_core_mat_handle *mat, int32_t ndims,
                                  const int32_t *indices,
                                  const opencv_core_uint8_vec3 *value);

opencv_core_status
opencv_core_mat_get_uint16_vec3_nd(const opencv_core_mat_handle *mat,
                                   int32_t ndims, const int32_t *indices,
                                   opencv_core_uint16_vec3 *out_value);
opencv_core_status
opencv_core_mat_set_uint16_vec3_nd(opencv_core_mat_handle *mat, int32_t ndims,
                                   const int32_t *indices,
                                   const opencv_core_uint16_vec3 *value);

opencv_core_status
opencv_core_mat_get_int16_vec3_nd(const opencv_core_mat_handle *mat,
                                  int32_t ndims, const int32_t *indices,
                                  opencv_core_int16_vec3 *out_value);
opencv_core_status
opencv_core_mat_set_int16_vec3_nd(opencv_core_mat_handle *mat, int32_t ndims,
                                  const int32_t *indices,
                                  const opencv_core_int16_vec3 *value);

opencv_core_status
opencv_core_mat_get_int32_vec3_nd(const opencv_core_mat_handle *mat,
                                  int32_t ndims, const int32_t *indices,
                                  opencv_core_int32_vec3 *out_value);
opencv_core_status
opencv_core_mat_set_int32_vec3_nd(opencv_core_mat_handle *mat, int32_t ndims,
                                  const int32_t *indices,
                                  const opencv_core_int32_vec3 *value);

opencv_core_status
opencv_core_mat_get_float32_vec3_nd(const opencv_core_mat_handle *mat,
                                    int32_t ndims, const int32_t *indices,
                                    opencv_core_float32_vec3 *out_value);

opencv_core_status
opencv_core_mat_set_float32_vec3_nd(opencv_core_mat_handle *mat,
                                    int32_t ndims, const int32_t *indices,
                                    const opencv_core_float32_vec3 *value);

opencv_core_status
opencv_core_mat_get_float64_vec3_nd(const opencv_core_mat_handle *mat,
                                    int32_t ndims, const int32_t *indices,
                                    opencv_core_float64_vec3 *out_value);
opencv_core_status
opencv_core_mat_set_float64_vec3_nd(opencv_core_mat_handle *mat,
                                    int32_t ndims, const int32_t *indices,
                                    const opencv_core_float64_vec3 *value);

/*
 * Read or write one three-channel CV_16F element as raw binary16 encodings.
 * After N-D index validation, the selected pixel is addressed with
 * Mat::ptr(const int*) and exactly six bytes are copied. OpenCV half C++
 * types are not used.
 */
opencv_core_status
opencv_core_mat_get_float16_vec3_nd(const opencv_core_mat_handle *mat,
                                    int32_t ndims, const int32_t *indices,
                                    opencv_core_float16_vec3 *out_value);

opencv_core_status
opencv_core_mat_set_float16_vec3_nd(opencv_core_mat_handle *mat,
                                    int32_t ndims, const int32_t *indices,
                                    const opencv_core_float16_vec3 *value);

/*
 * Copy one complete row of a two-dimensional, exactly three-channel Mat.
 * element_count is the logical Vec3 element count and must equal mat columns.
 * data is a flat scalar buffer ordered as column0.component0,
 * column0.component1, column0.component2, column1.component0, and so on.
 * The representation is independent of cv::Vec layout.
 */
opencv_core_status
opencv_core_mat_read_uint8_vec3_row(const opencv_core_mat_handle *mat,
                                    int32_t row, uint8_t *data,
                                    uint64_t element_count);

opencv_core_status
opencv_core_mat_write_uint8_vec3_row(opencv_core_mat_handle *mat,
                                     int32_t row, const uint8_t *data,
                                     uint64_t element_count);

opencv_core_status
opencv_core_mat_read_uint16_vec3_row(const opencv_core_mat_handle *mat,
                                     int32_t row, uint16_t *data,
                                     uint64_t element_count);
opencv_core_status
opencv_core_mat_write_uint16_vec3_row(opencv_core_mat_handle *mat, int32_t row,
                                      const uint16_t *data,
                                      uint64_t element_count);

opencv_core_status
opencv_core_mat_read_int16_vec3_row(const opencv_core_mat_handle *mat,
                                    int32_t row, int16_t *data,
                                    uint64_t element_count);
opencv_core_status
opencv_core_mat_write_int16_vec3_row(opencv_core_mat_handle *mat, int32_t row,
                                     const int16_t *data,
                                     uint64_t element_count);

opencv_core_status
opencv_core_mat_read_int32_vec3_row(const opencv_core_mat_handle *mat,
                                    int32_t row, int32_t *data,
                                    uint64_t element_count);
opencv_core_status
opencv_core_mat_write_int32_vec3_row(opencv_core_mat_handle *mat, int32_t row,
                                     const int32_t *data,
                                     uint64_t element_count);

opencv_core_status
opencv_core_mat_read_float32_vec3_row(const opencv_core_mat_handle *mat,
                                      int32_t row, float *data,
                                      uint64_t element_count);

opencv_core_status
opencv_core_mat_write_float32_vec3_row(opencv_core_mat_handle *mat,
                                       int32_t row, const float *data,
                                       uint64_t element_count);

/* element_count counts complete C3 elements; data contains three doubles
 * per element, channel 0, 1, 2 for each successive column. */
opencv_core_status
opencv_core_mat_read_float64_vec3_row(const opencv_core_mat_handle *mat,
                                      int32_t row, double *data,
                                      uint64_t element_count);
opencv_core_status
opencv_core_mat_write_float64_vec3_row(opencv_core_mat_handle *mat,
                                       int32_t row, const double *data,
                                       uint64_t element_count);

/*
 * Copy one complete row of a two-dimensional, exactly three-channel CV_16F
 * Mat. element_count is the logical Vec3 element count and must equal mat
 * columns. data is a flat uint16_t buffer ordered as
 * column0.component0, column0.component1, column0.component2,
 * column1.component0, and so on. Each uint16_t is the stored IEEE-754
 * binary16 encoding. The implementation copies exact object bits and
 * does not convert through a floating-point type or depend on OpenCV's
 * public half C++ type name.
 */
opencv_core_status
opencv_core_mat_read_float16_vec3_row(const opencv_core_mat_handle *mat,
                                      int32_t row, uint16_t *data,
                                      uint64_t element_count);

opencv_core_status
opencv_core_mat_write_float16_vec3_row(opencv_core_mat_handle *mat,
                                       int32_t row, const uint16_t *data,
                                       uint64_t element_count);

/*
 * Exact-bit access to two- and four-channel CV_16F elements. One record is
 * one complete Mat element; every uint16_t is the stored IEEE-754 binary16
 * encoding. The implementation copies exactly 4 (C2) or 8 (C4) bytes of
 * native Mat storage and never names or dereferences a C++ half type, so
 * signed zeros, subnormals, infinities and NaN payloads (including
 * signaling NaNs) are preserved. Depth and channel count must match
 * exactly; an equal element byte size is never accepted as a substitute.
 * A failed Get zeroes the complete output record.
 *
 * The N-D forms take ndims zero-based indices in iteration order; indices
 * must be non-null when ndims is positive.
 *
 * The row forms copy one complete row of a two-dimensional Mat.
 * element_count counts complete vectors and must equal mat columns. data
 * is a flat uint16_t buffer holding 2 (C2) or 4 (C4) encodings per column,
 * channel 0 first.
 */
opencv_core_status
opencv_core_mat_get_float16_vec2(const opencv_core_mat_handle *mat,
                                 int32_t row, int32_t column,
                                 opencv_core_float16_vec2 *out_value);
opencv_core_status
opencv_core_mat_set_float16_vec2(opencv_core_mat_handle *mat, int32_t row,
                                 int32_t column,
                                 const opencv_core_float16_vec2 *value);
opencv_core_status
opencv_core_mat_get_float16_vec2_nd(const opencv_core_mat_handle *mat,
                                    int32_t ndims, const int32_t *indices,
                                    opencv_core_float16_vec2 *out_value);
opencv_core_status
opencv_core_mat_set_float16_vec2_nd(opencv_core_mat_handle *mat,
                                    int32_t ndims, const int32_t *indices,
                                    const opencv_core_float16_vec2 *value);
opencv_core_status
opencv_core_mat_read_float16_vec2_row(const opencv_core_mat_handle *mat,
                                      int32_t row, uint16_t *data,
                                      uint64_t element_count);
opencv_core_status
opencv_core_mat_write_float16_vec2_row(opencv_core_mat_handle *mat,
                                       int32_t row, const uint16_t *data,
                                       uint64_t element_count);

opencv_core_status
opencv_core_mat_get_float16_vec4(const opencv_core_mat_handle *mat,
                                 int32_t row, int32_t column,
                                 opencv_core_float16_vec4 *out_value);
opencv_core_status
opencv_core_mat_set_float16_vec4(opencv_core_mat_handle *mat, int32_t row,
                                 int32_t column,
                                 const opencv_core_float16_vec4 *value);
opencv_core_status
opencv_core_mat_get_float16_vec4_nd(const opencv_core_mat_handle *mat,
                                    int32_t ndims, const int32_t *indices,
                                    opencv_core_float16_vec4 *out_value);
opencv_core_status
opencv_core_mat_set_float16_vec4_nd(opencv_core_mat_handle *mat,
                                    int32_t ndims, const int32_t *indices,
                                    const opencv_core_float16_vec4 *value);
opencv_core_status
opencv_core_mat_read_float16_vec4_row(const opencv_core_mat_handle *mat,
                                      int32_t row, uint16_t *data,
                                      uint64_t element_count);
opencv_core_status
opencv_core_mat_write_float16_vec4_row(opencv_core_mat_handle *mat,
                                       int32_t row, const uint16_t *data,
                                       uint64_t element_count);

opencv_core_status
opencv_core_mat_set_to(opencv_core_mat_handle *mat,
                       const opencv_core_scalar *value);

/* Fills an existing Mat in place using OpenCV's default RNG. */
opencv_core_status
opencv_core_mat_fill_uniform(opencv_core_mat_handle *destination,
                             const opencv_core_scalar *lower_bound,
                             const opencv_core_scalar *upper_bound);

/* Fills an existing Mat in place using the caller-owned cv::RNG state. */
opencv_core_status
opencv_core_mat_fill_uniform_rng(opencv_core_mat_handle *destination,
                                  const opencv_core_scalar *lower_bound,
                                  const opencv_core_scalar *upper_bound,
                                  uint64_t *rng_state);

opencv_core_status
opencv_core_mat_fill_normal(opencv_core_mat_handle *destination,
                            const opencv_core_scalar *mean,
                            const opencv_core_scalar *standard_deviation);

/* Fills an existing Mat in place using the caller-owned cv::RNG state. */
opencv_core_status
opencv_core_mat_fill_normal_rng(opencv_core_mat_handle *destination,
                                 const opencv_core_scalar *mean,
                                 const opencv_core_scalar *standard_deviation,
                                 uint64_t *rng_state);

/* Shuffles a non-empty 2-D row or column vector in place using the calling
 * thread's OpenCV default RNG. Complete elements must have a dispatcher-
 * supported size: 1, 2, 3, 4, 6, 8, 12, 16, 24, or 32 bytes. */
opencv_core_status
opencv_core_mat_shuffle(opencv_core_mat_handle *destination);

/* Shuffles using the caller-owned cv::RNG state. */
opencv_core_status
opencv_core_mat_shuffle_rng(opencv_core_mat_handle *destination,
                            uint64_t *rng_state);

/*
 * Sets source elements selected by mask to value. Mask must be a same-sized
 * single-channel UInt8 Mat; any nonzero value selects the complete element.
 */
opencv_core_status
opencv_core_mat_set_to_masked(opencv_core_mat_handle *mat,
                              const opencv_core_scalar *value,
                              const opencv_core_mat_handle *mask);

opencv_core_status
opencv_core_mat_sum(const opencv_core_mat_handle *mat,
                    opencv_core_scalar *out_sum);

/*
 * Computes the per-channel sum of the main diagonal. Source must have at
 * most four channels so its complete result fits opencv_core_scalar. Empty
 * and rectangular Mats are accepted. A default empty Mat returns a zero
 * Scalar without invoking OpenCV's trace implementation.
 */
opencv_core_status
opencv_core_mat_trace(const opencv_core_mat_handle *mat,
                      opencv_core_scalar *out_trace);

/*
 * Computes the determinant of a borrowed non-empty square single-channel
 * floating Mat. Supported types are CV_32FC1 and CV_64FC1. A value of 0.0
 * is a successful singular-matrix result, not an ABI failure.
 */
opencv_core_status
opencv_core_mat_determinant(const opencv_core_mat_handle *source,
                            double *out_determinant);

/*
 * Computes the scalar dot product of two borrowed Mats using
 * cv::Mat::dot. Both operands must be non-empty, at most
 * two-dimensional, and share identical rows, columns, and complete
 * type. Supported depths are CV_8U, CV_8S, CV_16U, CV_16S, CV_32S,
 * CV_32F, and CV_64F. CV_16F is rejected. Multi-channel Mats are
 * accepted; every corresponding channel component is multiplied and
 * summed. Two-channel values are ordinary scalar channels, not
 * complex/Hermitian arithmetic. Continuity is not required. Inputs
 * are borrowed and unmodified. The result is one double.
 */
opencv_core_status
opencv_core_mat_dot_product(const opencv_core_mat_handle *left,
                            const opencv_core_mat_handle *right,
                            double *out_value);

/*
 * Computes the scalar Mahalanobis distance of two borrowed 1D vectors
 * using cv::Mahalanobis. Self and Other must be non-empty, at most
 * two-dimensional, single-channel Float32 or Float64 row (1 x N) or
 * column (N x 1) vectors with identical shape and complete type.
 * Inverse_Covariance must be a non-empty single-channel Mat of the
 * same depth and exactly N x N. Arbitrary M x N matrices are not
 * flattened into vectors. Continuity is not required. Inputs are
 * borrowed and unmodified. The result is one double.
 */
opencv_core_status
opencv_core_mat_mahalanobis_distance(
    const opencv_core_mat_handle *left,
    const opencv_core_mat_handle *right,
    const opencv_core_mat_handle *inverse_covariance,
    double *out_value);

/*
 * Computes the 3D vector cross product of two borrowed Mats using
 * cv::Mat::cross: result = left x right. Both operands must be
 * non-empty, at most two-dimensional, and share identical rows,
 * columns, and complete type. Supported public representations of one
 * three-component vector are 3x1 C1, 1x3 C1, and 1x1 C3. Supported
 * depths are CV_32F and CV_64F. Unusual shapes that happen to contain
 * three scalars, including 3x1 C3, are rejected. Continuity is not
 * required. Inputs are borrowed and unmodified. The independently
 * owned result has the same rows, columns, and complete type as left.
 */
opencv_core_status
opencv_core_mat_cross_product(const opencv_core_mat_handle *left,
                              const opencv_core_mat_handle *right,
                              opencv_core_mat_handle **out_mat);

/*
 * Inverts a borrowed square single-channel floating Mat with OpenCV
 * DECOMP_LU. Supported types are CV_32FC1 and CV_64FC1. Source is not
 * modified. A singular matrix is a successful result: out_invertible is
 * 0 and out_mat remains null. A non-singular matrix sets out_invertible
 * to 1 and publishes an independently owned result handle.
 */
opencv_core_status
opencv_core_mat_invert(const opencv_core_mat_handle *source,
                       uint8_t *out_invertible,
                       opencv_core_mat_handle **out_mat);

/*
 * Solves A * X = B for a borrowed square single-channel floating
 * coefficient matrix with OpenCV DECOMP_LU. Supported types are
 * CV_32FC1 and CV_64FC1. The right-hand side must be non-empty, have
 * the same type as the coefficients, and have the same number of rows.
 * Multiple right-hand-side columns are accepted. Both inputs are
 * borrowed and unmodified. A singular coefficient matrix is a
 * successful result: out_solved is 0 and out_solution remains null. A
 * unique solution sets out_solved to 1 and publishes an independently
 * owned result handle of shape coefficients.cols x right_hand_side.cols.
 */
opencv_core_status
opencv_core_mat_solve(const opencv_core_mat_handle *coefficients,
                      const opencv_core_mat_handle *right_hand_side,
                      uint8_t *out_solved,
                      opencv_core_mat_handle **out_solution);

/*
 * Computes a DECOMP_SVD least-squares/pseudo-solution minimizing A * X - B.
 * When infinitely many exact solutions exist, OpenCV does not uniquely
 * specify the particular vector. Inputs are borrowed and unchanged. The
 * independently owned solution has coefficients.cols rows and
 * right_hand_side.cols columns. It is published only after success;
 * *out_solution is initialized to null on entry.
 */
opencv_core_status
opencv_core_mat_solve_least_squares(
    const opencv_core_mat_handle *coefficients,
    const opencv_core_mat_handle *right_hand_side,
    opencv_core_mat_handle **out_solution);

/*
 * Solves OpenCV's continuous maximization linear program. Objective and
 * constraints are borrowed and unchanged. On successful execution,
 * out_lp_status receives one OPENCV_CORE_LP_* identifier. Unique and multiple
 * optima publish an independently owned Float64 column solution; unbounded,
 * infeasible, and numerical-loss results leave out_solution null. Both output
 * pointers must be non-null and are initialized to INFEASIBLE and null before
 * work. The public Ada layer owns mathematical input validation.
 *
 * constraint_tolerance is the OpenCV 4.8+ constr_eps argument. Releases
 * before 4.8 have no such parameter and no SOLVELP_LOST result: the default
 * 1e-12 and exact-zero values are accepted and the 3-argument solver is used;
 * any other tolerance is rejected. OPENCV_CORE_LP_NUMERICAL_LOSS is
 * produced only when the linked OpenCV reports SOLVELP_LOST.
 */
opencv_core_status
opencv_core_solve_linear_program(
    const opencv_core_mat_handle *objective,
    const opencv_core_mat_handle *constraints,
    double constraint_tolerance,
    int32_t *out_lp_status,
    opencv_core_mat_handle **out_solution);

/*
 * Finds real roots with cv::solveCubic. coefficients is borrowed. out_root_count
 * and out_roots must be non-null; they are initialized to zero and null before
 * work. The opencv_core_status reports execution success or failure.
 * On success, out_root_count is cv::solveCubic's -1/0/1/2/3 result. That count
 * is OpenCV's reported root count, not a guaranteed number of mathematically
 * distinct roots; repeated-root polynomials may include a duplicate value.
 * A positive count publishes an independently owned 3 x 1 roots handle, while
 * counts at most zero leave out_roots null. On failure outputs remain safe.
 */
opencv_core_status
opencv_core_mat_solve_cubic(const opencv_core_mat_handle *coefficients,
                            int32_t *out_root_count,
                            opencv_core_mat_handle **out_roots);

/*
 * Reports the degree cv::solvePoly will use after converting coefficients to
 * CV_64F and trimming trailing coefficients whose abs(real) + abs(imaginary)
 * is at most DBL_EPSILON. out_has_leading_coefficient reports whether the
 * coefficient at that degree exceeds the same threshold. coefficients is
 * borrowed; outputs must be non-null and are initialized to safe values on
 * failure.
 */
opencv_core_status
opencv_core_mat_solve_poly_effective_degree(
    const opencv_core_mat_handle *coefficients, int32_t *out_degree,
    uint8_t *out_has_leading_coefficient);

/*
 * Solves coefficients with cv::solvePoly. coefficients is borrowed. On
 * success out_roots owns an independent effective-degree x 1 C2 Mat: the
 * original-degree padding rows produced by cv::solvePoly are not exposed.
 * out_roots and out_maximum_correction must be non-null and are initialized
 * to safe values before work.
 */
opencv_core_status
opencv_core_mat_solve_poly(const opencv_core_mat_handle *coefficients,
                           int32_t maximum_iterations,
                           opencv_core_mat_handle **out_roots,
                           double *out_maximum_correction);

/*
 * Performs ordinary algebraic matrix multiplication of two borrowed Mats
 * using cv::gemm with alpha=1, no addend, and no transpose flags:
 * result = left * right. Both operands must be non-empty, at most
 * two-dimensional, and share an identical complete type of CV_32FC1,
 * CV_64FC1, CV_32FC2, or CV_64FC2. Two-channel inputs use OpenCV
 * complex multiplication. left.cols must equal right.rows. The result
 * has shape left.rows x right.cols, the same type, and independently
 * owned storage. Continuity is not required.
 */
opencv_core_status
opencv_core_mat_matrix_multiply(const opencv_core_mat_handle *left,
                                const opencv_core_mat_handle *right,
                                opencv_core_mat_handle **out_mat);

/*
 * Performs weighted algebraic matrix multiplication with an addend using
 * cv::gemm: result = product_scale * left * right + addend_scale * addend.
 * No transpose flags are applied. left, right, and addend are borrowed.
 * All three must be non-empty, at most two-dimensional, and share an
 * identical complete type of CV_32FC1, CV_64FC1, CV_32FC2, or CV_64FC2.
 * Two-channel inputs use OpenCV complex arithmetic. left.cols must equal
 * right.rows, and addend must have the product shape left.rows x
 * right.cols even when addend_scale is 0.0. The result has that shape,
 * the same type, and independently owned storage. Continuity is not
 * required. product_scale maps to cv::gemm alpha and addend_scale maps
 * to cv::gemm beta; Float32 paths follow OpenCV's conversion of those
 * weights to float.
 */
opencv_core_status
opencv_core_mat_matrix_multiply_add(const opencv_core_mat_handle *left,
                                    const opencv_core_mat_handle *right,
                                    const opencv_core_mat_handle *addend,
                                    double product_scale,
                                    double addend_scale,
                                    opencv_core_mat_handle **out_mat);

/*
 * Computes the uncentered transposed product of a borrowed single-channel
 * Mat using cv::mulTransposed with an empty delta:
 *   order 0: scale * source^T * source, result is source.cols x source.cols
 *   order 1: scale * source * source^T, result is source.rows x source.rows
 * Source must be non-empty, at most two-dimensional, single-channel, and
 * one of CV_8U, CV_16U, CV_16S, CV_32F, or CV_64F. output_depth of -1
 * selects cv::mulTransposed automatic depth, which is CV_64F for a CV_64F
 * source and CV_32F otherwise. Explicit output_depth must be the
 * binding's Float32 or Float64 identifier. CV_64F source with explicit
 * Float32 is rejected because OpenCV has no such kernel. Continuity
 * is not required. The result owns independent storage.
 */
opencv_core_status
opencv_core_mat_transposed_product(const opencv_core_mat_handle *source,
                                   uint8_t order, double scale,
                                   int32_t output_depth,
                                   opencv_core_mat_handle **out_mat);

/*
 * Computes the centered transposed product of a borrowed single-channel
 * Mat using cv::mulTransposed with a required non-empty delta:
 *   order 0: scale * (source - delta)^T * (source - delta)
 *   order 1: scale * (source - delta) * (source - delta)^T
 * Delta is broadcast by OpenCV when it is 1 x source.cols, source.rows x 1,
 * or 1 x 1. Source depths remain CV_8U, CV_16U, CV_16S, CV_32F, or
 * CV_64F. Delta may be CV_8U, CV_8S, CV_16U, CV_16S, CV_32S, CV_32F, or
 * CV_64F; CV_16F is rejected. Automatic output is CV_64F when source or
 * delta is CV_64F, otherwise CV_32F. Explicit Float32 rejects a CV_64F
 * source or delta. Inputs are borrowed and unchanged. The result owns
 * independent storage.
 */
opencv_core_status
opencv_core_mat_transposed_product_with_delta(
    const opencv_core_mat_handle *source, const opencv_core_mat_handle *delta,
    uint8_t order, double scale, int32_t output_depth,
    opencv_core_mat_handle **out_mat);

/*
 * Calculates the normal feature covariance matrix and mean of a borrowed
 * sample Mat using cv::calcCovarMatrix. orientation is 0 (samples are
 * rows) or 1 (samples are columns). scaling is 0 (unscaled) or 1
 * (divide by sample count N). The shim always asks OpenCV to compute
 * the mean and always requests the normal feature covariance; scrambled
 * covariance and a caller-supplied mean are not part of this ABI.
 * ctype is taken from the source depth so Float32 stays Float32 and
 * Float64 stays Float64. Both output pointer arguments must be
 * non-null and distinct. On success both returned handles are
 * independently owned. On any failure both outputs remain null.
 */
opencv_core_status
opencv_core_mat_covariance(const opencv_core_mat_handle *source,
                           int32_t orientation, int32_t scaling,
                           opencv_core_mat_handle **out_covariance,
                           opencv_core_mat_handle **out_mean);

/*
 * Decomposes a borrowed real symmetric Mat using cv::eigen. Both
 * output pointer arguments must be non-null and distinct. On success
 * both returned handles are independently owned. Eigenvalues is N x 1
 * in descending order and eigenvectors is N x N with one vector per
 * row, matching cv::eigen. The source is borrowed and unchanged.
 * If cv::eigen returns false, both outputs remain null and the call
 * fails. On any other failure both outputs remain null.
 */
opencv_core_status
opencv_core_mat_eigen_decomposition(
    const opencv_core_mat_handle *source,
    opencv_core_mat_handle **out_eigenvalues,
    opencv_core_mat_handle **out_eigenvectors);

/*
 * Decomposes a borrowed real square Mat using cv::eigenNonSymmetric.
 * OpenCV assumes all eigenvalues are real and returns eigenvalues in
 * descending order, with each corresponding eigenvector in a row. Both output
 * pointers must be non-null and distinct; both are initialized to null before
 * work. On success both handles are independently owned. On any failure both
 * remain null. The source is borrowed and unchanged. Dimensions above
 * INT_MAX / 1000 are rejected for OpenCV signed iteration-limit safety.
 */
opencv_core_status
opencv_core_mat_non_symmetric_eigen_decomposition(
    const opencv_core_mat_handle *source,
    opencv_core_mat_handle **out_eigenvalues,
    opencv_core_mat_handle **out_eigenvectors);

/*
 * Computes the PCA basis of a borrowed sample Mat using cv::PCA.
 * orientation is 0 (samples are rows) or 1 (samples are columns).
 * max_components is 0 to retain every available component, or a
 * positive count passed through to OpenCV (which may clamp it).
 * Negative max_components is rejected as invalid raw ABI input.
 * All three output pointer arguments must be non-null and pairwise
 * distinct. On success the three returned handles are independently
 * owned. On any failure all three outputs remain null.
 */
opencv_core_status
opencv_core_mat_principal_component_analysis(
    const opencv_core_mat_handle *source, int32_t orientation,
    int32_t max_components, opencv_core_mat_handle **out_mean,
    opencv_core_mat_handle **out_eigenvalues,
    opencv_core_mat_handle **out_eigenvectors);

/*
 * Computes a cv::LDA discriminant basis for row-aligned samples.
 * samples has N rows of D features and labels has one Int32 C1 label per
 * sample. components is zero for min(C - 1, D), or a positive exact retained
 * count. Both output pointers must be non-null and distinct. On success,
 * eigenvalues is a Float64 K x 1 column and eigenvectors is Float64 D x K,
 * with one discriminant direction per column. Inputs are borrowed and
 * unchanged; both outputs own independent storage. On any failure both output
 * handles remain null. D must not exceed 8460 because OpenCV's internal
 * eigensolver can take either a non-symmetric path or cv::eigen fallback.
 */
opencv_core_status
opencv_core_mat_linear_discriminant_analysis(
    const opencv_core_mat_handle *samples,
    const opencv_core_mat_handle *labels, int32_t components,
    opencv_core_mat_handle **out_eigenvalues,
    opencv_core_mat_handle **out_eigenvectors);

/*
 * Projects row-aligned Float32 or Float64 C1 samples through a borrowed LDA
 * discriminant basis. eigenvectors must be CV_64FC1 D x K with 1 <= K <= D;
 * source must be N x D with N >= 1. This calls
 * cv::LDA::subspaceProject(eigenvectors, cv::Mat(), source), so source is
 * converted to the basis type and the independently owned Float64 C1 result
 * is source * eigenvectors. Inputs are borrowed and unchanged.
 */
opencv_core_status
opencv_core_mat_lda_project(const opencv_core_mat_handle *source,
                            const opencv_core_mat_handle *eigenvectors,
                            opencv_core_mat_handle **out_result);

/*
 * Reconstructs row-aligned Float32 or Float64 C1 LDA coordinates through a
 * borrowed discriminant basis. eigenvectors must be CV_64FC1 D x K with
 * 1 <= K <= D; coordinates must be N x K with N >= 1. This calls
 * cv::LDA::subspaceReconstruct(eigenvectors, cv::Mat(), coordinates),
 * so coordinates are converted to the basis type and the independently owned
 * Float64 C1 result is coordinates * eigenvectors^T. Inputs are borrowed and
 * unchanged.
 */
opencv_core_status
opencv_core_mat_lda_reconstruct(const opencv_core_mat_handle *coordinates,
                                const opencv_core_mat_handle *eigenvectors,
                                opencv_core_mat_handle **out_result);

/*
 * Computes the PCA basis of a borrowed sample Mat using the
 * cv::PCA retained-variance overload. orientation is 0
 * (samples are rows) or 1 (samples are columns). retained_variance
 * is forwarded as a double so C++ overload resolution selects
 * PCA::operator()(..., double retainedVariance) rather than the
 * integer maxComponents overload. Public range and minimum-two
 * component policy belong in Ada; a raw caller may be rejected by
 * OpenCV. All three output pointer arguments must be non-null and
 * pairwise distinct. On success the three returned handles are
 * independently owned. On any failure all three outputs remain null.
 */
opencv_core_status
opencv_core_mat_principal_component_analysis_retained_variance(
    const opencv_core_mat_handle *source, int32_t orientation,
    double retained_variance, opencv_core_mat_handle **out_mean,
    opencv_core_mat_handle **out_eigenvalues,
    opencv_core_mat_handle **out_eigenvectors);

/*
 * Projects borrowed samples onto a borrowed PCA basis (mean and
 * eigenvectors). orientation is 0 (samples are rows) or 1 (samples
 * are columns). Column orientation is adapted through OpenCV's
 * row-oriented PCA::project path so a one-feature 1x1 mean is not
 * treated as an ambiguous native branch. The independently owned
 * result is published only after success. On failure *out_mat
 * remains null. Inputs are borrowed and unchanged.
 */
opencv_core_status
opencv_core_mat_pca_project(
    const opencv_core_mat_handle *source,
    const opencv_core_mat_handle *mean,
    const opencv_core_mat_handle *eigenvectors, int32_t orientation,
    opencv_core_mat_handle **out_mat);

/*
 * Reconstructs borrowed principal-component coordinates through a
 * borrowed PCA basis (mean and eigenvectors). orientation is 0
 * (samples are rows) or 1 (samples are columns). Column orientation
 * is adapted through OpenCV's row-oriented PCA::backProject path so
 * a one-feature 1x1 mean is not treated as an ambiguous native
 * branch. The independently owned result is published only after
 * success. On failure *out_mat remains null. Inputs are borrowed
 * and unchanged.
 */
opencv_core_status
opencv_core_mat_pca_back_project(
    const opencv_core_mat_handle *source,
    const opencv_core_mat_handle *mean,
    const opencv_core_mat_handle *eigenvectors, int32_t orientation,
    opencv_core_mat_handle **out_mat);

/*
 * Computes the default compact SVD of a borrowed Mat using
 * cv::SVD::compute(..., flags = 0). All three output pointer
 * arguments must be non-null and pairwise distinct. On success the
 * three returned handles are independently owned. On any failure
 * all three outputs remain null. The source is borrowed and
 * unchanged.
 */
opencv_core_status
opencv_core_mat_singular_value_decomposition(
    const opencv_core_mat_handle *source,
    opencv_core_mat_handle **out_singular_values,
    opencv_core_mat_handle **out_u,
    opencv_core_mat_handle **out_v_transpose);

/*
 * Solves A * X ~= right_hand_side by cv::SVD::backSubst using an
 * already computed compact SVD basis. This does not recompute the
 * SVD and does not reconstruct A. The four input handles are
 * borrowed. The independently owned result is published only after
 * success. On failure *out_mat remains null. Inputs are unchanged.
 */
opencv_core_status
opencv_core_mat_svd_back_substitute(
    const opencv_core_mat_handle *singular_values,
    const opencv_core_mat_handle *u,
    const opencv_core_mat_handle *v_transpose,
    const opencv_core_mat_handle *right_hand_side,
    opencv_core_mat_handle **out_mat);

/*
 * Computes the Moore-Penrose pseudoinverse of a borrowed Mat using
 * compact cv::SVD::compute(..., flags = 0) followed by empty-RHS
 * cv::SVD::backSubst. This does not call cv::invert. The source is
 * borrowed. The independently owned result is published only after
 * success. On failure *out_mat remains null. The source is unchanged.
 */
opencv_core_status
opencv_core_mat_pseudo_inverse(
    const opencv_core_mat_handle *source,
    opencv_core_mat_handle **out_mat);

/*
 * Computes the reciprocal 2-norm condition number of a borrowed Mat
 * from OpenCV singular-values-only SVD (SVD::NO_UV). On success
 * *out_value is sigma_min / sigma_max from the compact W column, or
 * 0.0 when sigma_max is exactly 0. On entry *out_value is set to 0.0
 * when out_value is non-null. On failure *out_value remains 0.0. The
 * source is borrowed and unchanged. U and V_Transpose are not computed.
 */
opencv_core_status
opencv_core_mat_reciprocal_condition_number(
    const opencv_core_mat_handle *source,
    double *out_value);

/*
 * Computes a unit-length homogeneous least-residual solution of a borrowed Mat
 * using cv::SVD::solveZ. out_mat must be non-null and is initialized to null.
 * The independently owned result is published only after success; it remains
 * null on failure. The source is borrowed and unchanged. Raw inputs whose
 * OpenCV SVD workspace arithmetic exceeds size_t are rejected.
 */
opencv_core_status
opencv_core_mat_svd_solve_zero(
    const opencv_core_mat_handle *source,
    opencv_core_mat_handle **out_mat);

/*
 * Applies cv::transform to each source element interpreted as its channel
 * vector. source and coefficients are borrowed. The independently owned
 * result has source.rows, source.cols, source.depth(), and
 * coefficients.rows channels.
 *
 * source must be non-empty, at most two-dimensional, have 1 to 4
 * channels, and depth CV_8U, CV_8S, CV_16U, CV_16S, CV_32S, CV_32F, or
 * CV_64F. CV_16F is rejected because OpenCV has no TransformFunc
 * for it.
 *
 * coefficients must be non-empty, at most two-dimensional, single-channel
 * CV_32F or CV_64F, have 1 to 512 rows, and have either source.channels()
 * columns (linear) or source.channels()+1 columns (affine; last column is
 * additive bias). Continuity is not required. OpenCV selects internal
 * coefficient working precision from the source depth and may convert
 * coefficients; this wrapper does not pre-convert them.
 */

opencv_core_status
opencv_core_mat_transform(const opencv_core_mat_handle *source,
                          const opencv_core_mat_handle *coefficients,
                          opencv_core_mat_handle **out_mat);

/*
 * Applies cv::perspectiveTransform to each source element interpreted as a
 * 2D or 3D vector. This is not spatial image warping. source and
 * transform_matrix are borrowed. The independently owned result has
 * source.rows, source.cols, source.depth(), and source.channels().
 *
 * source must be non-empty, at most two-dimensional, have exactly 2 or 3
 * channels, and depth CV_32F or CV_64F.
 *
 * transform_matrix must be non-empty, at most two-dimensional,
 * single-channel CV_32F or CV_64F. A 2-channel source requires a 3x3
 * matrix. A 3-channel source requires a 4x4 matrix. Continuity is not
 * required. OpenCV converts a non-continuous or non-CV_64F matrix to an
 * internal Float64 coefficient buffer; this wrapper does not pre-convert
 * it. When abs(w) <= FLT_EPSILON, OpenCV writes a zero vector for
 * both Float32 and Float64 sources.
 */
opencv_core_status
opencv_core_mat_perspective_transform(
    const opencv_core_mat_handle *source,
    const opencv_core_mat_handle *transform_matrix,
    opencv_core_mat_handle **out_mat);

/*
 * Performs a full-complex or packed-CCS Discrete Fourier Transform of a
 * borrowed Mat using cv::dft. transform_kind must be one of the
 * OPENCV_CORE_DFT_* identifiers; the shim constructs the exact OpenCV
 * flags and never forwards a raw DftFlags mask.
 *
 * FORWARD_COMPLEX:
 *   C1 -> DFT_COMPLEX_OUTPUT (full C2 spectrum, not packed CCS)
 *   C2 -> flags 0
 * INVERSE_COMPLEX:
 *   DFT_INVERSE | DFT_SCALE
 * INVERSE_REAL:
 *   DFT_INVERSE | DFT_SCALE | DFT_REAL_OUTPUT
 * ROWS_FORWARD_COMPLEX:
 *   DFT_ROWS, plus DFT_COMPLEX_OUTPUT for C1 input
 * ROWS_INVERSE_COMPLEX:
 *   DFT_ROWS | DFT_INVERSE | DFT_SCALE
 * ROWS_INVERSE_REAL:
 *   DFT_ROWS | DFT_INVERSE | DFT_SCALE | DFT_REAL_OUTPUT
 * FORWARD_PACKED:
 *   flags 0 (real C1 input produces OpenCV's native packed CCS C1 output)
 * INVERSE_PACKED:
 *   DFT_INVERSE | DFT_SCALE | DFT_REAL_OUTPUT
 *
 * nonzeroRows is always 0. Source is borrowed and unmodified. The
 * independently owned result is published only
 * after success. Dimensions whose OpenCV signed DFT count or
 * byte-size products would overflow int are rejected before cv::dft.
 * On failure *out_mat remains null.
 */
opencv_core_status
opencv_core_mat_dft(const opencv_core_mat_handle *source,
                    int32_t transform_kind,
                    opencv_core_mat_handle **out_mat);

/*
 * Performs a Discrete Cosine Transform of a borrowed Mat using
 * cv::dct. transform_kind must be one of the OPENCV_CORE_DCT_*
 * identifiers; the shim constructs the exact OpenCV flags and never
 * forwards a raw DCT flag mask.
 *
 * FORWARD:
 *   cv::dct(source, result, 0)
 * INVERSE:
 *   cv::dct(source, result, cv::DCT_INVERSE)
 *
 * DCT_ROWS is never set. Source is borrowed and unmodified. The
 * independently owned result is published only after success.
 * Transformed dimensions whose OpenCV signed DCT work-buffer
 * products would overflow int are rejected before cv::dct. A
 * Float32 source whose row step cannot be represented as the
 * signed int expected by OpenCV's IPP DCT path is also
 * rejected. On failure *out_mat remains null.
 */
opencv_core_status
opencv_core_mat_dct(const opencv_core_mat_handle *source,
                    int32_t transform_kind,
                    opencv_core_mat_handle **out_mat);

/*
 * Returns the smallest OpenCV-efficient DFT length N >= minimum_size
 * using cv::getOptimalDFTSize. OpenCV efficient sizes are
 * 2^p * 3^q * 5^r. This is a size lookup only: it does not allocate a
 * Mat or apply the separate DFT signed-arithmetic safety limits.
 *
 * minimum_size must be positive. OpenCV's negative too-large sentinel
 * is translated to OPENCV_CORE_ERROR_INVALID_ARGUMENT rather than
 * published. *out_size is 0 on every failure and is published only
 * after a positive OpenCV result.
 */
opencv_core_status
opencv_core_get_optimal_dft_size(int32_t minimum_size, int32_t *out_size);

/*
 * Multiplies two borrowed spectra using cv::mulSpectrums. representation must
 * explicitly identify full-complex, ordinary packed CCS, or row-wise packed CCS
 * inputs. kind must be one of the OPENCV_CORE_SPECTRUM_PRODUCT_*
 * identifiers; the shim maps it to conjB and never forwards a raw OpenCV flag
 * mask. Row-wise packed CCS maps to DFT_ROWS; the other representations map to
 * flags 0. Matrix representation requirements are validated by the thick Ada
 * API.
 *
 * ORDINARY:
 *   conjB = false  (Left(I) * Right(I))
 * CONJUGATE_RIGHT:
 *   conjB = true   (Left(I) * conjugate(Right(I)))
 *
 * Inputs are borrowed and unmodified. The independently owned result
 * is published only after success. On failure *out_mat remains null.
 */
opencv_core_status
opencv_core_mat_multiply_spectra(const opencv_core_mat_handle *left,
                                 const opencv_core_mat_handle *right,
                                 int32_t representation,
                                 int32_t kind,
                                 opencv_core_mat_handle **out_mat);

/*
 * Computes unmasked per-channel mean values. Both operations support one to
 * four channels so each complete result fits opencv_core_scalar. Mean accepts
 * empty Mats and returns all zeroes; mean/stddev requires a non-empty Mat.
 */
opencv_core_status
opencv_core_mat_mean(const opencv_core_mat_handle *mat,
                     opencv_core_scalar *out_mean);

/*
 * Computes per-channel mean of source elements selected by mask. Mask must be
 * a same-sized single-channel UInt8 Mat; any nonzero value selects the element.
 * An all-zero mask returns a zero Scalar. Source supports one to four channels.
 * Empty source/mask follow OpenCV mean semantics (zero Scalar).
 */
opencv_core_status
opencv_core_mat_mean_masked(const opencv_core_mat_handle *mat,
                            const opencv_core_mat_handle *mask,
                            opencv_core_scalar *out_mean);

opencv_core_status
opencv_core_mat_mean_std_dev(const opencv_core_mat_handle *mat,
                             opencv_core_scalar *out_mean,
                             opencv_core_scalar *out_standard_deviation);

/*
 * Computes per-channel mean and population standard deviation of source
 * elements selected by mask. Mask must be a same-sized single-channel UInt8
 * Mat; any nonzero value selects the element. All-zero masks return zero mean
 * and standard-deviation Scalars. Empty source is rejected. Source supports
 * one to four channels.
 */
opencv_core_status
opencv_core_mat_mean_std_dev_masked(
    const opencv_core_mat_handle *mat, const opencv_core_mat_handle *mask,
    opencv_core_scalar *out_mean, opencv_core_scalar *out_standard_deviation);

/*
 * Computes the requested absolute norm over every scalar component of mat.
 * Empty Mats return zero according to OpenCV semantics. OpenCV < 4.8
 * converts CV_16F sources to CV_32F before cv::norm; OpenCV 4.8+
 * passes CV_16F through to native cv::norm.
 */
opencv_core_status
opencv_core_mat_norm(const opencv_core_mat_handle *mat, int32_t norm_kind,
                     double *out_norm);

/*
 * Computes the requested absolute norm over source elements selected by mask.
 * Mask must be a same-sized single-channel UInt8 Mat; any nonzero value
 * selects the complete source element, including every channel. Empty sources
 * and all-zero masks return zero according to OpenCV semantics. OpenCV
 * < 4.8 converts CV_16F sources to CV_32F before cv::norm; OpenCV 4.8+
 * passes CV_16F through to native cv::norm.
 */
opencv_core_status
opencv_core_mat_norm_masked(const opencv_core_mat_handle *mat,
                            const opencv_core_mat_handle *mask,
                            int32_t norm_kind, double *out_norm);

/*
 * Computes cv::PSNR for two borrowed Mats. out_psnr must be non-null and is
 * initialized to zero; it remains zero on failure. Inputs and peak_value are
 * passed directly to OpenCV and the Mats remain borrowed and unmodified.
 */
/* Additive norms. All Mat handles are borrowed and unchanged; out_norm is
 * required and initialized to zero, remaining zero on every failure.
 * Numeric kind: 1=L1, 2=L2, 3=INF, 4=L2SQR (independent of native flags).
 * Unary numeric entry accepts only 4. Relative is exactly 0 or 1; 1 accepts
 * kinds 1..3 only. A null mask explicitly means no numeric selector mask.
 * Binary cell_bits is 1 or 2; no mask/relative mode is exposed.
 * Native int/count/stride safety is checked before dispatch. Public depth,
 * matching shape/type and numeric mask policy belong to thick Ada; raw
 * validation duplicates only conditions necessary for safe native execution
 * or correct empty-output handling. Int32 pairwise/Float16 unsafe dispatch is
 * rejected; unary Int32 semantic exclusion is enforced only by Ada.
 */
opencv_core_status opencv_core_mat_numeric_norm(
    const opencv_core_mat_handle *source, const opencv_core_mat_handle *mask,
    int32_t kind, double *out_norm);
opencv_core_status opencv_core_mat_difference_norm(
    const opencv_core_mat_handle *left, const opencv_core_mat_handle *right,
    const opencv_core_mat_handle *mask, int32_t kind, int32_t relative,
    double *out_norm);
opencv_core_status opencv_core_mat_binary_norm(
    const opencv_core_mat_handle *source, int32_t cell_bits, double *out_norm);
opencv_core_status opencv_core_mat_binary_difference_norm(
    const opencv_core_mat_handle *left, const opencv_core_mat_handle *right,
    int32_t cell_bits, double *out_norm);

opencv_core_status
opencv_core_mat_psnr(const opencv_core_mat_handle *left,
                     const opencv_core_mat_handle *right, double peak_value,
                     double *out_psnr);

/*
 * Finds extrema in a non-empty, two-dimensional, single-channel Mat.
 * Locations are reported as zero-based X (column) and Y (row) coordinates.
 */
opencv_core_status
opencv_core_mat_min_max_loc(const opencv_core_mat_handle *mat,
                            double *out_minimum, double *out_maximum,
                            int32_t *out_minimum_x, int32_t *out_minimum_y,
                            int32_t *out_maximum_x, int32_t *out_maximum_y);

/*
 * Finds extrema among elements selected by mask in a non-empty,
 * two-dimensional, single-channel Mat. Mask must be a same-sized,
 * single-channel UInt8 Mat; any nonzero value selects the element. An all-zero
 * mask returns zero extrema with (-1, -1) locations. Locations are reported
 * as zero-based X (column) and Y (row) coordinates.
 */
opencv_core_status
opencv_core_mat_min_max_loc_masked(
    const opencv_core_mat_handle *mat, const opencv_core_mat_handle *mask,
    double *out_minimum, double *out_maximum, int32_t *out_minimum_x,
    int32_t *out_minimum_y, int32_t *out_maximum_x, int32_t *out_maximum_y);

/* Dense minMaxIdx, borrowed inputs, no mutation/ownership transfer.
 * All outputs are required. Coordinate buffers each contain capacity int32_t
 * entries, where 1 <= capacity <= 32 and capacity >= source.dims. Coordinates
 * are zero-based in native dimension order (row, column for 2-D). Unused or
 * undefined coordinates are zero; each uint8_t Has flag is independently 0/1.
 * Scalars and all entries within an accepted capacity are cleared before
 * validation; failure never publishes partial results. An invalid capacity
 * clears scalars but does not access coordinate buffers.
 * Raw source/mask semantics follow native OpenCV, including version-dependent
 * Float16 support. Public Ada depth/mask policy is deliberately not imposed.
 */
opencv_core_status opencv_core_mat_min_max_indices(
    const opencv_core_mat_handle *source, double *minimum, double *maximum,
    int32_t *minimum_indices, int32_t *maximum_indices, int32_t capacity,
    int32_t *dimensions, uint8_t *has_minimum, uint8_t *has_maximum);
opencv_core_status opencv_core_mat_min_max_indices_masked(
    const opencv_core_mat_handle *source, const opencv_core_mat_handle *mask,
    double *minimum, double *maximum, int32_t *minimum_indices,
    int32_t *maximum_indices, int32_t capacity, int32_t *dimensions,
    uint8_t *has_minimum, uint8_t *has_maximum);

/*
 * Counts the number of nonzero scalar elements in a single-channel Mat.
 * Supports non-contiguous views. The result is returned as int64_t.
 * Defensive validation requires a valid 2D single-channel handle.
 */
opencv_core_status
opencv_core_mat_count_non_zero(const opencv_core_mat_handle *mat,
                               int64_t *out_count);

/*
 * Returns true if a single-channel Mat contains at least one nonzero element.
 * Supports non-contiguous views. The result is returned as uint8_t (0 or 1).
 * Defensive validation requires a valid 2D single-channel handle.
 */
opencv_core_status
opencv_core_mat_has_non_zero(const opencv_core_mat_handle *mat,
                              uint8_t *out_result);

/*
 * Writes row-major locations of nonzero elements from a two-dimensional,
 * single-channel Mat to caller-owned storage. Points are zero-based x
 * (column), y (row) coordinates relative to mat, including when mat is a
 * non-contiguous view. out_count is initialized to zero. capacity must be at
 * least the number of returned points; Float16 Mats are not supported.
 */
opencv_core_status
opencv_core_mat_find_non_zero(const opencv_core_mat_handle *mat,
                              opencv_core_point *out_points,
                              int64_t capacity, int64_t *out_count);

/*
 * Checks every scalar channel value of source in quiet mode. When
 * use_bounds is 0, OpenCV's default +/- DBL_MAX bounds are used. NaN
 * and +/- Infinity are invalid, and floating-point values are subject
 * to those default finite extrema; the positive maximum finite
 * endpoint is excluded by the half-open upper bound. When use_bounds
 * is 1, minimum and maximum are passed through to cv::checkRange.
 * out_valid is 1 when every value is accepted and 0 otherwise. On an
 * invalid Mat, out_x and out_y are the first-invalid column and row.
 * On a valid Mat they are the sentinel (-1, -1). use_bounds must be
 * 0 or 1. cv::checkRange has no Float16 path; Ada rejects Float16 first.
 */
opencv_core_status
opencv_core_mat_check_range(const opencv_core_mat_handle *source,
                            uint8_t use_bounds, double minimum, double maximum,
                            uint8_t *out_valid, int32_t *out_x, int32_t *out_y);

/*
 * Replaces every NaN scalar in an existing Float32 Mat with value.
 * Mutates the Mat represented by the borrowed handle; the handle is
 * not consumed and no result Mat is allocated. Ada accepts only Float32
 * (OpenCV 5.0 also accepts CV_64F); value is converted to float first.
 * Finite values and +/- Infinity are left unchanged. Multi-channel
 * and non-contiguous Mats are supported.
 */
opencv_core_status
opencv_core_mat_patch_nans(opencv_core_mat_handle *mat, double value);

/*
 * Completes a square floating-point Mat in place by copying one triangle
 * onto the other. The handle is borrowed and not consumed; no result Mat
 * is allocated. source_triangle is 0 (Upper_Triangle: copy upper -> lower)
 * or 1 (Lower_Triangle: copy lower -> upper). The diagonal is unchanged.
 * Supported depths are CV_32F and CV_64F. Any channel count is accepted
 * because each complete element is copied with elemSize(). Continuity is
 * not required. A typed 0x0 Float32 or Float64 Mat is a no-op.
 */
opencv_core_status
opencv_core_mat_complete_symmetry(opencv_core_mat_handle *mat,
                                  uint8_t source_triangle);

/*
 * Initializes an existing Mat in place as a scaled identity. The handle
 * is borrowed mutable storage and is not consumed; no result Mat is
 * allocated. value is borrowed. The matrix need not be square: every
 * off-diagonal element becomes zero and the main diagonal of length
 * min(rows, columns) receives value converted by OpenCV's Scalar
 * conversion. All eight public depths are accepted, including CV_16F.
 * Channel count must be 1 through 4. Continuity is not required.
 * A typed empty Mat is a no-op that preserves its metadata. A default
 * empty Mat is also a successful no-op.
 */
opencv_core_status
opencv_core_mat_set_identity(opencv_core_mat_handle *mat,
                             const opencv_core_scalar *value);

/*
 * Stable FileStorage mode identifiers for the C ABI. These are translated
 * explicitly to cv::FileStorage::Mode by the shim and are not OpenCV flags.
 */
#define OPENCV_CORE_FILE_STORAGE_READ_ONLY ((int32_t)0)
#define OPENCV_CORE_FILE_STORAGE_WRITE_ONLY ((int32_t)1)

/*
 * Opens a disk-backed cv::FileStorage and returns a newly owned handle.
 * filename is a borrowed NUL-terminated path. mode must be one of the
 * OPENCV_CORE_FILE_STORAGE_* identifiers above. On success out_storage
 * receives one independently owned handle. On every failure out_storage
 * remains null. OpenCV selects XML/YAML/JSON from the filename extension.
 */
opencv_core_status
opencv_core_file_storage_open(const char *filename, int32_t mode,
                              opencv_core_file_storage_handle **out_storage);

/* Null-safe and exception-contained. */
void opencv_core_file_storage_destroy(
    opencv_core_file_storage_handle *storage);

/*
 * Writes a borrowed Mat under name using FileStorage::write. name is a
 * borrowed NUL-terminated node name. The Mat handle is not consumed and
 * the source Mat is not modified.
 */
opencv_core_status
opencv_core_file_storage_write_mat(
    opencv_core_file_storage_handle *storage, const char *name,
    const opencv_core_mat_handle *value);

/*
 * Looks up name and reads it as a Mat. A missing node is a failure, not
 * an empty Mat. On success out_mat receives one independently owned Mat
 * handle whose storage does not depend on FileStorage lifetime. On every
 * failure out_mat remains null.
 */
opencv_core_status
opencv_core_file_storage_read_mat(
    const opencv_core_file_storage_handle *storage, const char *name,
    opencv_core_mat_handle **out_mat);

/*
 * Writes a signed 32-bit integer under name using FileStorage::write.
 * name is a borrowed NUL-terminated node name. OpenCV formats
 * integers through fs::itoa()/abs(int), so INT32_MIN is rejected.
 */
opencv_core_status
opencv_core_file_storage_write_int(
    opencv_core_file_storage_handle *storage, const char *name,
    int32_t value);

/*
 * Looks up name and reads it as a signed 32-bit integer. A missing node
 * is a failure. The node must be an OpenCV integer node; a real node is
 * rejected rather than rounded. On every failure *out_value is 0 when
 * out_value is non-null.
 */
opencv_core_status
opencv_core_file_storage_read_int(
    const opencv_core_file_storage_handle *storage, const char *name,
    int32_t *out_value);

/*
 * Writes a double under name using FileStorage::write. name is a
 * borrowed NUL-terminated node name.
 */
opencv_core_status
opencv_core_file_storage_write_double(
    opencv_core_file_storage_handle *storage, const char *name,
    double value);

/*
 * Looks up name and reads it as a double. A missing node is a failure.
 * A real node returns its exact OpenCV value. An integer node is widened
 * exactly to double. Strings and other node types are rejected. On every
 * failure *out_value is 0.0 when out_value is non-null.
 */
opencv_core_status
opencv_core_file_storage_read_double(
    const opencv_core_file_storage_handle *storage, const char *name,
    double *out_value);

/*
 * Writes a borrowed NUL-terminated string under name using
 * FileStorage::write. OpenCV persistence emitters measure string
 * values with strlen, so embedded NUL cannot be persisted.
 */
opencv_core_status
opencv_core_file_storage_write_string(
    opencv_core_file_storage_handle *storage, const char *name,
    const char *value);

/*
 * Looks up name and reads it as a string using a caller-owned buffer.
 * A missing node or a non-string node is a failure. FileNode remains
 * internal to the shim.
 *
 * Query mode: buffer == NULL and capacity == 0. On success *out_length
 * is the exact byte count and no bytes are copied.
 *
 * Copy mode: buffer != NULL and capacity >= the value length. On
 * success the exact bytes are copied and *out_length is that length.
 * The buffer is not NUL-terminated by this function.
 *
 * On every failure *out_length is 0 when out_length is non-null, and
 * no caller-visible bytes are written.
 */
opencv_core_status
opencv_core_file_storage_read_string(
    const opencv_core_file_storage_handle *storage, const char *name,
    char *buffer, uint64_t capacity, uint64_t *out_length);

/*
 * Stable FileStorage format identifiers for the C ABI. These are
 * translated explicitly to cv::FileStorage::FORMAT_* by the shim and
 * are not OpenCV flags.
 */
#define OPENCV_CORE_FILE_STORAGE_FORMAT_XML ((int32_t)0)
#define OPENCV_CORE_FILE_STORAGE_FORMAT_YAML ((int32_t)1)
#define OPENCV_CORE_FILE_STORAGE_FORMAT_JSON ((int32_t)2)

/*
 * Stable FileStorage structure-kind identifiers for the C ABI. These
 * are translated explicitly to cv::FileNode::MAP / cv::FileNode::SEQ
 * by the shim and are not OpenCV FileNode flags.
 */
#define OPENCV_CORE_FILE_STORAGE_STRUCTURE_MAP ((int32_t)0)
#define OPENCV_CORE_FILE_STORAGE_STRUCTURE_SEQUENCE ((int32_t)1)

/* Binding-owned FileNode categories, independent of OpenCV's flags.
 * On any failure with a non-null output, the output remains INVALID. */
#define OPENCV_CORE_FILE_NODE_KIND_INVALID ((int32_t)-1)
#define OPENCV_CORE_FILE_NODE_KIND_INTEGER ((int32_t)0)
#define OPENCV_CORE_FILE_NODE_KIND_REAL ((int32_t)1)
#define OPENCV_CORE_FILE_NODE_KIND_STRING ((int32_t)2)
#define OPENCV_CORE_FILE_NODE_KIND_SEQUENCE ((int32_t)3)
#define OPENCV_CORE_FILE_NODE_KIND_MAPPING ((int32_t)4)

/*
 * Opens a memory-backed cv::FileStorage for writing and returns a newly
 * owned handle. format must be one of the
 * OPENCV_CORE_FILE_STORAGE_FORMAT_* identifiers above. On success
 * out_storage receives one independently owned handle. On every failure
 * out_storage remains null. No file is created.
 */
opencv_core_status
opencv_core_file_storage_open_memory_write(
    int32_t format, opencv_core_file_storage_handle **out_storage);

/*
 * Opens a memory-backed cv::FileStorage for reading and returns a newly
 * owned handle. text is a borrowed NUL-terminated document. OpenCV
 * auto-detects XML, YAML, or JSON from the contents. The handle
 * owns a copy of text for the FileStorage lifetime. On success
 * out_storage receives one independently owned handle. On every failure
 * out_storage remains null.
 */
opencv_core_status
opencv_core_file_storage_open_memory_read(
    const char *text, opencv_core_file_storage_handle **out_storage);

/*
 * Finalizes a memory-backed write FileStorage and copies the serialized
 * document into a caller-owned buffer. releaseAndGetString is invoked
 * at most once; later calls read the cached result.
 *
 * Query mode: buffer == NULL and capacity == 0. On success *out_length
 * is the exact byte count and no bytes are copied.
 *
 * Copy mode: buffer != NULL and capacity >= the text length. On
 * success the exact bytes are copied and *out_length is that length.
 * The buffer is not NUL-terminated by this function.
 *
 * Disk-backed storage and memory readers are rejected. On every
 * failure *out_length is 0 when out_length is non-null, and no
 * caller-visible bytes are written.
 */
opencv_core_status
opencv_core_file_storage_finish_memory_write(
    opencv_core_file_storage_handle *storage, char *buffer,
    uint64_t capacity, uint64_t *out_length);

/*
 * Starts a nested mapping or sequence. kind must be one of the
 * OPENCV_CORE_FILE_STORAGE_STRUCTURE_* identifiers above. name is a
 * borrowed NUL-terminated node name. A nonempty name creates a named
 * child of the current mapping or root. An empty string creates an
 * unnamed sequence element and is valid only while writing a sequence.
 * FileNode::FLOW and typeName are not exposed.
 */
opencv_core_status
opencv_core_file_storage_begin_structure(
    opencv_core_file_storage_handle *storage, const char *name, int32_t kind);

/*
 * Ends the current nested mapping or sequence opened by
 * begin_structure. The implicit root mapping cannot be closed.
 * OpenCV endWriteStruct is invoked before the ABI write stack is
 * popped. An empty write stack is a failure.
 */
opencv_core_status
opencv_core_file_storage_end_structure(
    opencv_core_file_storage_handle *storage);

/*
 * Enters a named child mapping or sequence. kind must be one of the
 * OPENCV_CORE_FILE_STORAGE_STRUCTURE_* identifiers. The child must
 * exist and match kind. Named entry is valid at root or inside a
 * mapping. FileNode remains internal to the handle.
 */
opencv_core_status
opencv_core_file_storage_enter_named_structure(
    opencv_core_file_storage_handle *storage, const char *name, int32_t kind);

/*
 * Enters an indexed child mapping or sequence of the current sequence.
 * kind must be one of the OPENCV_CORE_FILE_STORAGE_STRUCTURE_*
 * identifiers. index is zero-based. The child must exist and match
 * kind. Indexed entry is valid only inside a sequence.
 */
opencv_core_status
opencv_core_file_storage_enter_indexed_structure(
    opencv_core_file_storage_handle *storage, uint64_t index, int32_t kind);

/*
 * Leaves the current read mapping or sequence and returns to the
 * parent context. The implicit root cannot be left.
 */
opencv_core_status
opencv_core_file_storage_leave_structure(
    opencv_core_file_storage_handle *storage);

/*
 * Returns FileNode::size of the current sequence. Valid only while
 * the current read context is a sequence. On every failure
 * *out_length is 0 when out_length is non-null.
 */
opencv_core_status
opencv_core_file_storage_sequence_length(
    const opencv_core_file_storage_handle *storage, uint64_t *out_length);

/* Root (stream 0) or entered mapping; failure leaves *out_length at zero. */
opencv_core_status opencv_core_file_storage_map_length(
    const opencv_core_file_storage_handle *storage, uint64_t *out_length);

/* Zero-based OpenCV mapping iteration order. Null buffer and zero capacity
 * query the byte length; a non-null buffer copies exactly that many bytes,
 * without a NUL terminator. Failure leaves *out_length at zero. */
opencv_core_status opencv_core_file_storage_map_key_at(
    const opencv_core_file_storage_handle *storage, uint64_t index,
    char *buffer, uint64_t capacity, uint64_t *out_length);

/* Observe a named root/map child or indexed sequence child without changing
 * navigation. Missing nodes and incorrect contexts fail with INVALID output.
 * A serialized Mat is a mapping, not a separate FileNode kind. */
opencv_core_status opencv_core_file_storage_node_kind(
    const opencv_core_file_storage_handle *storage, const char *name,
    int32_t *out_kind);
opencv_core_status opencv_core_file_storage_node_kind_at(
    const opencv_core_file_storage_handle *storage, uint64_t index,
    int32_t *out_kind);

/*
 * Reads the indexed current-sequence element as a Mat. A missing or
 * out-of-range index is a failure. On success out_mat receives one
 * independently owned Mat handle. On every failure out_mat remains
 * null.
 */
opencv_core_status
opencv_core_file_storage_read_mat_at(
    const opencv_core_file_storage_handle *storage, uint64_t index,
    opencv_core_mat_handle **out_mat);

/*
 * Reads the indexed current-sequence element as a signed 32-bit
 * integer. The node must be an OpenCV integer node. On every failure
 * *out_value is 0 when out_value is non-null.
 */
opencv_core_status
opencv_core_file_storage_read_int_at(
    const opencv_core_file_storage_handle *storage, uint64_t index,
    int32_t *out_value);

/*
 * Reads the indexed current-sequence element as a double. A real node
 * returns its exact OpenCV value. An integer node is widened exactly
 * to double. On every failure *out_value is 0.0 when out_value is
 * non-null.
 */
opencv_core_status
opencv_core_file_storage_read_double_at(
    const opencv_core_file_storage_handle *storage, uint64_t index,
    double *out_value);

/*
 * Reads the indexed current-sequence element as a string using a
 * caller-owned buffer. Query and copy modes match
 * opencv_core_file_storage_read_string.
 */
opencv_core_status
opencv_core_file_storage_read_string_at(
    const opencv_core_file_storage_handle *storage, uint64_t index,
    char *buffer, uint64_t capacity, uint64_t *out_length);

/*
 * Native cv::Quatf / cv::Quatd values (CORE-QUAT-001).
 *
 * Quaternions are plain value structs; no handle or ownership exists. w is
 * the scalar component. Products are Hamilton products evaluated by
 * cv::Quat::operator*. Rotation matrices are row-major cv::Matx<T, 3, 3>
 * values (values[row * 3 + column]) acting on column vectors.
 *
 * opencv_core_quaternion_available reports whether this shim was compiled
 * against OpenCV headers providing cv::Quat (4.5.1 or newer). It cannot
 * fail. When it reports 0, every other quaternion function returns
 * OPENCV_CORE_ERROR_OPENCV with a "requires OpenCV 4.5.1" diagnostic.
 *
 * Every other function clears the error state, zeroes *out when out is
 * non-null, returns OPENCV_CORE_ERROR_INVALID_ARGUMENT for a null pointer,
 * and publishes *out only after the native operation succeeds. Native
 * cv::Exception failures (for example normalizing a quaternion whose norm
 * is below cv::Quat::CV_QUAT_EPS) are reported as OPENCV_CORE_ERROR_OPENCV.
 */
typedef struct {
    float w;
    float x;
    float y;
    float z;
} opencv_core_float32_quaternion;

typedef struct {
    double w;
    double x;
    double y;
    double z;
} opencv_core_float64_quaternion;

typedef struct {
    float values[9];
} opencv_core_float32_matx33;

typedef struct {
    double values[9];
} opencv_core_float64_matx33;

uint8_t opencv_core_quaternion_available(void);

#define OPENCV_CORE_DECLARE_QUATERNION_API(quat, vec3, matx33, scalar)        \
    opencv_core_status quat##_add(const quat *left, const quat *right,        \
                                  quat *out);                                 \
    opencv_core_status quat##_subtract(const quat *left, const quat *right,   \
                                       quat *out);                            \
    opencv_core_status quat##_negate(const quat *value, quat *out);           \
    opencv_core_status quat##_multiply(const quat *left, const quat *right,   \
                                       quat *out);                            \
    opencv_core_status quat##_conjugate(const quat *value, quat *out);        \
    opencv_core_status quat##_inverse(const quat *value, quat *out);          \
    opencv_core_status quat##_normalize(const quat *value, quat *out);        \
    opencv_core_status quat##_norm(const quat *value, scalar *out);           \
    opencv_core_status quat##_dot(const quat *left, const quat *right,        \
                                  scalar *out);                               \
    opencv_core_status quat##_from_axis_angle(scalar angle,                   \
                                              const vec3 *axis, quat *out);   \
    opencv_core_status quat##_from_rotation_vector(const vec3 *rotation,      \
                                                   quat *out);                \
    opencv_core_status quat##_to_rotation_vector(const quat *value,           \
                                                 vec3 *out);                  \
    opencv_core_status quat##_from_rotation_matrix(const matx33 *matrix,      \
                                                   quat *out);                \
    opencv_core_status quat##_to_rotation_matrix(const quat *value,           \
                                                 matx33 *out);                \
    opencv_core_status quat##_rotate(const quat *value, const vec3 *vector,   \
                                     vec3 *out);                              \
    opencv_core_status quat##_slerp(const quat *start, const quat *finish,    \
                                    scalar t, quat *out);                     \
    opencv_core_status quat##_nlerp(const quat *start, const quat *finish,    \
                                    scalar t, quat *out);

/* Compatibility corrections, each implemented only with native cv::Quat
 * operations (see docs/core-quat-001.md):
 * - to_rotation_vector selects the w >= 0 representative (angle in
 *   [0, pi]) and, below CV_QUAT_EPS vector norm, uses the native unit
 *   log() first-order branch where toRotVec() divides by zero. It is
 *   evaluated with cv::Quatd for both precisions.
 * - from_rotation_vector uses native exp() for positive magnitudes below
 *   CV_QUAT_EPS, which createFromRvec() rounds to the identity.
 * - from_rotation_matrix selects the w >= 0 representative.
 * - slerp and nlerp replace finish with -finish when the native dot product
 *   is negative, so start keeps its sign. slerp is evaluated with
 *   cv::Quatd::slerp for both precisions (OpenCV 4.5.1-4.7 cannot
 *   instantiate Quatf::slerp). */
OPENCV_CORE_DECLARE_QUATERNION_API(opencv_core_float32_quaternion,
                                   opencv_core_float32_vec3,
                                   opencv_core_float32_matx33, float)
OPENCV_CORE_DECLARE_QUATERNION_API(opencv_core_float64_quaternion,
                                   opencv_core_float64_vec3,
                                   opencv_core_float64_matx33, double)

/*
 * Native cv::Affine3f / cv::Affine3d values (CORE-AFFINE-001).
 *
 * Transformations are plain value structs holding the row-major 4 x 4
 * homogeneous matrix (values[row * 4 + column]) acting on column vectors;
 * no handle or ownership exists. cv::Affine3 is present on every supported
 * OpenCV release.
 *
 * Every function clears the error state, zeroes *out when out is non-null,
 * returns OPENCV_CORE_ERROR_INVALID_ARGUMENT for a null pointer, and
 * publishes *out only after the native operation succeeds. multiply is the
 * matrix product left * right. inverse uses cv::DECOMP_LU and yields a zero
 * matrix when native LU rejects a pivot. rotate_vector evaluates the native
 * rotation in the transformation's own precision.
 * opencv_core_affine3_linear_singular_values returns the singular values of
 * a 3 x 3 matrix, largest first (cv::SVD::compute).
 */
typedef struct {
    float values[16];
} opencv_core_float32_matx44;

typedef struct {
    double values[16];
} opencv_core_float64_matx44;

#define OPENCV_CORE_DECLARE_AFFINE3_API(p, vec3, matx33, matx44)              \
    opencv_core_status p##_identity(matx44 *out);                             \
    opencv_core_status p##_from_matrix(const matx44 *matrix, matx44 *out);    \
    opencv_core_status p##_from_linear(const matx33 *linear,                  \
                                       const vec3 *translation, matx44 *out); \
    opencv_core_status p##_from_rotation_vector(                              \
        const vec3 *rotation, const vec3 *translation, matx44 *out);          \
    opencv_core_status p##_linear(const matx44 *value, matx33 *out);          \
    opencv_core_status p##_translation(const matx44 *value, vec3 *out);       \
    opencv_core_status p##_multiply(const matx44 *left, const matx44 *right,  \
                                    matx44 *out);                             \
    opencv_core_status p##_inverse(const matx44 *value, matx44 *out);         \
    opencv_core_status p##_transform_point(const matx44 *value,               \
                                           const vec3 *point, vec3 *out);     \
    opencv_core_status p##_transform_vector(const matx44 *value,              \
                                            const vec3 *vector, vec3 *out);   \
    opencv_core_status p##_rotate_vector(const matx44 *value,                 \
                                         const vec3 *rotation, matx44 *out);  \
    opencv_core_status p##_rotate_matrix(const matx44 *value,                 \
                                         const matx33 *rotation,              \
                                         matx44 *out);                        \
    opencv_core_status p##_translate(const matx44 *value, const vec3 *offset, \
                                     matx44 *out);

OPENCV_CORE_DECLARE_AFFINE3_API(opencv_core_float32_affine3,
                                opencv_core_float32_vec3,
                                opencv_core_float32_matx33,
                                opencv_core_float32_matx44)
OPENCV_CORE_DECLARE_AFFINE3_API(opencv_core_float64_affine3,
                                opencv_core_float64_vec3,
                                opencv_core_float64_matx33,
                                opencv_core_float64_matx44)

opencv_core_status opencv_core_affine3_linear_singular_values(
    const opencv_core_float64_matx33 *linear, opencv_core_float64_vec3 *out);

/* Dual quaternion value operands. Each part is WXYZ. No native layout,
 * ownership or allocation crosses the boundary. Outputs are zeroed on
 * failure and must not overlap inputs. */
typedef struct {
    opencv_core_float32_quaternion real, dual;
} opencv_core_float32_dualquat;
typedef struct {
    opencv_core_float64_quaternion real, dual;
} opencv_core_float64_dualquat;

#define OPENCV_CORE_DQ_ADD 0
#define OPENCV_CORE_DQ_SUBTRACT 1
#define OPENCV_CORE_DQ_SCALE 2
#define OPENCV_CORE_DQ_DIVIDE 3
#define OPENCV_CORE_DQ_MULTIPLY 4
#define OPENCV_CORE_DQ_CONJUGATE 5
#define OPENCV_CORE_DQ_NORM 6
#define OPENCV_CORE_DQ_NORMALIZE 7
#define OPENCV_CORE_DQ_INVERSE 8
#define OPENCV_CORE_DQ_ENCODE 9
#define OPENCV_CORE_DQ_SCLERP 10
#define OPENCV_CORE_DQ_BLEND 11

/* Encode consumes (rotation, pure translation) as its left operand. For
 * interpolation both operands are unit, already in the same hemisphere.
 * The right pointer is mandatory, even for unary operations. */
uint8_t opencv_core_dualquat_available(void);
opencv_core_status opencv_core_float32_dualquat_evaluate(
    int32_t op, const opencv_core_float32_dualquat *left,
    const opencv_core_float32_dualquat *right, float scalar,
    opencv_core_float32_dualquat *out);
opencv_core_status opencv_core_float64_dualquat_evaluate(
    int32_t op, const opencv_core_float64_dualquat *left,
    const opencv_core_float64_dualquat *right, double scalar,
    opencv_core_float64_dualquat *out);
opencv_core_status opencv_core_float32_dualquat_translation(
    const opencv_core_float32_dualquat *value, opencv_core_float32_vec3 *out);
opencv_core_status opencv_core_float64_dualquat_translation(
    const opencv_core_float64_dualquat *value, opencv_core_float64_vec3 *out);

#ifdef __cplusplus
}
#endif

#endif
