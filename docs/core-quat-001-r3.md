# CORE-QUAT-001-R3 — range contracts with suppressed checks

**Status: LOCAL_QUALIFIED_DOCS_BLOCKED.** Delivered to draft PR #108.
"Locally qualified" refers to the gates below. The failures listed under
[Failures that remain](#failures-that-remain) are not passes.

Corrective successor of [CORE-QUAT-001-R2](core-quat-001-r2.md). Earlier
records, commits and logs are unchanged. The defect was found by
CORE-AFFINE-001-R3.

## Identities

| Item | Commit | Tree |
| --- | --- | --- |
| Base (R2 record) | `b232fc7bd7926caa8e0909ba5723520dec291a9e` | `f60ef90f38647eb62bee92d295b999fdea2d39e8` |
| **Qualified candidate** | `81daa622a7852cbeb6331cf0866297a0ade69bde` | `ff17f8707cbe00cedb4f0bd70cc5f004d7080dc2` |
| Changelog follow-up | `1d0c5ef53680aa78951cd3809bf94bfd039bb6e5` | `e29df5c6afff864b82ffbf54ddca28120a4b2e7e` |

`1d0c5ef` changes three lines of `CHANGELOG.md` only. The commit holding this
record adds it and rewords one sentence of the guide.

## Defect

`Generic_Matrix_Vector_Products` and
`Generic_Quaternions.Angles.To_Rotation_Vector` document `Constraint_Error` for
a result outside a range constraint of the caller's type. Both relied on the
implicit range check of an assignment and then tested the stored component with
`'Valid`. Without the check (`-gnatp` or `pragma Suppress`) the out-of-range
value was stored, `'Valid` rejected it, and the caller got `OpenCV_Error`,
"result is not finite".

## Correction

Each of the two places now computes an unconstrained value, then:

1. raises `OpenCV_Error` when that value is not finite;
2. assigns it to the caller's component, with `pragma Unsuppress (Range_Check)`
   scoped to that block.

Public declarations, `cpp/` and the C ABI are unchanged. No check is
unsuppressed outside the two blocks. Dimension checking is preserved: the
intermediate constant takes the dimension of its expression.

**Why not the two-line patch proposed by CORE-AFFINE-001-R3.** It only forced
the range check, which fires before the finiteness test. A result that is not
finite then raised `Constraint_Error` for a range-constrained type, although
the specification says `OpenCV_Error`. Applied to `b232fc7` with the new tests,
it gives 2,116/2,120 with default checks: the wide-range and rotation-vector
tests fail for both precisions.

**One behavior change with default checks.** For a range-constrained type, a
result that is not finite raised `Constraint_Error` in R2. It now raises
`OpenCV_Error`, as documented. A product operand outside its subtype still
raises `OpenCV_Error`; its message now also mentions the range.

## Guarantees without run-time checks

The table is in the
[guide](dimensional-rotations.md#range-constraints-and-suppressed-checks). In
short, the documented exceptions of the two packages do not depend on the
application's check policy. Checks in application code do: with checks
suppressed, converting a value to a constrained subtype before or after a call
is not checked.

## Audit of related boundaries

| Boundary | Finding |
| --- | --- |
| Matrix-vector `Multiply`, `"*"`, `Rotate` | Affected; corrected in `Product` |
| `Rotations.Rotate` | Shares `Product`, but `Real_Type` cannot have a range constraint there |
| `Angles.To_Rotation_Vector` | Affected; corrected |
| Product operands | Tested with `'Valid`, which applies without checks; unchanged |
| `Norm`, `Dot`, `Normalize`, `Inverse`, `To_Rotation_Matrix`, other conversions from native values | `Real_Type` cannot have a range constraint |
| `From_Axis_Angle`, `From_Rotation_Vector` | Intermediates are `Angle_Type'Base`; non-finite values are rejected by the native-backed API |
| `Fraction`, `Tolerance_Value`, `One_Radian` | No range constraint relied on; validated explicitly |

## Tests

Eleven `Generic range:` tests. The Float32 and Float64 tests run each contract
twice: in instances compiled with the build's checks, and in instances declared
under `pragma Suppress (All_Checks)`. The second form shows the defect in an
ordinary checked build, so the CI suite covers it without a `-gnatp` job.

They cover results inside, at and outside a range; finite and non-finite
results of a constrained type; NaN and out-of-range operands; rotation vector
extraction; normalization and inversion; and dimensioned vectors with a
constrained angle subtype.

## Compiler profiles

"Before" is the library of `b232fc7` with only the new tests added. GNAT 12.2.0
ran on OpenCV 4.6.0 and GNAT 16.1.0 on OpenCV 4.10.0. Both gave the same counts
and the same failing test names.

| Profile (`-cargs:Ada`) | Before | `81daa62` |
| --- | --- | --- |
| Project switches | 2,113/2,120 | 2,120/2,120 |
| `-O2` | 2,113/2,120 | 2,120/2,120 |
| `-O2 -gnatp` | 2,109/2,120 | 2,118/2,120 |
| `-gnatVa` | 2,103/2,120 | 2,110/2,120 |

The project switches differ: the GNAT 12 build uses `-O0` with default checks,
and the GNAT 16 test crate already compiles its own units with `-gnatVa`.

Before the correction, `-O2 -gnatp` fails the two original tests
(`Generic rotation: product contracts` and `angle result limits`), seven new
tests and the two test-side cases below.

### The two test-side cases

`Float64 copied row validation rejects invalid input` and
`Invalid N-D view shapes are rejected before Process` assert a
`Constraint_Error` from a conversion written in the test unit. `-gnatp` removes
that check, so the assertion does not apply there. They are unchanged, apart
from a comment saying so, and pass with checks. They are the only `-O2 -gnatp`
failures left.

## Qualification of `81daa62`

Linux x86-64, GNAT 16.1.0 and GPRbuild 26.0.1 unless stated.

| Gate | 4.1.0 | 4.6.0 | 4.10.0 | 5.0.0 | 5.1.0 |
| --- | --- | --- | --- | --- | --- |
| C++ driver | g++ 12.2 | g++ 12.2 | g++ 14.2 | g++ 14.2 | g++ 14.2 |
| AUnit (`OPENCV_CORE_CI=1`) | 2,120/2,120 | 2,120/2,120 | 2,120/2,120 | 2,120/2,120 | 2,120/2,120 |
| ABI: 661 exports, none missing or added | pass | pass | pass | pass | pass |
| Quaternion shim probe, native and ASan/UBSan | 7 (unavailable) | 65 | 65 | 65 | 65 |
| Dimensional example | pass | pass | pass | pass | pass |
| Other probes, layout, all-family, installed consumer | pass | pass | pass | pass | pass |
| Independent Alire consumer | **fail** | pass | **fail** | **fail** | **fail** |
| `-O2 -gnatp` | 2,118/2,120 | 2,118/2,120 | 2,118/2,120 | 2,118/2,120 | 2,118/2,120 |
| Whole library and tests under `-gnatVa` | 2,110/2,120 | 2,110/2,120 | 2,110/2,120 | 2,110/2,120 | 2,110/2,120 |
| Lane exit status | 1 | 1 | 1 | 1 | 1 |

On 4.1 native quaternions are unavailable, so tests that need them return
early; the rotation vector and normalization contracts are exercised on 4.6 and
later.

| Other gate | Result |
| --- | --- |
| Host (Debian 13, OpenCV 4.10): AUnit 2,120, installed/relocated, root-value, relocatable, Alire with checkout withdrawn | pass |
| GNAT 12.2 production: AUnit 2,120, boundaries, installed consumers | pass |
| Debian 12 checkout-free, Alire-free consumer (4.6) | pass |
| GNAT 12 controls, native and AArch64 (compile only) | 12/12 each |
| GNAT 16 dimensional controls | 4/4 |
| Core API audit (`--allow-incomplete`), portable scope | pass |
| `tests/coverage` | 101 tests, 1 skipped |
| Cross-configuration family; external shim | 66; 3/3 pass |
| GNATformat check of changed Ada sources | pass |

The sanitizers cover the C ABI probes; `cpp/` is unchanged and the Ada
packages are not sanitized. GNATprove was not run: no SPARK unit changes. Not
performed: macOS, Windows MSYS2, Ubuntu ARM64 and full AArch64 cross builds;
GNATcov; hosted CI at the time this record was committed.

## Failures that remain

- **Alire consumer** on 4.1, 4.10, 5.0 and 5.1, with the same error lines as
  [R2](core-quat-001-r2.md): the source-built images cannot resolve `opencv`,
  and the 4.10 image lacks `python3`.
- **`-gnatVa`:** 10 errors, with the same test names as `b232fc7` in each lane
  (2,099/2,109). None is a generic rotation or range test.
- **`-O2 -gnatp`:** the two test-side cases above.

**Harness error.** The lane logs also show `FAIL abi-exports` and
`FAIL abi-baseline-shim`: the lane script called
`scripts/compare_abi_exports.sh`, which this branch does not have. The ABI row
above comes from a host comparison of the archives those lanes built, for the
candidate and `b232fc7`. The logs are kept unmodified.

## Documentation

GNATdoc 26.0.0: **0 warnings**, 202 pages under `api`, and a second generation
was identical. Publication does not pass. No gate, pin or documentation script
was changed.

- `generate_docs.sh` exits 1 with `public source inventory changed` (195
  specifications expected).
- Script tests: 367 run, 93 errors, 38 skipped, with the same failure list on
  unmodified `b232fc7`.
- Core's source index leaves 26 of 1,378 sections unmatched (4 formal package,
  9 nested package page, 13 operator function).
- Released ada-gnatdoc-enhancer v0.1.10 rejects both generic specifications
  with `unsupported complete generic instantiation/context`.

Publication inputs for `81daa62` are in
`../core-quat-001-r3-evidence/publication-inputs/`, archive SHA-256
`16a8062aa1b5e5ba2d08d6e6e3b2b407aa2a919697170ae53b9b519db5e914b6`.

The documentation workflow runs for pull requests targeting `main`, so it runs
on PR #108 and is expected to fail.

## Evidence

Raw logs and harness scripts are held locally in
`../core-quat-001-r3-evidence/`, outside the repository: `matrix/` (compiler
profiles, before and after), `campaign/`, `abi/` and `extra/`.
