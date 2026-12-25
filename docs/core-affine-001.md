# CORE-AFFINE-001 — native 3D affine transformations

**Current crate version:** `0.5.2` (no version change; additive API).

Implements the Affine3 part of roadmap task **CORE-OPT-02**. Dual quaternions
remain out of scope (CORE-OPT-03, unchanged).

**Status: LOCAL_QUALIFIED_DOCS_BLOCKED.** Not pushed; no pull request.

## Identities

| Item | Commit | Tree |
| --- | --- | --- |
| Quaternion baseline (CORE-QUAT-001, unmodified) | `9bfd4e237ed8d6adbb74383ace74a0d9af005bfa` | `39134a35868590b18f0b925c56c6e2b348151a55` |
| First affine candidate (superseded) | `c05b25a643fa37488581534c472a8b375e369209` | `7c6c7c40657ae168f777ba1453a0830e421381da` |
| **Qualified affine candidate** | `3ccaf1fef72a46bb18925b7397c17a420c9ce2c5` | `e4a353c239ee4f6a0645f349477647441ae835b8` |

The commit that records these results is a documentation-only child of the
qualified candidate.

`c05b25a` failed the installed consumers on the lanes that reached them: the
new consumer block used `()` array aggregates, which `-gnat2022 -gnatwe`
rejects. `3ccaf1f` changes only that test program and adds a reproduction
script (no `cpp/` or `src/` change). All lanes were rerun on `3ccaf1f`.
No CORE-QUAT-001 qualification result is reused as evidence for this task. The
lane logs for `c05b25a` were replaced by the rerun and are not retained.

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
coordinates. `nm` on the shim archive: all 661 baseline exports retained, 688
total. No existing public Ada specification changed.

## Qualification

`Affine_Tests` registers 12 cases (2,095 tests in total, 2,083 before). Each
runs the same generic checks for Float32 and Float64 against hand-computed
values; the quaternion case checks agreement on 4.5.1+ and the documented
`OpenCV_Error` on 4.1. An independent native probe, an actual-shim C ABI probe
(native and ASan/UBSan with LeakSanitizer) and the worked example are wired
into the Linux compatibility workflow. Native reports:
[4.1.0](affine-qualification/native-probe-4.1.0-linux-x86_64.txt),
[4.6.0](affine-qualification/native-probe-4.6.0-linux-x86_64.txt),
[4.10.0](affine-qualification/native-probe-4.10.0-linux-x86_64.txt),
[5.0.0](affine-qualification/native-probe-5.0.0-linux-x86_64.txt),
[5.1.0](affine-qualification/native-probe-5.1.0-linux-x86_64.txt).

### Compatibility lanes (Linux x86-64, Podman, images from `containers/`)

| Gate | 4.1.0 | 4.6.0 | 4.10.0 | 5.0.0 | 5.1.0 |
| --- | --- | --- | --- | --- | --- |
| AUnit (`OPENCV_CORE_CI=1`) | 2,095 | 2,095 | 2,095 | 2,095 | 2,095 |
| Affine native probe checks | 44 | 48 | 48 | 48 | 48 |
| Affine shim probe, native + ASan/UBSan | 59 | 59 | 59 | 59 | 59 |
| Affine example; other shim probes | pass | pass | pass | pass | pass |
| Layout and all-family controls | pass | pass | pass | pass | pass |
| Installed and relocated consumer | pass | pass | pass | pass | pass |
| Alire consumer | not runnable | pass | not runnable | not runnable | not runnable |
| Max `GLIBCXX` of the test binary | 3.4.29 | 3.4.29 | 3.4.32 | 3.4.32 | 3.4.32 |

The Debian 12 runtime correction is preserved.

**Alire consumer, "not runnable".** In the source-built 4.1, 5.0 and 5.1
images, Alire cannot resolve the `opencv` system crate, so `alr with` adds
nothing. The same step on the unchanged baseline in the 5.0 image fails the
same way. The 4.10 image has no `python3` for the isolation verifier; the
consumer itself printed `PASS core consumer`. The consumer and verifier pass on
Debian 12 / 4.6 and on the Debian 13 / 4.10 host.

### Other local gates

