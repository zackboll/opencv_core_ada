# CORE-AFFINE-001-R1 — reconciliation with the quaternion correction

**Status: LOCAL_QUALIFIED_DOCS_BLOCKED.** Not pushed; no pull request.

Successor of [CORE-AFFINE-001](core-affine-001.md), incorporating
[CORE-QUAT-001-R1](core-quat-001-r1.md). Earlier records and commits are
unchanged.

## Identities

| Item | Commit | Tree |
| --- | --- | --- |
| Affine checkpoint (unmodified) | `347f90ab5d4460277c4edae7d82bda344ef33718` | `762049d99e43ea6f845f4c263b1fededd1edd8db` |
| Quaternion correction and record | `6cf35d155ff07cd9ca37db9c1da5f67ea9e840b1` | `e5750aa214f10eca95d9a6b02f4150df5377d7de` |
| Merge of the two | `b24564d28ff3855f583599db43caba676f181b0d` | `219a3c8bd0230b90b8d0845040876025fc50e186` |
| **Qualified affine successor** | `4f7615222a08f169fc56991d3520a021335b0c37` | `87b60f3e6dce8b6b4dd46c1a846d6076faa31f29` |

The commit holding this record adds only documentation under `docs/`.
`b24564d` alone passes 2,109/2,109 on the host from a clean clone. Its lane run
was stopped when `4f76152` superseded it and is not counted.

## Quaternion-dependent operations

`From_Quaternion` and `Rotate_By_Quaternion` are the only dependents. Both
evaluate `Quaternions.Norm` and then `To_Rotation_Matrix`.

- A norm that is representable, with an overflowing square, now keeps its
  rotation. The checkpoint rejected it, because `Norm` then overflowed.
- An unrepresentable norm and a norm below `1.0E-6` still raise, as documented.

One checkpoint expectation in `Affine_Tests` changed for this reason.

## Default initialization and invariant

Objects declared plainly, as record components, array elements or through an
allocator are the exact identity. Every producing operation keeps finite
elements and row 3 `(0, 0, 0, 1)`, and a failed operation leaves its target
unchanged.

The private type does not protect against predefined stream attributes:
`Float32_Affine3'Read` of arbitrary data gave row 3 `(7, ..., 7)`. Unchecked
conversions bypass it too. The specification now says so. Preventing it needs
user-defined stream attributes, which is an open API decision.

## LU inverse threshold

`Inverse` applies two independent tests.

1. Ada: the smallest singular value of `L` must exceed `Tolerance` times the
   largest. This is relative to the matrix.
2. Native LU with partial pivoting rejects a pivot below a fixed **absolute**
   value: `10 * FLT_EPSILON` (about `1.19E-6`) and `100 * DBL_EPSILON` (about
   `2.22E-14`). See `LUImpl` in OpenCV 4.10.0
   `modules/core/src/matrix_decomp.cpp`.

Measured on all five releases: a uniform scale equal to the floor inverts and
the next value below is rejected. Translation does not affect either test.
A small-unit model (for example a uniform scale of `1E-7` in Float32) is
rejected although perfectly conditioned; express it in larger units. This is
the documented contract and was not changed.

### Defect found near the overflow limit

Native elimination overflows for elements near the largest finite value:

| Input | Checkpoint result | Now |
| --- | --- | --- |
| `max * (1,1,0; -1,1,0; 0,0,1)` | finite but wrong inverse | correct |
| dense linear part times `max` | rejected as non-finite | correct |
| turned linear part, translation `max` | rejected as non-finite | correct |

The shim rescales the linear part and the translation independently by exact
powers of two, only for elements within a factor of 16 of the limit. All other
inputs reach native LU unchanged.

## Test coverage of the reconciliation

`Affine_Reconciliation_Tests` adds 8 cases (2,117 total) for both precisions:
default initialization, invariant preservation, quaternion operations across
magnitudes, the pivot floor, nonuniform scale and shear, large translations,
genuinely singular matrices and inversion near the overflow limit.

Before the inverse correction only the near-overflow case failed. The other
seven confirm existing behavior.

## Unresolved numerical limitations

- The absolute LU floor rejects well-conditioned tiny scales. Near the
  overflow limit the rescaling raises it by up to a factor of 16.
- `Tolerance => 0.0` does not reliably detect rank deficiency.
- Accuracy falls roughly in proportion to the condition number.
- Composition and point transformation raise when an intermediate term
  overflows, even if the exact result is representable.
