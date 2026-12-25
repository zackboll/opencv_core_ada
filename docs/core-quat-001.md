# CORE-QUAT-001 — native quaternion math and rotation conversions

**Current crate version:** `0.5.2` (no version change; additive API).

Implements roadmap task **CORE-OPT-02** (quaternion subset only). This adds
`OpenCV.Core.Quaternions`: native `cv::Quatf` / `cv::Quatd` value types with
rotation conversions and interpolation. Dual quaternions and Affine3
conversions remain out of scope (CORE-OPT-03, unchanged).

## Public API

| Item | Purpose |
| --- | --- |
| `Float32_Quaternion`, `Float64_Quaternion` | Plain value records `(W, X, Y, Z)`; `W` is the scalar part. No handle, heap or finalization |
| `Float32_Identity`, `Float64_Identity` | `(1, 0, 0, 0)` |
| `Is_Available` | Capability query; never raises, callable on every release |
| `"+"`, `"-"` (binary and unary), `"*"` | Component sum/difference/negation; Hamilton product |
| `Compose (First, Second)` | Rotate by `First`, then `Second` (`Second * First`) |
| `Conjugate`, `Inverse`, `Norm`, `Normalize`, `Dot` | Native `cv::Quat` operations |
| `From_Axis_Angle`, `From_Rotation_Vector`, `To_Rotation_Vector` | Axis-angle and rotation-vector conversions (radians) |
| `From_Rotation_Matrix`, `To_Rotation_Matrix` | 3 × 3 conversions using `Float32_Matx3x3` / new `Float64_Matx3x3` |
| `Rotate` | Rotates a `Float32_Vec3` / `Float64_Vec3` |
| `Slerp`, `Nlerp` | Shortest-arc interpolation |
| `Same_Rotation` | Rotation equivalence (`q` ≡ `-q`), distinct from component `"="` |

The API is one non-generic package with Float32/Float64 overloads, as
approved for this task. It reuses the existing `Float32_Vec3`, `Float64_Vec3`
and `Float32_Matx3x3` instances. `OpenCV.Core.Float64_Matx3x3` is a new
`Fixed_Matrices` instance, the `Matx33d` counterpart, because no Float64
3 × 3 value type existed. No existing declaration changed.

## Conventions (documented in the package specification)

- **Hamilton multiplication:** `i*i = j*j = k*k = ijk = -1`, so `i*j = k` and
  `j*i = -k`. As rotations, the right factor is applied first.
- **Active, right-handed rotation** of vectors in one fixed frame:
  `Rotate (Q, V)` = vector part of `Q * (0, V) * Conjugate (Q)`.
- **Column vectors:** `To_Rotation_Matrix (Q) * V = Rotate (Q, V)`. The ABI
  passes matrices row-major, matching `cv::Matx::val`.
- **Radians** for every angle and rotation-vector magnitude.
- **Equivalence:** `Q` and `-Q` are the same orientation. Predefined `"="` is
  exact component equality and distinguishes them; `Same_Rotation` does not.

The specification includes a worked rotation-composition example (Z-then-X
carries the X axis to Z; the reverse order carries it to Y). The
`Noncommuting_Composition` test executes exactly that example.

## Version availability

