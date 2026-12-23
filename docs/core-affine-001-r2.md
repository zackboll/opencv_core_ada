# CORE-AFFINE-001-R2 — stream invariants and exact singularity

**Status: LOCAL_QUALIFIED_DOCS_BLOCKED.** Not pushed; no pull request.

Corrective successor of [CORE-AFFINE-001-R1](core-affine-001-r1.md). Earlier
records, commits and logs are unchanged.

## Identities

| Item | Commit | Tree |
| --- | --- | --- |
| Base (R1 record) | `a0d669386b348fe75b2dfb24ad6d73d85ead4f42` | `6f7e0a8d67839fac235381f24be61c1710061d5a` |
| **Qualified candidate** | `e0e780e0f4b4371f52723ef5892ebc8cbbcfc5f8` | `6e38b7730cb45ab51fb9b24b76b1a3346c6c363b` |

The commit holding this record adds only files under `docs/`.

## Stream input

The predefined stream attributes bypassed the invariant of both private types.
On the base, `'Read`, `'Input`, a record-component read and a derived-type read
each accepted row 3 = 7.

`Float32_Affine3` and `Float64_Affine3` now have their own `'Read` and `'Write`;
the predefined `'Input` and `'Output` call them.

- The representation is unchanged: 16 elements, row by row, with no header, tag
  or precision marker.
- `Data_Error` is raised for NaN, infinity or a row 3 other than
  `(0, 0, 0, 1)`, after all 16 elements have been consumed. The checks are the
  ones `From_Matrix` applies.
- `End_Error` is raised for truncated input.
- A failed `'Read` leaves its target unchanged. In a composite or container
  read, the parts read before the failure are kept.
- Native and XDR (`-xdr`) stream modes both round-trip and reject infinity.

Elements are read as unsigned integers of the same size. Reading them as
floating-point values raised `Constraint_Error` under `-gnatVa`, before the
value could be rejected.

Copies of the object representation are still not validated: unchecked
conversions, address overlays, `Ada.Sequential_IO`, `Ada.Direct_IO` and
`System.Storage_IO`. The specification says so. `Sequential_IO` was
demonstrated.

There is no precision marker, so reading data of the other precision is not
guaranteed to be detected. The tested case, the identity, raises in both
directions.

## Singularity

`Inverse` now decides exact singularity first, at every tolerance. The new SPARK
unit `OpenCV.Internal.Exact_Arithmetic` evaluates the 3 x 3 determinant of the
stored elements without rounding. With `Tolerance => 0.0` nothing else is
tested in Ada.

| Measurement | Base | Candidate |
| --- | --- | --- |
| Exactly singular accepted at 0.0, Float32 | 1,617 of 2,009 | 0 |
| Exactly singular accepted at 0.0, Float64 | 1,290 of 2,009 | 0 |
| `diag (2^K, 1, 1)` at 0.0, K = 540, 600, 900 | rejected | accepted |
| The same at `1.0E-300` | rejected | rejected |

The default tolerances and the native LU pivot floor are unchanged.

## Regressions against the base

The candidate's tests were run over the unchanged base library sources. Eight of
2,128 fail: the exactly singular and extreme invertible inverse tests, and the
stream invalid-last-row, non-finite, truncated, malformed, composite-read and
precision-mismatch tests. The other three new tests (stream representation,
stream round trips and near-singular inverse) pass there, as they describe
behavior that did not change.

## Qualification of `e0e780e`

| Gate | 4.1.0 | 4.6.0 | 4.10.0 | 5.0.0 | 5.1.0 |
| --- | --- | --- | --- | --- | --- |
| AUnit (`OPENCV_CORE_CI=1`) | 2,128/2,128 | 2,128/2,128 | 2,128/2,128 | 2,128/2,128 | 2,128/2,128 |
| ABI: 688 exports, none missing or added | pass | pass | pass | pass | pass |
| Affine shim probe, native and ASan/UBSan | 65 | 65 | 65 | 65 | 65 |
| Affine native probe report identical to R1 | yes | yes | yes | yes | yes |
| Quaternion shim probe, native and ASan/UBSan | 7 (unavailable) | 65 | 65 | 65 | 65 |
| Other probes, layout and all-family controls | pass | pass | pass | pass | pass |
| Installed and relocated consumer | pass | pass | pass | pass | pass |
| Alire consumer | **fail** | pass | **fail** | **fail** | **fail** |
| Max `GLIBCXX` of the test binary | 3.4.29 | 3.4.29 | 3.4.32 | 3.4.32 | 3.4.32 |
| Whole library and tests under `-gnatVa` | 2,118/2,128 | 2,118/2,128 | 2,118/2,128 | 2,118/2,128 | 2,118/2,128 |

The four lanes with an Alire failure exit nonzero. The error lines match R1's:

- 4.1, 5.0 and 5.1: the source-built images have no resolvable `opencv` crate,
  so the consumer does not compile.
- 4.10: the consumer builds and runs, then the isolation check cannot run
  because the image has no `python3`.

These are not passes. The independent Alire consumer passes in the 4.6 lane and
on the 4.10 host.

### `-gnatVa` is not fully passing

