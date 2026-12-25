# CORE-AFFINE-001-R3 — reconciliation with CORE-QUAT-001-R3

**Status: LOCAL_QUALIFIED_DOCS_BLOCKED.** Delivered to draft PR #109.
"Locally qualified" refers to the gates below. The failures listed under
[Failures that remain](#failures-that-remain) are not passes.

Merges [CORE-QUAT-001-R3](core-quat-001-r3.md), which corrects the defect that
[CORE-AFFINE-001-R3](core-affine-001-r3.md) reported in the quaternion branch.
That record is unchanged apart from a pointer to this one.

## Identities

| Item | Commit | Tree |
| --- | --- | --- |
| Affine base (R3 record) | `aaff5f5770c63cd29928402842ba76efa2b87f77` | `ff573fff33eff5d9c42c42609abe05da2188077c` |
| Quaternion R3 candidate plus changelog | `1d0c5ef53680aa78951cd3809bf94bfd039bb6e5` | `e29df5c6afff864b82ffbf54ddca28120a4b2e7e` |
| **Qualified merge** | `0c12202d4f902c084db7b7cdf17ce399579b2aa2` | `cd556c75c07fbc692eeefb9aff45f4d54ab83e63` |
| Quaternion R3 head (PR #108) | `6afa1156b491724912ab90a5adae4751592710ea` | `a76c6e11c84d76ac8192f32fe0293f3b64e5168d` |

The head of PR #109 also merges `6afa115` and adds this record and a section of
the affine guide. Everything after `0c12202` changes documentation only.

The merge conflicts, in `CHANGELOG.md` and `tests/src/mat_tests.adb`, were
resolved by keeping both sides. No history was rewritten.

## What changes for affine users

Nothing in `OpenCV.Core.Generic_Affine_Transforms`, `cpp/` or the 688 C ABI
exports changes. The affine package raises its exceptions from explicit tests,
and none of its element types can have a range constraint; see
[Suppressed checks](dimensional-affine.md#suppressed-checks). The correction
reaches affine programs only through the product and angle instances they
create themselves.

The dimensional guarantees of R3 are unchanged: the same 31 rejected and 3
accepted compile controls pass on GNAT 12.2 (native and AArch64) and 16.1.

## Compiler profiles

GNAT 12.2.0 on OpenCV 4.6.0 and GNAT 16.1.0 on OpenCV 4.10.0, with the same
counts.

| Profile (`-cargs:Ada`) | `0c12202` |
| --- | --- |
| Project switches | 2,169/2,169 |
| `-O2` | 2,169/2,169 |
| `-O2 -gnatp` | 2,167/2,169 |
| `-gnatVa` | 2,159/2,169 |

In R3 the `-O2 -gnatp` run had four failures. The two generic rotation errors
are gone; the two test-side cases remain.

## Qualification of `0c12202`

Linux x86-64, GNAT 16.1.0 unless stated.

| Gate | 4.1.0 | 4.6.0 | 4.10.0 | 5.0.0 | 5.1.0 |
| --- | --- | --- | --- | --- | --- |
| AUnit (`OPENCV_CORE_CI=1`) | 2,169/2,169 | 2,169/2,169 | 2,169/2,169 | 2,169/2,169 | 2,169/2,169 |
| ABI: 688 exports, none missing or added | pass | pass | pass | pass | pass |
| Affine shim probe, native and ASan/UBSan | 65 | 65 | 65 | 65 | 65 |
| Quaternion shim probe, native and ASan/UBSan | 7 (unavailable) | 65 | 65 | 65 | 65 |
| Affine, dimensional and dimensional affine examples | pass | pass | pass | pass | pass |
| Other probes, layout, all-family, installed consumer | pass | pass | pass | pass | pass |
| Independent Alire consumer | **fail** | pass | **fail** | **fail** | **fail** |
| `-O2 -gnatp` | 2,167/2,169 | 2,167/2,169 | 2,167/2,169 | 2,167/2,169 | 2,167/2,169 |
| Whole library and tests under `-gnatVa` | 2,159/2,169 | 2,159/2,169 | 2,159/2,169 | 2,159/2,169 | 2,159/2,169 |
| Lane exit status | 1 | 0 | 1 | 1 | 1 |

| Other gate | Result |
| --- | --- |
| Host (Debian 13, OpenCV 4.10): AUnit 2,169, installed/relocated, root-value, relocatable, Alire with checkout withdrawn | pass |
| GNAT 12.2 production: AUnit 2,169, boundaries, installed consumers | pass |
| Debian 12 checkout-free, Alire-free consumer (4.6) | pass |
| GNAT 12 controls, native and AArch64 (compile only) | 14/14 each |
| GNAT 16 affine and dimensional controls | 6/6 |
| Core API audit (`--allow-incomplete`), portable scope | pass |
| `tests/coverage` | 101 tests, 1 skipped |
| Cross-configuration family; external shim; ABI script | 66; 3/3; 4/4 pass |

GNATprove was not rerun: `Exact_Arithmetic`, `Safe_Arithmetic` and
`opencv.ads` are identical to those of `e0e780e`. Not performed: macOS, Windows
MSYS2, Ubuntu ARM64 and full AArch64 cross builds; GNATcov; hosted CI at the
time this record was committed.

## Failures that remain

- **Alire consumer** on 4.1, 4.10, 5.0 and 5.1, with the same error lines as in
  [R3](core-affine-001-r3.md).
- **`-gnatVa`:** 10 errors, with the same test names as `aaff5f5` in each lane
  (2,148/2,158). None is an affine, generic rotation or range test.
- **`-O2 -gnatp`:** the two test-side cases, which assert a check written in the
  test unit. See [the quaternion record](core-quat-001-r3.md#the-two-test-side-cases).

## Documentation

GNATdoc 26.0.0: **0 warnings**, 208 pages under `api`, and a second generation
was identical. Publication does not pass, as in R3, and no gate, pin or
documentation script was changed.

- `generate_docs.sh` exits 1 with `public source inventory changed`.
- Script tests: 371 run, 93 errors, 38 skipped, with the failure list recorded
  for R3.
- Core's source index leaves 41 of 1,450 sections unmatched.
- Released ada-gnatdoc-enhancer v0.1.10 rejects the three generic
  specifications with `unsupported complete generic instantiation/context`.

Publication inputs for `0c12202` are in
`../core-quat-001-r3-evidence/affine-publication-inputs/`, archive SHA-256
`8ca676b8587e535a0f18be15d63cd00e15b8da7eaf56fb4657db24a6d89e312e`.

The documentation workflow only runs for pull requests targeting `main`, so it
does not run on PR #109. Its absence is not a pass.

## Evidence

Raw logs are held locally in `../core-quat-001-r3-evidence/`, outside the
repository: `affine-campaign/`, `affine-matrix/` and `affine-extra/`.