`cv::Quat` first appears in OpenCV **4.5.1**. It is absent from 4.5.0
([tree](https://github.com/opencv/opencv/tree/4.5.0/modules/core/include/opencv2/core))
and present from 4.5.1
([tree](https://github.com/opencv/opencv/tree/4.5.1/modules/core/include/opencv2/core)).
This agrees with the pinned census, which records the Quat headers as absent
in 4.1.0 and present in 4.6.0, 4.10.0 and 5.0.0.

| Lane | Native quaternion | Binding behavior |
| --- | --- | --- |
| 4.1.0 | absent | `Is_Available = False`; every other operation raises `OpenCV_Error` ("requires OpenCV 4.5.1 or newer") |
| 4.6.0, 4.10.0, 5.0.0, 5.1.0 | present | Full API |

The guard is `#if` on `CV_VERSION_MAJOR/MINOR/REVISION` inside the shim, so
the 4.1 shim compiles without the header and exports the same symbols. No
substitute quaternion implementation exists. On releases without
quaternions, the same exported functions report `OPENCV_CORE_ERROR_OPENCV`,
which the thick layer translates into the binding's normal `OpenCV_Error`.

## Native defects and narrowly scoped corrections

Inspected implementations: the 4.5.1, 4.6.0, 4.7.0, 4.8.0, 4.10.0
(installed), 5.0.0 and 5.1.0 `quaternion.inl.hpp`. Every correction is
composed only of native `cv::Quat` operations. None reimplements quaternion
mathematics.

| Native behavior (evidence) | Correction |
| --- | --- |
| `toRotVec()` divides by `sin(angle/2)`: **NaN for the identity** (all releases). In float it is also **NaN for small angles**; the 4.10 probe records `f32_native_torotvec_angle_1e-4_x = -nan` | Evaluated with `cv::Quatd` for both precisions. Normalize, select the `w ≥ 0` representative, then use native `toRotVec(QUAT_ASSUME_UNIT)`. Below `CV_QUAT_EPS` vector norm, use native `log(QUAT_ASSUME_UNIT)`, whose first-order branch returns the exact small vector. The identity and its negation give exactly zero; small rotations keep their magnitude |
| `createFromRvec()` returns the exact identity below `CV_QUAT_EPS` (1e-6), **discarding real rotations** (`native_createfromrvec_1e-7_x = 0`) | For a nonzero magnitude below `CV_QUAT_EPS`, use native `Quat(0, v/2).exp()` (the same rotation, first order preserved). The zero vector still gives the exact identity |
| `createFromRotMat()` returns the `w ≤ 0` representative on its positive-trace branch (**identity matrix → (-1,0,0,0)**) | Publish `-q` when `w < 0`: the same rotation, conventional sign |
| `Quat<T>::slerp` on **4.5.1–4.7** converts through `Quatd`, so **`Quatf::slerp` does not compile** (verified against Debian 12 OpenCV 4.6.0), and it returns **NaN for exactly antipodal input** (same probe: `antipodal=-nan`). Its `directChange` option **negates the start** | Evaluated with `cv::Quatd::slerp(…, QUAT_ASSUME_NOT_UNIT, false)` for both precisions, after replacing `Finish` with `-Finish` when the native dot product is negative. `Start` keeps its sign; antipodal endpoints are the same rotation and the slerp is constant |
| `nlerp` negates the **start** for a negative dot product (`native_nlerp_negative_dot_t0_w = -1`) | Negate `Finish` instead, then call native `nlerp` |

Resulting semantics, documented on `Slerp`/`Nlerp`: shortest arc; `T = 0`
gives `Normalize (Start)`; `T = 1` gives `Normalize (Finish)` or its negation
(the same rotation). These are identical across 4.6–5.1. Evaluating Float32
slerp and rotation-vector conversion in double changes only rounding (results
are cast back to float); it is not a separate implementation.

## Validation-boundary review (`cpp/opencv_core_shim.cpp` changed)

New shim guards:

| Guard | Classification |
| --- | --- |
| `out == nullptr`, any operand pointer null | ABI / memory safety |
| `*out = Out{}` before work; publish only after success | Output initialization and failure atomicity |
| `#if` header availability → `OPENCV_CORE_ERROR_OPENCV` | Build/version guard, not semantic policy |
| `try`/`catch (...)` → `translate_current_exception` | Exception containment |

Public semantic policy lives only in `OpenCV.Core.Quaternions`: finite
components, angles and parameters; `T ∈ 0 .. 1`; Same_Rotation tolerance in
`0 .. 1`; and rotation-matrix orthonormality and positive determinant (native
`createFromRotMat` silently accepts any 3 × 3). Zero or near-zero norms and
axes are left to native `cv::Quat`, which throws `cv::Exception`, translated
as usual. The `w < 0` / negative-dot selections above are native-result
corrections, not input validation.

**No public semantic validation is duplicated in the C++ shim.**

## C ABI

35 new `opencv_core_*` exports: `opencv_core_quaternion_available` plus 17
operations × {`float32`, `float64`}. The 626 existing exports are retained
unchanged (626 → 661, none removed; compared with `nm` against `origin/main`). They use two plain value structs per
precision (`opencv_core_float{32,64}_quaternion`,
`opencv_core_float{32,64}_matx33`) and the existing `…_vec3` structs. There is
no new handle or ownership. Existing exports, status codes and types are
unchanged. Thin-layer record sizes are checked with `Compile_Time_Error`.
The quaternion block is appended after every existing shim definition, so all
recorded Core API audit anchors keep their coordinates. The coverage JSON is
neither relinked nor edited.

## Toolchain and link compatibility

`opencv2/core/quaternion.hpp` includes `<iostream>`. Under GNAT's newer
`g++` 16.1, that adds a `GLIBCXX_3.4.32` (`std::ios_base_library_init`)
requirement, but Debian 12's `libstdc++` provides only up to 3.4.30. As a
result, the 4.6 test executable failed to start. Unchanged main passes
2,066/2,066 on the same image.

The resolution is a supported toolchain selection, not a header workaround:

- **Compiler selection.** On Linux, `scripts/configure_opencv.sh` compiles
  the shim with the platform `g++` found outside `gnat_native`. This matches
  the distribution's OpenCV and `libstdc++`, mirroring the existing
  macOS/Windows policy and `build_module_bridge_probe.sh`.
  `OPENCV_CORE_CXX` names a specific driver explicitly. If no external `g++`
  exists, a warning is printed and GNAT `g++` is used as before.
- **Resulting symbol versions.** Debian 12 / 4.6 objects need at most
  `GLIBCXX_3.4.29`. Debian 13 lanes use their own `g++` 14 (3.4.32,
  satisfied by the system runtime).
- **`-lm`.** The shim archive now calls `libm` directly (`exp`, `log`,
  `acos`, … from inline `cv::Quat`), which binds `exp@GLIBC_2.29` on
  glibc ≥ 2.29. GNAT `gcc` therefore needs libm named explicitly, so
  `opencv_core_shim.gpr` adds `-lm` to its GNU Static_PIC `Linker_Options`.
  The standalone `tests/layout/layout_controls.gpr` adds it to its own
  explicit link line. Without it, consumers fail with "DSO missing from
  command line".

There is no `LD_LIBRARY_PATH` change, no bundled `libstdc++`, no upstream
header change, and quaternion support is not disabled on 4.6.

## Qualification

### AUnit — `Quaternion_Tests` (17 registered cases)

Every case carries a prose comment stating the property it protects, and
covers both precisions:

capability query vs linked version · unavailable behavior (all operations
raise on 4.1) · identity, arithmetic and normalization · 90° about X/Y/Z ·
Hamilton order and noncommuting composition (worked example) · inverse and
conjugate · matrix conversions (column-vector layout, W ≥ 0 identity) ·
matrix orthogonality and determinant · rotation-vector conversions (angle
range 0..π) · q / −q equivalence · exact identity rotation vector ·
near-identity rotations (1e-3 … 1e-10 rad) · slerp/nlerp endpoints and
intermediates (45°, 22.5°) · shortest path and start sign · antipodal and
nearly antipodal interpolation · zero magnitude · invalid inputs (NaN/∞, T
outside 0..1, tolerance, scaled/reflected/sheared/NaN matrices, overflow).

On 4.1 the feature tests return without assertions, and
`Unavailable_Behavior` asserts the `OpenCV_Error` contract instead.

### Native probes

- `tests/probes/quaternion_native_probe.cpp` uses installed OpenCV only. It
  asserts the native contract the binding relies on against independent hand
  values, and records the native defects above. Per-release reports:
  [4.1.0](quaternion-qualification/native-probe-4.1.0-linux-x86_64.txt),
  [4.6.0](quaternion-qualification/native-probe-4.6.0-linux-x86_64.txt),
  [4.10.0](quaternion-qualification/native-probe-4.10.0-linux-x86_64.txt),
  [5.0.0](quaternion-qualification/native-probe-5.0.0-linux-x86_64.txt),
  [5.1.0](quaternion-qualification/native-probe-5.1.0-linux-x86_64.txt).
  The 4.6.0 report records the native antipodal slerp NaN; 4.10–5.1 do not.
- `tests/probes/quaternion_shim_probe.cpp` uses the production shim through
  the C ABI. It covers null rejection and output zeroing, bit parity with
  native `operator*`, `inv`, `toRotMat3x3` and matrix-vector products,
  exception translation, every correction, and the unavailable path on 4.1.
  It runs natively and under ASan/UBSan (with LeakSanitizer on Linux).
- `scripts/run_quaternion_probes.sh` runs both; the five-lane Linux
  compatibility workflow invokes it.

### Local results (Linux x86-64, CI container images built from `containers/`)

| Gate | 4.1.0 | 4.6.0 | 4.10.0 | 5.0.0 | 5.1.0 |
| --- | --- | --- | --- | --- | --- |
| AUnit (`OPENCV_CORE_CI=1`) | 2,083/2,083 | 2,083/2,083 | 2,083/2,083 | 2,083/2,083 | 2,083/2,083 |
| Shim driver / max GLIBCXX of test binary | `/usr/bin/g++` / 3.4.29 | `/usr/bin/g++` / 3.4.29 | `/usr/bin/g++` / 3.4.32 | `/usr/bin/g++` / 3.4.32 | `/usr/bin/g++` / 3.4.32 |
| Native quaternion probe | unavailable recorded | pass | pass | pass | pass |
| Actual-shim probe, native + ASan/UBSan | 7/7 (unavailable) | 35/35 | 35/35 | 35/35 | 35/35 |
| Layout controls, GPR probe examples, installed/relocated consumer (after `-lm`) | pass | pass | pass | pass | pass |

On 4.6.0 (Debian 12), the following also pass: the independent Alire
consumer (`qualify_alire_consumer.sh`) and installed/relocated consumers
whose binaries need at most `GLIBCXX_3.4.29`. Unchanged main passes
2,066/2,066 on the 4.6 image, so the 17 new cases account for the 2,083
total. The host build (Debian 13, OpenCV 4.10.0) passes the API audit
(`audit_core_api.py --allow-incomplete`), `check_core_portable_scope.py` and
`tests/coverage` (101 tests). The shim exports 661 `opencv_core_*` symbols:
the 626 on `origin/main` plus the 35 new ones, none removed.

**Evidence provenance.** The lane trees were compared with the checkpoint
using `cmp`. Their production C++, the C header, the thin layer, the
quaternion body, the AUnit tests and `configure_opencv.sh` are
byte-identical. The checkpoint differs from the AUnit/probe lane trees only
in the following ways:

- **Specifications:** a removed blank line before `package` in the two new
  specifications. This is documentation association only; it took the
  GNATdoc warning count from 1 to 0.
- **Shim probe:** a test-only `#if` around the helpers in the shim probe.
  Before that, the 4.1 build failed with an unused-function error; the 4.1
  probe was rerun with it.
- **Linker options:** `-lm` in the two GPR files. The layout, probe-example,
  installed, relocated and Alire consumer runs used the final GPR bytes.

AUnit and the quaternion probes were rerun on the final tree on the host
(OpenCV 4.10.0): 2,083/2,083 and 35/35. The native report is byte-identical
to the recorded 4.10.0 report.

### Not performed / blocked

- **API documentation: blocked.** See
  [the enhancer v0.1.10 blocker](quaternion-qualification/enhancer-0.1.10-blocker.md).
  GNATdoc itself documents both packages with zero warnings. Requalifying the
  publication waits for an upstream enhancer release.
- **Hosted CI:** not run. No pull request has been opened while the
  documentation is blocked.
- **Platform lanes:** macOS (pinned and rolling Homebrew, MacPorts), Windows
  MSYS2, Ubuntu ARM64 and the AArch64 cross lanes were not run locally.
  They run in hosted CI once a pull request exists.
- **GNATprove:** not run. The new package is a foreign-call wrapper that
  does not use SPARK.