| Gate | Result |
| --- | --- |
| Debian 12 checkout-free, Alire-free consumer | pass |
| GNAT 12.2 native production, AUnit (2,095), boundaries, consumers | pass |
| GNAT 12 source-unit controls, native and AArch64 (compile only) | 8/8 each |
| Host: installed/relocated, root-value and relocatable-library consumers | pass |
| Host: independent Alire consumer with the checkout withdrawn | pass |
| Core API audit (`--allow-incomplete`) and portable-scope check | pass |
| `tests/coverage` | 101 tests, 1 skipped |
| Cross-configuration, module-bridge, AdaCore 25 synthetic tests | 56, 3, 7 pass |
| External shim install test (under `alr exec`) | 3/3 |
| Clang syntax check of the shim and affine probes | pass (`_Atomic` warnings only) |

## Documentation

Native GNATdoc 26.0.0 documents the new packages with **0 warnings** (empty
delta against the baseline file). Two independent generations are
byte-identical.

### Deferred publication gates

The CORE-QUAT-001
[enhancer blocker](quaternion-qualification/enhancer-0.1.10-blocker.md) still
applies. No gate, pin, record or documentation script was changed.

| Gate | Result on the candidate |
| --- | --- |
| `generate_docs.sh` | stops at `public source inventory changed` (pin 195; baseline 197; candidate 200) |
| `verify_core_enhancer.py` | `pristine native inventory/hash mismatch; independent requalification required` |
| `test_core_enhancer`, `_examples`, `_verified_examples`, `test_gnatdoc_guides`, `_navigation` | 23, 24, 16, 21 and 4 errors: no `_site` or enhancer input exists |
| `test_core_source_view` | 1 error, `stale specification authorization` (29 skipped) |
| `test_highlight_gnatdoc_ada`, `test_link_gnatdoc_types`, `test_gnatdoc_instances` | pass |
| Browser, historical comparison, publication accounting | not run; they need a generated site |

The test modules in this table give identical output on the baseline.

### Additional enhancer limitation (recorded separately)

v0.1.10 also rejects both 4 × 4 instances; see the
[reproduction](affine-qualification/enhancer-0.1.10-matx4x4-repro.py). The
correction must cover `Float32_Matx4x4`, `Float64_Matx4x4` and
`Float64_Matx3x3`, **none with a conversion package**. Publication then needs
28 qualified instances and 200 public specifications (169 bodies).

An unreleased matrix candidate found locally under
`/tmp/gnatdoc-generic-matrix-001` rendered both 4 × 4 instances from the
synthetic tree when the record declared no conversion (`mat_conversion`
null). This is an observation only: it was not reviewed or adopted.

A diagnostic run of the released v0.1.10 `inventory`, `enhance` and `verify`
commands, with generic instances, guides and source view **removed** from a
temporary configuration, succeeded on 200 packages. It is not a qualification.

### Preserved publication inputs

Outside the repository, in `../core-affine-001-evidence/publication-inputs/`
(relative to the worktree): public sources, configuration, pristine native
output and the GNATdoc log for `3ccaf1f`; 610 files; `SHA256SUMS` digest
`5ee2cabd3ca72369fd5b6e41d44af62f61a29e7c879be380a7b9820953d6cd85`.
Lane logs are beside it in `logs/`.

## Finding in the CORE-QUAT-001 baseline (not changed)

`cv::Quat` normalization silently fails when the norm of finite components
overflows. Through the public binding (Float32, components 1e30):

- `To_Rotation_Matrix` returns the identity;
- `Rotate` returns the input vector unchanged;
- `Normalize` returns the zero quaternion.

This contradicts the quaternion specification, which says overflow raises
`OpenCV_Error`. Native `toRotMat3x3` does the same in Float64 (1e200). The
affine entry points reject such input. The baseline was left unmodified, as
instructed; it needs a separate corrective task.

## Limitations

- **Not run:** macOS (pinned, rolling, MacPorts), Windows MSYS2, Ubuntu ARM64
  and full AArch64 cross builds; hosted CI; GNATprove; GNATcov.
- **Upstream OpenCV:** the native behaviors listed above are corrected or
  guarded in the binding and have not been reported upstream.
- **Formatting:** `gnatformat --check` asks for a blank line before `package`
  in the two new matrix specifications. It is omitted because it detaches the
  GNATdoc comment, as in the existing `Matx3x3` specifications.
- `Inverse` rejects uniformly tiny scales below the native LU pivot floor, and
  `Tolerance => 0.0` does not reliably detect rank deficiency.
