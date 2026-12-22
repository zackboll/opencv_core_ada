# CORE-AFFINE-001 — native 3D affine transformations

**Current crate version:** `0.5.2` (no version change; additive API).

Implements the Affine3 part of roadmap task **CORE-OPT-02**. Dual quaternions
remain out of scope (CORE-OPT-03, unchanged).

**Status: LOCAL_QUALIFIED_DOCS_BLOCKED.** Not pushed; no pull request.

## Public API

`OpenCV.Core.Affine_Transforms` provides `Float32_Affine3` and
`Float64_Affine3`: private value types holding the 4 × 4 homogeneous matrix,
with no handle, heap allocation or finalization.

| Item | Purpose |
| --- | --- |
| `Identity` | Native identity; the expected type selects the precision. A default object is also the identity |
| `From_Matrix`, `To_Matrix` | 4 × 4 homogeneous matrix (row 3 must be exactly `(0, 0, 0, 1)`) |
| `From_Linear` | 3 × 3 linear part and translation |
| `From_Rotation_Vector`, `From_Quaternion` | Rigid transformation and translation |
| `Linear_Part`, `Translation` | Component extraction |
| `"*"`, `Compose` | Composition |
| `Inverse` | General inverse with a reciprocal-condition limit |
| `Transform_Point`, `Transform_Vector` | Positions (`L*p + t`) and directions (`L*v`) |
| `Rotate`, `Rotate_By_Matrix`, `Rotate_By_Quaternion`, `Translate` | Further operations in the destination frame |
| `Is_Rigid` | Orthonormal linear part with determinant +1 |

`OpenCV.Core.Float32_Matx4x4` and `OpenCV.Core.Float64_Matx4x4` are new
`Fixed_Matrices` instances. The existing `Vec3`, `Matx3x3` and quaternion types
are reused. No existing public declaration changed.

The type is private, not a plain record, so that row 3 stays `(0, 0, 0, 1)`
and every element stays finite.

## Conventions

The package specification documents them in full: column vectors;
`(Row, Column)` indexing with translation in column 3; `A * B` applies `B`
first; `Compose (First, Second) = Second * First`; a pose of frame B in frame A
maps B coordinates to A coordinates; translation affects positions, not
directions; radians, right-handed active rotation; Hamilton quaternions with
`q ≡ -q`.

General and rigid transformations are distinct. No operation assumes the linear
part is a rotation; `Rotate_By_Matrix` rejects non-rotations, and
`Quaternions.From_Rotation_Matrix` rejects a non-rigid `Linear_Part`.

## Native availability

`opencv2/core/affine.hpp` is present on every lane (4.1.0, 4.6.0, 4.10.0,
5.0.0, 5.1.0). Compared across the lane images, the headers differ only in
`acos` versus `std::acos` (4.1), a Doxygen group (5.x) and `static inline`
versus `inline` (5.1). Only `From_Quaternion` and `Rotate_By_Quaternion` need
native quaternions (4.5.1); on 4.1 they raise `OpenCV_Error`.

## Native behaviors and narrowly scoped corrections

Each uses native OpenCV operations only; no numerical algorithm is
reimplemented. The independent native probe records the behaviors.

| Native behavior | Binding behavior |
| --- | --- |
| `inv()` defaults to `DECOMP_SVD`, a pseudo-inverse. With translation 1e8 it returns a non-affine result (`(3,3)` ≈ 1.7e-17) | `inv(cv::DECOMP_LU)`: affine row kept exactly; accuracy independent of translation |
| Neither method reports singularity usefully: SVD returns a pseudo-inverse; LU returns an all-zero matrix below an absolute pivot floor and accepts rank-deficient matrices whose pivots round above it | Ada rejects when σmin ≤ tolerance × σmax of the linear part (native `cv::SVD::compute`, on the matrix scaled by its largest element), and reports the all-zero LU result as an error |
| `rotate(Vec3)` evaluates the rotation through `Affine3f` on every release, so `Affine3d` loses precision (drift ≈ 3e-8) | The same native `Affine3<T>(rvec)` and `rotate(Mat3)` operations, in `T` |
| `toRotMat3x3()` returns the **identity** when a finite quaternion's norm overflows | `Quaternions.Norm` is evaluated first, so the overflow raises `OpenCV_Error` |

Consequence of the LU floor: a uniformly tiny but perfectly conditioned scale
(about 1.2e-6 in Float32, 2.2e-14 in Float64) is rejected. This is documented
on `Inverse`, as is the weakness of `Tolerance => 0.0`.

## Validation-boundary review (`cpp/opencv_core_shim.cpp` changed)

| Shim guard | Classification |
| --- | --- |
| `out == nullptr`, any operand pointer null | ABI / memory safety |
| `*out = Out{}` before work; publish only after success | Output initialization and failure atomicity |
| `try`/`catch (...)` → `translate_current_exception` | Exception containment |

Public semantic policy lives only in Ada: finiteness, the affine last row,
proper-rotation matrices, tolerance ranges and singularity.

**No public semantic validation is duplicated in the C++ shim.**

## C ABI

27 additive `opencv_core_*` exports: 13 operations × {`float32`, `float64`}
plus `opencv_core_affine3_linear_singular_values`, with two new plain structs
(`opencv_core_float{32,64}_matx44`). The new shim block and declarations are
appended after all existing code, so recorded Core API audit anchors keep their
coordinates.
