# CORE-QUAT-001-R1 — quaternion numerical range

**Status: LOCAL_QUALIFIED_DOCS_BLOCKED.** Not pushed; no pull request.

Corrects a defect in [CORE-QUAT-001](core-quat-001.md). That record and its
evidence are unchanged.

## Identities

| Item | Commit | Tree |
| --- | --- | --- |
| Baseline (unmodified) | `9bfd4e237ed8d6adbb74383ace74a0d9af005bfa` | `39134a35868590b18f0b925c56c6e2b348151a55` |
| Qualified candidate | `dbedcaea27ea25b9a0326e926d0b0c3f9ee26824` | `e475c1e785c005084313dcf173d81bbdf4b83baa` |

The commit holding this record adds only this file and the native probe
reports.

## Defect

`cv::Quat` forms plain sums of squares. Reproduced through the public API on
the unchanged baseline with OpenCV 4.10.0. `(h, 0, 0, h)` is a quarter turn
about Z; h is 1e30 in Float32 and 1e200 in Float64.

| Operation (precision reproduced) | Baseline | Corrected |
| --- | --- | --- |
| `Normalize` (both) | zero quaternion | unit quarter turn |
| `To_Rotation_Matrix` (both) | identity | quarter turn |
| `Rotate` X (both) | X | Y |
| `Inverse` (both) | zero quaternion | `(0.5/h, 0, 0, -0.5/h)` |
| `To_Rotation_Vector` (Float64) | zero vector | `(0, 0, pi/2)` |
| `From_Axis_Angle`, huge axis (Float32) | `(0.707, 0, 0, 0)` | unit quarter turn |
| `Slerp` (Float64), `Nlerp` (Float32) to identity | identity | 45 degrees |
| `Norm` (Float32) | `OpenCV_Error` | 1.41421e30 |
| `Norm` of `(3e-30, 4e-30, 0, 0)` (Float32) | 0 | 5e-30 |
| `From_Rotation_Vector (0, 0, 1e-30)` (Float32) | exact identity | keeps z = 5e-31 |
| `From_Rotation_Vector (0, 0, 1e30)` (Float32) | `OpenCV_Error` | unit quaternion |

Native behavior per release is recorded in
[quaternion-qualification/r1](quaternion-qualification/r1/).

## Correction

The shim multiplies operands by an exact power of two before the same native
`cv::Quat` operation. Native code still does all the quaternion mathematics.

- Direction-only operations scale down when the largest magnitude is 2 or
  more. They never scale up, so the native `1.0E-6` rejections are unchanged.
- `Norm` scales both ways and restores the magnitude.
- `Inverse` uses `inv(q) = 2^-k * inv(q * 2^-k)`.

There are no new magnitude limits, tolerance changes or exception handlers.

## Audit

| Operations | Finding |
| --- | --- |
| `Normalize`, `Same_Rotation`, `Inverse` | Corrected |
| `To_Rotation_Matrix`, `Rotate`, `To_Rotation_Vector` | Corrected |
| `Slerp`, `Nlerp` | Corrected; each endpoint is scaled independently |
| `Norm` | Corrected for overflow and underflow |
| `From_Axis_Angle`, `From_Rotation_Vector` | Corrected |
| `From_Rotation_Matrix` | No change: Ada admits only orthonormal matrices |
| `+`, `-`, `*`, `Compose`, `Dot` | No change: overflow gives a non-finite result, which raises |
| `Conjugate`, negation | No norm involved |

## Numerical limitations

- `+`, `-`, `*`, `Compose` and `Dot` raise when an intermediate term
  overflows, even if the exact result is representable. Tiny terms can
  underflow.
- The matrix-vector product inside `Rotate` can overflow only for a vector
  longer than the largest finite value.
- A very large rotation angle yields a unit quaternion, but the spacing of
  input values exceeds one turn (beyond about `2^26` in Float32 and `2^55` in
  Float64), so the rotation carries no information.