The base has 2,107/2,117 under the same switch. In every lane the 10 errors have
the same test names as the base's, and none is an affine test:

- Magnitude Phase special classifications
- Polar special classifications
- Mat Float16 Minimum and Maximum special C3
- N-D extrema native floating specials
- Sparse non-finite extrema
- Sparse one-sided extrema boundaries
- UMat Float16 min max special values
- UMat sqrt special values
- Compat 5.1 Abs_Diff values unchanged
- Compat 5.1 UMat Sqrt negative CPU route

They predate this change and were not corrected here.

### Other gates

| Gate | Result |
| --- | --- |
| GNAT 12 production, AUnit 2,128, boundaries, installed consumers | pass |
| GNAT 12 source-unit controls, native and AArch64 (compile only) | 8/8 each |
| Debian 12 checkout-free, Alire-free consumer | pass |
| Host 4.10: AUnit, installed/relocated, root-value, relocatable, Alire with checkout withdrawn | pass |
| `clang++ -fsyntax-only` of shim and affine probes | pass |
| Core API audit (`--allow-incomplete`), portable scope | pass |
| `tests/coverage` | 101 tests, 1 skipped |
| Cross-configuration, cross-install, module-bridge, AdaCore 25 synthetic | 66 pass |
| External shim install | 3/3 |
| ABI comparison script tests | 4/4 |
| GNATprove, `Exact_Arithmetic`, level 2 | 46 checks, none unproved |
| Rational-arithmetic oracle for `Is_Singular` | 200,000 cases, 0 disagreements |
| GNATformat check of changed Ada sources | pass |

GNATprove establishes data dependencies, run-time checks and termination for
that unit only. It does not prove that the determinant test is correct; the
oracle and AUnit cover that by testing. The affine package is not in SPARK.

A preliminary GNAT 12 run on the uncommitted tree failed in the installed
consumer, on a declare block since corrected. Its log is kept.

**Reused evidence:** the base measurements were taken on the unchanged base. The
affine native probe reports equal R1's, so no new copies are stored.

**Not performed:** macOS, Windows MSYS2, Ubuntu ARM64 and full AArch64 cross
builds; hosted CI; GNATcov.

## ABI comparison

The CORE-QUAT-001-R1 lanes reported baseline exports as missing when they were
not: the recorded list and the lane list had been sorted under different
locales. Those logs are kept unmodified in
`../core-quat-001-r1-evidence/lanes/*/abi-exports.log`.
`scripts/compare_abi_exports.sh` now sorts both lists itself. The baseline is
[`abi-exports-a0d6693.txt`](affine-qualification/r2/abi-exports-a0d6693.txt).
In each lane, the shim built from the base exports the same list as the one
built from the candidate.

## Unresolved limitations

- Native LU can reject an invertible value whose pivot is lost to cancellation,
  and still rejects a uniformly tiny scale.
- With `Tolerance => 0.0` a badly conditioned value can give a result with no
  correct digits.
- With a positive tolerance, a Float64 singular value ratio below about
  `1.0E-150` may be computed as zero and rejected.
- Representation copies bypass validation, as listed above.
- GCC 16.1 crashed on a base reproducer that combined several stream paths. The
  separate reproducers run on the candidate did not trigger it.
- The other numerical limitations recorded in R1 are unchanged.

## Validation-boundary review

`cpp/` is unchanged from the base, so the shim gains no validation.
**No public semantic validation is duplicated in the C++ shim.**

## Documentation

Native GNATdoc 26.0.0: **0 warnings**, 201 HTML files under `api`, and a second
generation was byte-identical. R2 adds no public specification.

### Enhancer qualification inputs

The specification changed, so R1's
[`enhancer_inputs.py`](affine-qualification/r1/enhancer_inputs.py) was rerun on
`e0e780e` to produce a new
[proposed record](affine-qualification/r2/proposed-generic-qualification.json).
It is an input for upstream only; no Core gate reads it.

Released v0.1.10 discovers all 28 instances and renders 25. It rejects
`Float32_Matx4x4`, `Float64_Matx3x3` and `Float64_Matx4x4` with `unsupported
matrix conversion relationship`, as for R1.

The sources, native output, log and record are in
`../core-affine-001-r2-evidence/publication-inputs/` (613 files; `SHA256SUMS`
digest
`8869b71033d1502779137ecac8a40089374be7cb5da0f6a0a72f0e1de6a8a9da`).

### Deferred publication gates

`generate_docs.sh` exits 1 at `public source inventory changed`. The enhancer,
examples, verified-examples, source-view, guides and navigation test modules do
not pass; their counts match R1's. Browser, historical-comparison and
publication-accounting gates were not run, because no site can be generated. No
gate, pin or documentation script changed.

Publication needs an upstream release that accepts matrix instances without a
conversion package, then a Core requalification.

## Evidence

Outside the repository, in `../core-affine-001-r2-evidence/`:

| Path | Contents |
| --- | --- |
| `qualify/` | gate scripts and their status files |
| `lanes/` | five lanes, GNAT 12, Debian 12 and host logs |
| `logs/` | base measurements, reproducer results, other gate logs |
| `docs/` | generation and documentation test logs |
| `repro/` | reproducers and the oracle |
