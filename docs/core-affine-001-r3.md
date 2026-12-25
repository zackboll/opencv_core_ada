# CORE-AFFINE-001-R3 — generic, dimension-aware affine transformations

**Status: LOCAL_QUALIFIED_DOCS_BLOCKED.** Delivered to draft PR #109.
"Locally qualified" refers to the gates below. The failures listed under
[Failures that remain](#failures-that-remain) are not passes.

Adds `OpenCV.Core.Generic_Affine_Transforms` on top of
[CORE-QUAT-001-R2](core-quat-001-r2.md). See the
[guide](dimensional-affine.md). Earlier records are unchanged.

> **Later:** the quaternion defect reported below is corrected. See the
> [reconciliation with CORE-QUAT-001-R3](core-affine-001-r3-reconciliation.md).
> The proposed two-line patch recorded here was not sufficient and was not
> applied.

## Identities

| Item | Commit | Tree |
| --- | --- | --- |
| Affine base (R2 record) | `5d0d2b08e66aec93b4f93b94f71277ab9a75d3a7` | `721655c36a58ff8b0803c689620907ccc8928b08` |
| Quaternion R2 (PR #108) | `b232fc7bd7926caa8e0909ba5723520dec291a9e` | `f60ef90f38647eb62bee92d295b999fdea2d39e8` |
| Merge of the two | `244b01ecd7208e65daf549a5e5b3807f442c02c2` | `438b13905486a897c1870187615905e39c294a6d` |
| **Qualified candidate** | `a7fe08b968158175a3ad054e15120fa0e8f5a3f7` | `d846831bfdb2732428cc24a348876a889b5782e8` |
| Formatting follow-up | `da22fff8aed48c07c18b04d8e68535fa49e50113` | `7ac06fdf58ef9b1d4670b584801a93607dc9ddf6` |

`da22fff` only re-wraps one instantiation in each of the two consumer programs
(identical with blanks and newlines removed). The installed, relocated and
Alire consumers were rerun on it on the host, and pass. All other results are
from `a7fe08b`. The commit holding this record adds only files under `docs/`.

The merge conflicts, in `CHANGELOG.md` and the two consumer programs, were
resolved by keeping both sides.

## Scope

- One new public specification. Linear-part operations use the existing
  native-backed APIs; translation arithmetic is in Ada.
- Nested `Free_Vectors` maps a quantity without translating it. Nested
  `Homogeneous` converts to and from a 4 x 4 matrix with a stated unit.
- `cpp/`, `src/internal/` and the 688 C ABI exports are unchanged from R2.
  **No public semantic validation is duplicated in the C++ shim.**

## Dimensionality guarantees

The compile controls hold 31 rejected and 3 accepted programs, checked on
GNAT 12.2 (native and AArch64) and GNAT 16.1. A rejected program must fail
with its intended diagnostic and no error elsewhere. They reject, among
others: a translation unit of the wrong or no dimension, a time as a point or
translation, a position where a velocity is expected and the reverse, a
dimensioned `Real_Type` or homogeneous matrix, mismatched matrix, vector or
quaternion instances, and wrong matrix shapes.

GNAT dimension checking does not cover everything. The gaps are listed in the
[guide](dimensional-affine.md#limits-of-dimension-checking); one of them
(array conversion) is an accepted control.

## Qualification of `a7fe08b`

Linux x86-64, GNAT 16.1.0 and GPRbuild 26.0.1 unless stated.

| Gate | 4.1.0 | 4.6.0 | 4.10.0 | 5.0.0 | 5.1.0 |
| --- | --- | --- | --- | --- | --- |
| C++ driver | g++ 12.2 | g++ 12.2 | g++ 14.2 | g++ 14.2 | g++ 14.2 |
| AUnit (`OPENCV_CORE_CI=1`) | 2,158/2,158 | 2,158/2,158 | 2,158/2,158 | 2,158/2,158 | 2,158/2,158 |
| ABI: 688 exports, none missing or added | pass | pass | pass | pass | pass |
| Affine shim probe, native and ASan/UBSan | 65 | 65 | 65 | 65 | 65 |
| Quaternion shim probe, native and ASan/UBSan | 7 (unavailable) | 65 | 65 | 65 | 65 |
| Dimensioned affine example | pass | pass | pass | pass | pass |
| Other probes, layout, all-family, installed consumer | pass | pass | pass | pass | pass |
| Independent Alire consumer | **fail** | pass | **fail** | **fail** | **fail** |
| Whole library and tests under `-gnatVa` | 2,148/2,158 | 2,148/2,158 | 2,148/2,158 | 2,148/2,158 | 2,148/2,158 |
| Lane exit status | 1 | 0 | 1 | 1 | 1 |

| Other gate | Result |
| --- | --- |
| Host (Debian 13, OpenCV 4.10): AUnit 2,158, installed/relocated, root-value, relocatable, Alire with checkout withdrawn | pass |
| GNAT 12.2 production: AUnit 2,158, boundaries, installed consumers | pass |
| Debian 12 checkout-free, Alire-free consumer (4.6) | pass |
| GNAT 12 controls, native and AArch64 (compile only) | 14/14 each |
| GNAT 16 affine and dimensional controls | 6/6 |
| `clang++ -fsyntax-only` of shim and affine probes | pass |
| Core API audit (`--allow-incomplete`), portable scope | pass |
| `tests/coverage` | 101 tests, 1 skipped |
| Cross-configuration family; external shim; ABI script | 66; 3/3; 4/4 pass |
| Streams, native and `-xdr` | round-trip; infinity rejected |

The AUnit runs were built with the default checks.

## Reused evidence

- **GNATprove** was not rerun. The SPARK units `Exact_Arithmetic` and
  `Safe_Arithmetic`, and `opencv.ads`, are identical to those of `e0e780e`,
  where [R2](core-affine-001-r2.md) reports 46 checks on `Exact_Arithmetic`,
  none unproved. The new package is not in SPARK.
- **Sanitizers:** not reused. The ASan/UBSan shim probes above ran in the R3
  lanes. They exercise the unchanged C ABI, not the new Ada package.

Not performed: macOS, Windows MSYS2, Ubuntu ARM64 and full AArch64 cross
builds; GNATcov; hosted CI at the time this record was committed.

## Failures that remain

### `-O2 -gnatp` (extra check, not a gate)

Building with `-gnatp` suppresses all run-time checks. It is not a documented
or CI configuration. Each tree below was built with
`alr -C tests exec -- gprbuild -P tests.gpr -cargs:Ada -O2 -gnatp`.

| Tree | Default checks | `-O2 -gnatp` |
| --- | --- | --- |
| Quaternion R2 `b232fc7` | 2,109/2,109 | 2,105/2,109 |
| Merge `244b01e` | 2,140/2,140 | 2,136/2,140 |
| Candidate `a7fe08b` | 2,158/2,158 | 2,154/2,158 |

The same four tests fail in all three, so none is an R3 regression, and no
generic affine test fails:

- `Float64 copied row validation rejects invalid input`
- `Invalid N-D view shapes are rejected before Process`
- `Generic rotation: product contracts`
- `Generic rotation: angle result limits`

The first two expect a `Constraint_Error` from a check written in the test
itself, which `-gnatp` removes. Their sources are unchanged since `6cf35d1`.

### The two generic rotation errors: a quaternion R2 defect

`Generic_Matrix_Vector_Products` and `Generic_Quaternions.Angles` promise
`Constraint_Error` when a range constraint of the caller's type excludes a
result. Under `-gnatp` they raise `OpenCV_Error`, "result is not finite".

**Root cause.** Both bodies rely on the implicit range check of an assignment
to a constrained component, then test the component with `'Valid`. `-gnatp`
removes the range check. The out-of-range value is stored, `'Valid` rejects it
because it is outside the subtype, and the finiteness branch reports it. The
call still raises, but with the wrong exception and a misleading message.

[`range_suppressed_repro.adb`](affine-qualification/r3/range_suppressed_repro.adb)
uses only R2 units. On `b232fc7` it raises `Constraint_Error` twice with default
checks and with `-O2`, and `OpenCV_Error` twice with `-O2 -gnatp`.

**Proposed correction for PR #108 (not applied).**
[`pragma Unsuppress (Range_Check)`](affine-qualification/r3/proposed-unsuppress-range-check.patch)
in `Product` and in `To_Rotation_Vector`. It was tried on a scratch copy of
`b232fc7`: the reproducer raises `Constraint_Error` again, and under
`-O2 -gnatp` the suite gives 2,107/2,109, leaving only the two test-side
failures above. It has not had the default-check suite or the lanes, so it
needs its own qualification.

The affine package also tests results with `'Valid`, but the defect does not
reach it through element ranges: its quaternion formal rejects a
range-constrained `Real_Type`, and its vector formals must statically match
`Real_Type`.

### Independent Alire consumer on 4.1, 4.10, 5.0 and 5.1

The merge `244b01e` fails in the same four images. On 4.1, 5.0 and 5.1 Alire
cannot resolve `opencv`; the missing-file errors differ only by the added
`opencv-core-generic_affine_transforms.ads`. On 4.10 the image lacks `python3`
for the isolation check. The consumer passes on 4.6 and on the host.

### `-gnatVa`

Each lane has 10 errors, with the same test names as its `-gnatVa` baseline run
(2,130/2,140). None is an affine test. [R2](core-affine-001-r2.md) lists them.

### Script tests and formatting

- Script tests: 371 run, 93 errors, 38 skipped on both `244b01e` and `a7fe08b`,
  with identical failure lists.
- GNATformat still wants to join one declaration in
  `installed_mat_consumer.adb` that quaternion R2 wrote; the merge has the same
  finding.

## Unresolved limitations

- `Inverse` does not rescale extreme translations; overflow raises
  `OpenCV_Error`.
- A displacement has the same type as a position.
- GNAT does not dimension-check array conversions.
- Stream data carries no unit or precision marker.
- Homogeneous round trips are exact only when the unit scaling is exact.
- GNAT 12 needed `* (-1.0)` in place of unary minus, and a default translation
  converted from a plain number array.

## Documentation

Native GNATdoc: **0 warnings**, 208 pages, and a second generation was
identical. Publication does not pass, for two separate reasons. No gate, pin or
documentation script was changed.

**Local tooling.** `generate_docs.sh` exits 1 with
`public source inventory changed`: `stage_gnatdoc_sources.py` expects 195
specifications. Core's source index also leaves 41 of 1,450 sections unmatched
(9 formal package, 16 nested package page, 16 operator function).

**Upstream enhancer.** Released ada-gnatdoc-enhancer v0.1.10 rejects
`Generic_Affine_Transforms` with `unsupported complete generic
instantiation/context`.

The documentation workflow runs only for pull requests targeting `main`, so it
does not run on PR #109. Its absence is not a pass.

## Evidence

Raw logs are held locally in `../core-affine-001-r3-evidence/`, outside the
repository. The `-O2 -gnatp` runs of the merge and candidate are
`logs/tests-O2-gnatp*.log`; their build logs, the R2 runs, exit statuses and
digests are in `logs/opt/`. An interrupted build first left six R2 units
without `-gnatp`. That run is kept, but the R2 figure above is from
`r2-b232fc7-tests-O2-gnatp-complete.log`, after a full switch-aware rebuild in
which only the binder-generated unit lacks `-gnatp`, as for the other two
trees.