- Subnormal results have reduced precision.
- `Normalize` still rejects a norm below `1.0E-6`, and `Inverse` a squared
  norm below `1.0E-6`.

## Validation-boundary review

The new `std::isfinite` and nonzero tests only choose a numerical path.
Unrepresentable results reach the existing Ada finite-result check.

**No public semantic validation is duplicated in the C++ shim.**

## Public API and ABI

No declaration, record layout, C header or thin-layer file changed; only
specification comments. All five lanes export the same 661 `opencv_core_*`
symbols as the baseline shim: none missing, none added.

## Qualification of `dbedcae`

### Regressions

`Quaternion_Range_Tests` adds 14 cases (2,097 total). With only the tests
copied onto the unchanged baseline, 2,087 pass and 10 fail. A second run with
the precision order swapped shows the failures in Float64 as well as Float32.
The shim probe also fails on the baseline at `huge normalize`.

The four cases that pass on the baseline (zero, non-finite, unrepresentable,
availability) guard behavior that was already correct.

### Lanes

| Gate | 4.1.0 | 4.6.0 | 4.10.0 | 5.0.0 | 5.1.0 |
| --- | --- | --- | --- | --- | --- |
| AUnit (`OPENCV_CORE_CI=1`) | 2,097/2,097 | 2,097/2,097 | 2,097/2,097 | 2,097/2,097 | 2,097/2,097 |
| Quaternion shim probe, native and ASan/UBSan | 7 (unavailable) | 65 | 65 | 65 | 65 |
| Other native and sanitized probes, controls | pass | pass | pass | pass | pass |
| Layout and all-family controls | pass | pass | pass | pass | pass |
| Installed and relocated consumer | pass | pass | pass | pass | pass |
| Alire consumer | not runnable | pass | not runnable | not runnable | not runnable |
| Max `GLIBCXX` of the test binary | 3.4.29 | 3.4.29 | 3.4.32 | 3.4.32 | 3.4.32 |

**Alire consumer.** In the source-built 4.1, 5.0 and 5.1 images Alire cannot
resolve the `opencv` system crate. In the 4.10 image the consumer printed
`PASS core consumer`, but the isolation verifier needs `python3`. The same step
on `9bfd4e2` fails the same way in all four images.

**Harness correction.** The lanes' own ABI step reported a failure because the
baseline list and the lane list were sorted under different locales. The ABI
statement above uses a `LC_ALL=C` comparison of the lists each lane recorded.

### Other gates

| Gate | Result |
| --- | --- |
| GNAT 12.2.0 production, AUnit 2,097, boundaries, installed consumers | pass |
| GNAT 12 source-unit controls, native and AArch64 (compile only) | 8/8 each |
| Debian 12 checkout-free, Alire-free consumer | pass |
| Host 4.10: AUnit, installed/relocated, root-value, relocatable, Alire with checkout withdrawn | pass |
| `clang++ -fsyntax-only` of shim and quaternion probes | pass |
| Core API audit (`--allow-incomplete`), portable scope | pass |
| `tests/coverage` | 101 tests, 1 skipped |
| Cross-configuration, cross-install, module-bridge, AdaCore 25 synthetic | 45, 11, 3, 7 pass |
| External shim install | 3/3 |

### Documentation

GNATdoc 26.0.0: **0 warnings**, 198 HTML files under `api`, as on the
baseline. Only one page differs from the baseline output.

`generate_docs.sh` stops at `public source inventory changed`, and the
documentation test modules give the same pass/fail results as the baseline.
The [enhancer v0.1.10 blocker](quaternion-qualification/enhancer-0.1.10-blocker.md)
still reproduces and no newer release was found. No gate, pin or script
changed.

### Reused evidence

None for the gates above; each was run for this task.

### Not performed

macOS (pinned, rolling, MacPorts), Windows MSYS2, Ubuntu ARM64 and full AArch64
cross builds; hosted CI; GNATprove (no SPARK code); GNATcov.