- Very small inverse elements are subnormal, with reduced precision.
- `From_Rotation_Vector` with components around `1E200` in Float64 gives a
  non-finite native result, so `OpenCV_Error` is raised. The quaternion
  counterpart returns a unit quaternion there. Neither rotation is meaningful.

## Validation-boundary review (`cpp/opencv_core_shim.cpp` changed)

The new `range_shift` tests only choose a numerical path; no input is rejected.

**No public semantic validation is duplicated in the C++ shim.**

## Public API and ABI

No declaration, record layout, C header or thin-layer file changed against the
checkpoint. All five lanes export the same 688 symbols as the checkpoint shim:
the 661 quaternion-baseline symbols plus 27.

## Qualification of `4f76152`

| Gate | 4.1.0 | 4.6.0 | 4.10.0 | 5.0.0 | 5.1.0 |
| --- | --- | --- | --- | --- | --- |
| AUnit (`OPENCV_CORE_CI=1`) | 2,117/2,117 | 2,117/2,117 | 2,117/2,117 | 2,117/2,117 | 2,117/2,117 |
| Affine shim probe, native and ASan/UBSan | 65 | 65 | 65 | 65 | 65 |
| Affine native probe | 44 | 48 | 48 | 48 | 48 |
| Quaternion shim probe, native and ASan/UBSan | 7 (unavailable) | 65 | 65 | 65 | 65 |
| Other probes, layout and all-family controls | pass | pass | pass | pass | pass |
| Installed and relocated consumer | pass | pass | pass | pass | pass |
| Alire consumer | not runnable | pass | not runnable | not runnable | not runnable |
| Max `GLIBCXX` of the test binary | 3.4.29 | 3.4.29 | 3.4.32 | 3.4.32 | 3.4.32 |

The Alire steps fail for the same two reasons as on the quaternion baseline
(see [CORE-QUAT-001-R1](core-quat-001-r1.md)): no resolvable `opencv` crate in
the source-built images, and no `python3` in the 4.10 image.

| Other gate | Result |
| --- | --- |
| GNAT 12.2.0 production, AUnit 2,117, boundaries, installed consumers | pass |
| GNAT 12 source-unit controls, native and AArch64 (compile only) | 8/8 each |
| Debian 12 checkout-free, Alire-free consumer | pass |
| Host 4.10: AUnit, installed/relocated, root-value, relocatable, Alire with checkout withdrawn | pass |
| `clang++ -fsyntax-only` of shim and affine probes | pass |
| Core API audit (`--allow-incomplete`), portable scope | pass |
| `tests/coverage` | 101 tests, 1 skipped |
| Cross-configuration, cross-install, module-bridge, AdaCore 25 synthetic | 66 pass |
| External shim install | 3/3 |

**Reused evidence:** none for the gates above.

**Not performed:** macOS, Windows MSYS2, Ubuntu ARM64 and full AArch64 cross
builds; hosted CI; GNATprove; GNATcov.

## Documentation

Native GNATdoc 26.0.0: **0 warnings**, 201 HTML files under `api`, and a
second generation was byte-identical.

### Enhancer qualification inputs

[`enhancer_inputs.py`](affine-qualification/r1/enhancer_inputs.py) builds a
[proposed record](affine-qualification/r1/proposed-generic-qualification.json)
from the real specifications and pages of `4f76152`: 28 instances, including
`Float64_Matx3x3`, `Float32_Matx4x4` and `Float64_Matx4x4`, over 200
specifications. It is an input for upstream only; no Core gate reads it.

Released v0.1.10 discovers all 28 and renders 25. It rejects the three new
matrices with `unsupported matrix conversion relationship`. None of them has a
conversion package.

The sources, native output, log and record are preserved outside the
repository in `../core-affine-001-r1-evidence/publication-inputs/` (611 files;
`SHA256SUMS` digest
`5555938bcd39602946967f3b85a3c58e09363e778f6fc2c368e20c9f4207b514`).

### Deferred publication gates

`generate_docs.sh` stops at `public source inventory changed`. The enhancer,
examples, verified-examples, source-view, guides and navigation test modules
do not pass. Browser, historical-comparison and publication-accounting gates
were not run, because no site can be generated. No gate, pin or documentation
script changed.

Publication needs an upstream release that accepts matrix instances without a
conversion package, then a Core requalification.
