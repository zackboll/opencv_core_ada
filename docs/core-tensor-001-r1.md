# CORE-TENSOR-001-R1: error propagation, ownership and a fail-closed probe

Corrects the independent review of `fa2370a71515972544d9f5070a2bc398a13f150e`
(PR #113). The [original record](core-tensor-001.md) is kept as written.
Public declarations, the thin imports and the C shim are unchanged.

**Status: local qualification complete.** Every required gate passed. Failures
inherited from the baseline are listed as failures, not as passes.

## Identities

| Item | Commit | Tree |
| --- | --- | --- |
| Reviewed head | `fa2370a71515972544d9f5070a2bc398a13f150e` | `6b87a284472ff49fbbfa4d7fc5bcddf12054eacc` |
| Test baseline | `7f87dd9b2d39d381c92c06596c75243b47123a19` | `e91ce4b63c2d9688eecc0bcdb3c8710b0ac7ec37` |
| `origin/main`, already merged | `a7c2482c7824fecd62926c3dad81283549dbb3d7` | `68f5bbd44fe71a0a84e4446dcbcf3a62d699bb0f` |
| Candidate A: compiler lanes, probes, audits, consumers | `ffe3c9da0c45158f736860460ec032ca416bcb41` | `6c6f574a1d20c851c06ee197a36f05621e05c420` |
| Candidate B: fault controls, compiler maps | `b128fe0a59e9cafa3879b8aedf26c37dc5695b3f` | `2f4e45944491d4a92e65216ebe98191bfd9a038e` |
| Candidate C: documentation | `2a807e699f83b4aab9fb9b880239321c9eda0785` | `717236195281a7036c31ef703e312776d7de0a90` |

B differs from A only in `tensor_fault_controls.adb` and `tensor_fault_wrap.c`
under `tests/probes`, so the other results for A were kept. C differs from B
only in `docs` and `scripts`. The delivered head adds only this record to C.

## Error propagation and ownership

`To_Mat` declared its result after the native call. Initializing that Mat
called the shim, which cleared the diagnostic. If the initialization failed,
the handle of a successful operation had no owner.

The result is now initialized before the native call, in an extended return.
`Take_Result` then only raises, or destroys the empty handle and stores the new
one. Nothing allocates between acquiring the handle and storing it, and the
result is no longer copied on return.

`tests/probes/tensor_fault_controls` links the real shim with `--wrap`. It
makes OpenCV reject each operation, then fails each shim allocation in turn,
and counts live handles. OpenCV's own allocations are not injected.

| Fault controls: checks / failures | 4.1 | 4.6 | 4.10 | 5.0 | 5.1 |
| --- | --- | --- | --- | --- | --- |
| Corrected body, GNAT 16 | 6 / 0 | 25 / 0 | 57 / 0 | 57 / 0 | 57 / 0 |
| Corrected body, GNAT 12 | 6 / 0 | 31 / 0 | 75 / 0 | 75 / 0 | 75 / 0 |
| Reviewed body, GNAT 16 | 6 / 0 | 28 / 2 | 66 / 6 | 66 / 6 | 66 / 6 |
| Reviewed body, GNAT 12 | 6 / 0 | 31 / 2 | 75 / 6 | 75 / 6 | 75 / 6 |

Each available operation of the reviewed body fails twice: one lost diagnostic
and one leaked handle. OpenCV 4.1 has no operation to inject. With the reviewed
body on 4.10, the new suite test for diagnostics fails too.

**Correction during qualification.** On candidate A, the fault controls failed
with GNAT 16 on 5.0 and 5.1. The first native call there also sets up IPP, and
one string allocation of that setup was counted but did not recur, so the
planned failure was never injected. This was a defect of the control, not of
the library. The control now counts a repeated call, requires a stable count
and requires every planned failure to be reached.

Older result functions in Core also copy their result, but they initialize it
before the native call. They were not changed.

## Native probe

Every case now states its exact expected outcome and runs in its own process.
Documented native defects are labelled in the report. Any other signal,
exception, exit status, result or message fails, as does failed supervision.
`tensor_native_cases.txt` lists the cases for each release, so a missing,
unlisted or duplicate case fails too. The loaded library must match the headers.

`run_tensor_probe_controls.sh` applies 19 single faults. Each must be rejected
for its own reason.

## Version coverage

`flipND` and `broadcast` cases have separate guards. Ranks 10, 11 and 32 are
permanent cases in the native probe, the shim probe and the Ada suite. On
OpenCV 5 the native library and the shim must reject ranks 11 and 32.

OpenCV 4.7.0, 4.8.0 and 4.9.0 were built from upstream tag archives, Core only.
Two downloads of each archive agree. Every archived file matches its blob in
the tagged commit, apart from line endings; Git and GitHub metadata files are
not in the archives. For 4.7.0 and 4.8.0 the SHA-256 also equals the one
published by Homebrew. No published digest was found for 4.9.0.

| Release | Archive SHA-256 |
| --- | --- |
| 4.7.0 | `8df0079cdbe179748a18d44731af62a245a45ebf5085223dc03133954c662973` |
| 4.8.0 | `cbf47ecc336d2bff36b0dcd7d6c179a9bb59e805136af6b9670ca944aef889bd` |
| 4.9.0 | `ddf76f9dffd322c7c3cb1f721d0887f62d747b82059342213138dc190f28bc6c` |

These three releases run the probes only, not the Ada suite or consumers.

## Qualification

All on Linux x86-64. The suite has 2,080 tests: the 2,078 reviewed ones and two
new ones.

| Compiler and profile | 4.1 | 4.6 | 4.10 | 5.0 | 5.1 |
| --- | --- | --- | --- | --- | --- |
| GNAT 16.1, default and release | pass | pass | pass | pass | pass |
| GNAT 16.1, development with `-O2` | E | E | E | E | E |
| GNAT 12.2, default and `-O2` | pass | pass | pass | pass | pass |
| `-O0 -gnatVa`, both compilers | E | E | E | E | E |
| Layout controls, GNAT 16 | pass | pass | pass | pass | pass |
| Installed and relocated consumers, both compilers | pass | pass | pass | pass | pass |

**E is not a pass.** In those runs 2,070 tests succeed and 10 raise
`Constraint_Error`. The baseline has the same 10 errors, with the same test
names, exceptions and locations. None is in a tensor test. The baseline runs
are those of CORE-DEPTH-001 on the exact baseline commit; they were not
repeated.

The shim exports 630 functions, as on the reviewed head. The builds gave no
compiler warnings.

| Probe | 4.1 | 4.6 | 4.7 | 4.8 | 4.9 | 4.10 | 5.0 | 5.1 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Native cases, all as expected | 2 | 76 | 147 | 147 | 198 | 198 | 194 | 194 |
| of them documented native defects | 0 | 1 | 7 | 7 | 12 | 12 | 2 | 1 |
| Harness faults rejected | 19 | 19 | 19 | 19 | 19 | 19 | 19 | 19 |
| Shim checks, plain and with ASan/UBSan | 35 | 78 | 107 | 107 | 145 | 145 | 131 | 132 |

| Gate | Candidate | Baseline |
| --- | --- | --- |
| API audit with `--allow-incomplete`, portable scope | pass | pass, identical output |
| `tests/coverage` (101 tests, 1 skipped) | pass | pass |
| Strict API audit | **fails** | fails, identical output |
| `--check-discovery` | **fails** | fails, identical output |
| Alire consumer, OpenCV 4.6, 4.10, 5.0, 5.1 | pass | not rerun |
| Alire consumer, OpenCV 4.1 | runs, then **fails** isolation | same failure |

The 4.1 isolation check reads the library name `.so.4.1` as version `4`.

## Documentation

The authorized enhancer 0.1.10 can publish `OpenCV.Core.Tensors`. The package
has no generic instance, so the blockers of PRs #108, #109 and #111 do not
apply. Publication needed a bounded requalification, for two reasons:

- The inventory grows from 195 specifications and 167 bodies to 196 and 168.
- The four thin imports change `src/internal/opencv-internal-c_api.ads`, an
  input of both verified-example compiler maps.

**Boundary.** Every new record is its frozen predecessor plus this one package.
[`core-tensor-001-r1-requalification.json`](enhancer-qualification/core-tensor-001-r1-requalification.json)
lists the delta. No earlier record was edited. Only the native index, the
published index and the search index change among existing files. Removing the
package's entries from them must reproduce the historical hashes, and the
unchanged historical comparisons then run on the result.

The source-view oracle gained one declaration kind, because `Maximum_Rank` is
the first public named number. Its page and source line are checked like those
of any other declaration.

| Publication | Before | Now |
| --- | ---: | ---: |
| Packages | 195 | 196 |
| Native declarations | 1,293 | 1,301 |
| Source pages, each with an API backlink | 362 | 364 |
| Declarations linked to their specification line | 1,287 | 1,295 |
| Operations linked to their body | 724 | 728 |
| Type links | 2,758 | 2,769 |
| Search records | 1,487 | 1,495 |

**Compiler maps.** Both were generated from candidate B by the unmodified
v0.1.10 generator, twice each in relocated directories with identical results.

| Map | Platform | SHA-256 |
| --- | --- | --- |
| Debian | Debian 13, OpenCV 4.10.0 | `5e006c81a2d5a7481fafb1d17f09d09a527907e2d56406acdf6a0880f6b96d4c` |
| Ubuntu | Ubuntu 24.04 container, OpenCV 4.6.0 | `7a59f86340093c7187dfaf4ee60eb400a928bf81a731586d9d934220920e5bcc` |

Libadalang 26.0.0 was built with the enhancer's own recipe; its Python binding
has the qualified SHA-256 `945bc33d…`. The compiler, ALI and Libadalang
fingerprints equal those of the earlier maps, as do all call and declaration
coordinates and profiles. The inputs grow from 27 to 31 because the generator
records every project file: two are from this work, two were already on `main`.

**Gates.** Run once on a fresh clone of candidate C, with the scripts that
`documentation.yml` uses. Every step exited 0.

| Gate | Result |
| --- | --- |
| Generation | pass; 0 GNATdoc warnings, none added |
| Second generation, native and published output | byte-identical |
| Repeated enhancement, then enhancer verification | byte-identical; pass |
| Publication, source-view and native declaration checks | pass; 196 packages, 567 HTML pages |
| Python suite | 426 tests: 420 pass, 6 skipped |
| Comparison with the historical publication | pass; 198 files byte-identical, 11 authorized changes |
| Comparison with the v0.1.4 publication | pass; 202 files byte-identical, 8 authorized changes |
| Chromium 156: 9 scripts and the independent oracle | pass |
| Source navigation without JavaScript, Pages prefix and offline | pass; 28 journeys each |
| Tracked files after all steps | unchanged |
| Generation on Ubuntu 24.04 with the Ubuntu map | pass |

The 6 skipped tests need a case-insensitive filesystem. The two comparisons
run on the publication after the new package and the source pages are removed
and verified separately, as described under Boundary.

The Debian and Ubuntu sites differ in one value: `config_sha256` in
`api/presentation.json`. The browser checks ran on the Debian site only.

## Limitations

- Windows, macOS and other architectures were not tested locally.
- OpenCV itself is not instrumented by the sanitizers, and its own allocations
  are not injected by the fault controls.
- No SPARK proof was attempted, for the reason given in the original record.
- `git diff --check` reports a blank line at the end of
  `tests/probes/tensor_fault_controls.adb`. It was left so that the delivered
  source is the tested source.
