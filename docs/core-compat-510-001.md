# CORE-COMPAT-510-001 — OpenCV 5.1 compatibility and rolling Homebrew

This record extends the supported OpenCV range from **4.1–5.0** to
**4.1–5.1**. It keeps the checksum-pinned historical macOS 5.0 lane from
[CORE-CI-VERSION-001](core-ci-version-001.md), which is unchanged, and adds
two required lanes: rolling current-Homebrew macOS ARM64 and a
digest-verified Linux OpenCV 5.1.0 build.

The public Ada interface is unchanged: no `src/` file changed. The C ABI is
unchanged: `cpp/opencv_core_shim.h` is untouched and the shim exports the
same 626 `opencv_core_*` symbols. Every behavior correction is a narrowly
scoped OpenCV ≥ 5.1 compatibility branch in `cpp/opencv_core_shim.cpp`,
backed by independent native probes.

## Baseline

| Item | Value |
| --- | --- |
| Starting `origin/main` | `543b837a2e261c6a094c3280b93cf2a528e1a34d` (tree `279517084f320a179f571e99d3625ab0d99eccf3`) |
| PR #106 | merged as `188e4281ada12f5c185bddc62329d6141db4cc19`; an ancestor of the start |
| PR #105 | merged as `543b837a…` (2026-12-20T04:56Z). Pages deployment of `543b837` at 05:33Z verified live: a fetched schema-2 source page is byte-identical to the local v0.1.10 build and carries the "Back to API documentation" link. Publication pipeline untouched |
| Branch / worktree | `feature/core-compat-510-001` in a dedicated worktree |
| Original evidence | hosted replay [run 50552741678 / job 155985272204][replay], on unchanged `b4253d4a…`, Homebrew OpenCV `5.1.0_5` |
| OpenCV sources | tag archives `5.0.0` SHA-256 `b0528f5a…0233095`; `5.1.0` SHA-256 `638c1dae…e5ad6d2` (tag `dd8d9c38…` → commit `e4f78fbc…`) |
| Local host | Debian 13.8 x86-64, GCC 14.2.0, GNAT 16.1.0, GPRbuild 26.0.1, Alire 2.1.1 |
| Local OpenCV builds | upstream 5.0.0 and 5.1.0, Core only, Release, the same CMake options as the Debian 13 5.0 image (IPP HAL, pthreads, built-in LAPACK, OpenCL on) |
| Accelerator | AMD ROCm OpenCL, gfx1100 (`3590.0 (HSA1.1,LC)`), genuinely active where reported |

The hosted failure lines are preserved in
[`compat-510-evidence/hosted-replay-50552741678-failures.txt`](compat-510-evidence/hosted-replay-50552741678-failures.txt).

## Reproduction

On unchanged main (`543b837`), linked against upstream OpenCV 5.1.0 on Linux:

| Run | Total | Passed | Failed | Errors |
| --- | --- | --- | --- | --- |
| Hosted macOS replay, Homebrew 5.1.0_5 | 2,054 | 2,041 | 11 | 2 |
| Local Linux 5.1.0, OpenCL disabled | 2,054 | 2,041 | 11 | 2 |
| Local Linux 5.1.0, OpenCL active (gfx1100) | 2,054 | 2,038 | 14 | 2 |
| Local Linux 5.0.0, OpenCL disabled | 2,054 | 2,054 | 0 | 0 |
| Local Linux 5.0.0, OpenCL active (gfx1100) | 2,054 | 2,053 | 1 | 0 |

The local Linux 5.1.0 run with OpenCL disabled reproduces exactly the same 13
named failures as the hosted ARM64 replay. These are portable 5.1 release
changes, not ARM64 dispatch artifacts. The OpenCL-active differences are
investigated separately in [Accelerator findings](#accelerator-findings).

## Native probes

[`tests/probes/compat_510_native_probe.cpp`](../tests/probes/compat_510_native_probe.cpp)
does not include the shim. It calls native OpenCV directly, one case per
process (so native crashes are recorded rather than fatal), under four
configurations: `setUseOptimized` on/off × OpenCL requested off/on. OpenCL is
counted as tested only when `cv::ocl::useOpenCL()` confirms it is active.
[`scripts/run_compat_510_native_probe.sh`](../scripts/run_compat_510_native_probe.sh)
builds and runs it against the pkg-config-resolved OpenCV. Results:

- [`native-probe-5.0.0-linux-x86_64.txt`](compat-510-evidence/native-probe-5.0.0-linux-x86_64.txt)
- [`native-probe-5.1.0-linux-x86_64.txt`](compat-510-evidence/native-probe-5.1.0-linux-x86_64.txt)

Each version has 480 observations: 120 cases × 4 configurations, OpenCL
active on gfx1100 in two of them. Native `cv::normalize` on an empty UMat
crashed (SIGSEGV) under active OpenCL on **both** 5.0 and 5.1 in all 9 such
cases. The existing shim bypass for empty UMat Normalize is kept unchanged.
The rolling macOS lane records the same probe for current Homebrew.

## Failure inventory and resolution

Classes: **A** binding defect · **B** documented OpenCV behavior change ·
**C** numerical implementation difference · **D** test expectation ·
**E** suspected upstream regression. "5.0 / 5.1" is the native probe result
with optimized on/off and OpenCL off and on. Every case reproduced on 5.1 and
was absent on 5.0.

| # | Test (assertion) | Ada operation → shim → OpenCV | Native 5.0 → 5.1 | Class | Resolution |
| --- | --- | --- | --- | --- | --- |
| 1 | Convert destination Mat empty (`convert_destination_tests.adb:274`) | `Convert_To` (destination) → `opencv_core_mat_convert_to_into` → `Mat::convertTo` | Default-empty source: typed 0x0 `8UC1` → released, dims 0, old type `16SC2`. `convertTo` now builds the result from the source `MatShape` (`convert.dispatch.cpp:147-151`). | B, D | Contract: "empty metadata follows OpenCV". Test pins native 5.1 metadata via a version check; typed sources keep 5.0 expectations. |
| 2 | Normalize destination Mat empty metadata (`normalize_destination_tests.adb:463`) | `Normalize` → `…_normalize_into` → `cv::normalize` → `convertTo` | Default source: typed `8UC1` 0x0 → released, dims 0, old type. Typed sources unchanged. | B, D | Same contract; native 5.1 expectation pinned. |
| 3 | Normalize destination UMat Float16 compatibility (`:528`) | UMat `Normalize` → `dense_normalize` → native MinMax | Empty `16FC1` MinMax: typed 0x0 `16FC1` → released, dims 0, old type. (Non-MinMax already went through the shim helper.) | B, D | Native 5.1 release pinned for UMat MinMax. |
| 4 | Multiply destination Mat empty parity (`multiply_destination_tests.adb:542`) | `Multiply` → `dense_multiply` → `cv::multiply` | Typed 0x0 pair: create `D`/`Ch` → release (dims 0, old type). Default/typed mixes previously threw in `getContinuousSize2D` and still go through the shim's existing helper. The new engine releases on every empty input (`arithm.cpp:637-645`). | B, D | Native 5.1 release pinned. |
| 5 | Minimum destination Mat empty parity (`min_max_destination_tests.adb:704`) | `Minimum` → `dense_min_max` → `cv::min` | As 4: the Mat overload moved to the engine. | B, D | As 4. |
| 6 | Minimum destination Mat OpenCL disabled | same | Same with OpenCL off; OpenCL is not required. | B, D | As 4. |
| 7 | Maximum destination Mat empty parity | `Maximum` → `cv::max` | As 5. | B, D | As 4. |
| 8 | Maximum destination Mat OpenCL disabled | same | As 6. | B, D | As 4. |
| 9 | Mat Float16 Abs_Diff symmetry and signed zero (`mat_arithmetic_tests.adb:82`) | `Abs_Diff` → `abs_diff_float16` → `cv::absdiff` (native CV_16F on 5.x) | 5.0 always `+0`. 5.1: `−0` for one operand order of ±0 pairs (2 of 8 elements, every row narrower than the vector body). Same for **CV_32F and CV_64F** (scratch probe). The scalar kernel `a > b ? a-b : b-a` (`arithm.simd.hpp:488`) disagrees with the SIMD `v_absdiff`. | E | Shim adds `+0` (`cv::add`) to 16F/32F/64F results on ≥ 5.1. IEEE round-to-nearest maps only `−0` to `+0`; NaN classification, ±∞, subnormals and finite values are bit-identical (regression and actual-shim oracle). |
| 10 | Reduce handles empty and invalid depth combinations (`mat_reduction_tests.adb:275`) | `Reduce` → `opencv_core_mat_reduce` → `cv::reduce` | Default source (shim makes it typed 0x0): `1x0` → `0x0`. `cv::reduce` now sends every empty source to `convertTo` (`matrix_operations.cpp:821`). | B (contract) | Ada documents "Across_Rows produces one row; Across_Columns one column". On ≥ 5.1 the shim reduces a 1x1 zero Mat to get native dtype support and result type (unsupported combinations still raise), then publishes `1 x C` / `R x 1`. Only when that documented shape is itself empty. |
| 11 | UMat sqrt special values (`umat_math_tests.adb:161`) | UMat `Sqrt` → `dense_sqrt` → `cv::sqrt` | 5.1 UMat `sqrt` → `pow(x, 0.5)`. With OpenCL off, small arrays (≤ 8 elements optimized, ≤ 3 unoptimized) use `std::pow`, where `pow(−∞, 0.5) = +∞`. Mat `sqrt` and OpenCL return NaN. | C | Contract: negative and −∞ give NaN. On ≥ 5.1, **only when OpenCL is not active**, the shim runs OpenCV's own Mat `sqrt` kernel on the UMat host buffer (copying first if aliased). OpenCL execution is never disabled or redirected. |
| 12 | Insert channel Extract round trip and empty behavior (error) | `Insert_Channel` → `cv::insertChannel` → `mixChannels` | 5.1 `mixChannels` asserts `!src[i].empty()` (`channels.cpp:118`). Typed-empty `extractChannel` is also affected (no prior test). | B (contract) | Ada documents empty Mats accepting channel 0. On ≥ 5.1 the shim keeps the 5.0 no-op / `0x0` single-channel result, only when OpenCV's own `insertChannel`/`extractChannel` preconditions hold. Invalid channels still reach OpenCV. |
| 13 | Copy_Make_Border Region isolation, lifetime, empty Mat (error) | `Copy_Make_Border` → `cv::copyMakeBorder` | 5.1 asserts `!_src.empty()` (`copy.cpp:1247`). | B (contract) | Ada documents "empty result when every border is zero". On ≥ 5.1, all-zero borders on an empty source give 5.0's typed 0x0; nonzero borders stay native. |

No case is a class A binding defect. Cases 1–8 follow the existing documented
contract ("empty metadata follows OpenCV"); there the native result was
verified and pinned per version, as directed at the design checkpoint.
Cases 9–13 keep documented Ada contracts through the shim corrections above.

## Accelerator findings

These do not fail on the hosted CPU-only runners, but local runs with OpenCL
genuinely active on AMD gfx1100 expose them. Each was probed natively,
separately from the 13 cases.

| Finding | 5.0 | 5.1 | Class | Disposition |
| --- | --- | --- | --- | --- |
| Masked UMat bitwise into a new/reallocated destination leaves unselected elements uninitialized (Bitwise destination UMat ×2, UMat N-D masked pixel selection) | correct | wrong with OpenCL active only | E | Fixed. 5.0's `binary_op` zero-filled a reallocated masked output; 5.1's `bitwise_op_ocl` does not. On ≥ 5.1 the shim rebinds a reallocated masked UMat destination to an independent zero buffer before the native call. Compatible destinations and aliases are untouched (regression + actual-shim alias control). |
| Float16 UMat min/max special values vs Float32 model (`umat_tests.adb:992`) | fails | fails | E (device/OpenCV OpenCL) | **Unresolved; not a 5.1 regression.** AMD's compiler rejects OpenCV's half `OP_MIN`/`OP_MAX` kernel (`requires cl_khr_fp16`), so OpenCV falls back to CPU. Separately, the OpenCV **Float32** OpenCL min/max kernel (the test's oracle) returns `−0`/`+0` and propagates the non-NaN operand. CPU returns the first operand and NaN. The Float16 and Float32 UMat paths therefore disagree on this device, on 5.0 and 5.1 alike. |
| Native empty UMat `normalize` | SIGSEGV | SIGSEGV | E | Existing shim bypass preserved and unchanged. |

OpenCL is never disabled as a workaround. Because the Float16 min/max finding
remains, this record does **not** claim full OpenCL accelerator compatibility.
The hosted required lanes run without an active OpenCL device. AMD gfx1100
results come from local runs only.

## Corrections (all in `cpp/opencv_core_shim.cpp`, gated `≥ 5.1`)

| Function | Change |
| --- | --- |
| `canonicalize_abs_diff_zero` / `dense_abs_diff` | `+0` added to 16F/32F/64F Abs_Diff results (case 9) |
| `opencv_core_mat_reduce` | empty documented reduced shape (case 10) |
| `dense_sqrt(UMat)` | OpenCV Mat sqrt kernel on host storage when OpenCL is inactive (case 11) |
| `opencv_core_mat_insert_channel` / `_extract_channel` | 5.0 empty behavior when OpenCV's own preconditions hold (case 12) |
| `opencv_core_mat_copy_make_border` | empty source, zero borders (case 13) |
| `zero_reallocated_masked_output` | masked UMat bitwise reallocation zero fill (accelerator finding) |

`#include <opencv2/core/ocl.hpp>` was added. Exception translation, output
initialization, handle ownership and failure atomicity are unchanged. Every
new path either returns before allocating a handle or allocates only after
success.

### Validation-boundary review

The new guards on `empty`, `dims`, `rows`, `cols`, `depth`, `channels` and
`type` do not implement public Ada policy. Each one selects when to reproduce
OpenCV 4.1–5.0 native semantics, and each reproduces the native preconditions
of the operation it replaces: `insertChannel`'s `sameSize`/depth/channel
assertions, `extractChannel`'s channel range, `copyMakeBorder`'s non-negative
borders. Anything outside them still reaches OpenCV and raises its exception
as before. The public checks (channel range, dimensions, depth, single-channel
source) remain in Ada, unchanged. **No public semantic validation is
duplicated in the C++ shim.**

## Regression coverage

All 2,054 existing tests are kept: none removed, skipped or relaxed.
Expectation changes are limited to the five native-metadata assertions of
cases 1–5/7 (their 6/8 OpenCL-disabled variants share the code), each
selected by `OpenCV_Version_At_Least (5, 1)` and cited to its native probe
case. No numerical tolerance changed.

New package [`Compat_510_Tests`](../tests/src/compat_510_tests.adb) adds 10
version-independent tests (suite total **2,064**):

| Test | Contract | Detects unfixed 5.1 |
| --- | --- | --- |
| Abs_Diff signed zero symmetry | 16F/32F/64F Mat, UMat, destination, widths 1/8/31/67 | yes |
| Abs_Diff values unchanged | finite bit-exact, ±∞, NaN, subnormal | (guards the correction) |
| Reduce empty documented shape | default/typed/`3x0` C2, explicit depth | yes |
| Reduce empty unsupported depth | UInt8 `Sum` still raises | yes (5.1 accepted it) |
| empty Insert/Extract_Channel | typed/default no-op; `0x0` C1 extract | yes |
| empty channel validation | out-of-range still raises | (guards the bypass) |
| empty Copy_Make_Border | default/typed, type preserved | yes |
| UMat Sqrt negative CPU route | Mat, UMat, destination; −∞/negative → NaN | yes |
| UMat masked bitwise fresh zero | OpenCL off and on | yes (OpenCL active) |
| UMat masked bitwise reuse | compatible destination keeps values, alias | (guards the fix) |

Negative control: the new tests and updated expectations were run against
the **unchanged main shim** on 5.1.0. 7 assertion failures and 4 errors with
OpenCL off, 11 and 4 with OpenCL active (all corrected cases plus the new
regressions). Each regression detects the unfixed behavior.

Actual-shim controls:
[`compat_510_shim_probe.cpp`](../tests/probes/compat_510_shim_probe.cpp) via
[`run_compat_510_shim_probes.sh`](../scripts/run_compat_510_shim_probes.sh)
compiles the production shim. It checks native-versus-shim parity against
independent Float64/Mat oracles, null-handle publication on failure, in-place
UMat sqrt, and a reallocated and exactly aliased masked destination. It runs
natively and under ASan/UBSan. The CPU pass keeps full LeakSanitizer
checking. The OpenCL pass disables leak reporting only because the AMD ROCm
runtime (`libhsa-runtime64`, `libamd_comgr`, `libamdocl64`) holds allocations
at exit with no shim or OpenCV frames. ASan/UBSan errors still halt in both
passes.

## CI lanes

| Lane | Status in this change |
| --- | --- |
| Debian 12/13 OpenCV 4.1, 4.6, 4.10, 5.0 containers | unchanged, plus the new native probe and actual-shim control step |
| **Debian 13 OpenCV 5.1.0** (`containers/debian13-opencv-5.1`) | **new, required matrix entry**; upstream tag archive with SHA-256 verified in the image build (fails closed); same Core-only CMake configuration as 5.0 |
| macOS ARM64 historical 5.0 (PR #106) | **unchanged**: four bottle pins, verifier regressions and final linkage checks byte-identical |
| **macOS ARM64 rolling Homebrew** (`macos-arm64-rolling`) | **new, required**: `brew update` + plain `install`/`upgrade`, no pins or downgrades; [`verify_macos_opencv_rolling.py`](../scripts/verify_macos_opencv_rolling.py) requires ≥ 5.1, an unpinned sole keg, pkg-config/formula agreement, Core and TBB inside the active kegs, and a production shim linking exactly the tested Core and libc++; records a JSON inventory and the native probe's build/backends; runs the full AUnit suite, installed/relocated consumer, 5.1 actual-shim, norms/runtime-identity probes, independent sanitizer lifetime controls, relocatable smoke test and the clean Alire consumer, then re-verifies |
| Ubuntu 24.04 ARM64, Alire Ubuntu LTS / Fedora, Debian 12 GPR consumer, release entry point | unchanged |
| MacPorts, Windows MSYS2 | unchanged; conditions preserved (main push / dispatch only; skipped ≠ pass) |

Pre-existing on main: the post-merge push of `543b837` (run
[50583294014][main-run]) failed only the **Windows MSYS2** job, before any
build. `pacman` reported `target not found: mingw-w64-x86_64-opencv`, so the
package is currently unavailable from MSYS2. All other compatibility jobs,
including the historical macOS lane and MacPorts, passed. That job does not
run on pull requests, and this task does not change it.

Verifier regressions: 9 rolling fixtures (current passes; historical, pinned,
competing kegs, pkg-config mismatch, foreign libdir, other-OpenCV shim,
libstdc++, missing shim rejected) plus the 14 existing baseline fixtures —
23/23 pass locally.

## Alire consumer

[`qualify_alire_consumer.sh`](../scripts/qualify_alire_consumer.sh) creates a
fresh `alr init --bin` crate outside the checkout and depends on a `git
archive` snapshot of the candidate through a path pin. Normal resolution then
supplies the `opencv` system dependency. The script builds and runs
[`alire_consumer_main.adb`](../tests/alire_consumer_main.adb) (clone, reduce,
Abs_Diff and the empty 5.1 contracts) and fails if the solution, build log,
environment or binary linkage mention the development checkout.

The Alire `opencv` external already maps Homebrew to `opencv`, the formula
that ships 5.1, and Debian/Ubuntu to `libopencv-dev`. The manifest's
`opencv = "*"` is unchanged; only the range comment was updated. **No
dependency declaration or index change is needed.**
Nothing was published and no index PR was submitted.

## Local qualification (Linux x86-64)

| Gate | OpenCV 4.10 (Debian pkg) | 5.0.0 | 5.1.0 |
| --- | --- | --- | --- |
| AUnit, OpenCL disabled | 2,064/2,064 | 2,064/2,064 | 2,064/2,064 |
| AUnit, OpenCL active (gfx1100) | — | 2,063 + Float16 min/max (pre-existing) | 2,063 + Float16 min/max (pre-existing) |
| Native probe (4 configurations) | — | 480 observations | 480 observations |
| Actual-shim controls, native + ASan/UBSan, OpenCL off/on | PASS | PASS | PASS |
| Clean external Alire consumer | PASS (`opencv=4.10.0`, `.so.410`) | — | PASS run (`OpenCV 5.1.0`, `.so.501`) † |

† Alire's system detection reports the installed Debian package
(`opencv=4.10.0`) because 5.1 is not packaged for Debian. The consumer linked
and ran against the 5.1.0 build selected through pkg-config. The
current-Homebrew consumer, where Alire's own resolution yields 5.1, runs only
in the hosted rolling lane.

Other local gates: workflow YAML parse, `sh -n` for the new scripts, rolling
and baseline verifier tests (23/23), GNATformat on new and modified Ada
(changes limited to edited regions), and `git diff --check`. Documentation,
run with the released v0.1.10 toolkit: `generate_docs.sh` (GNATdoc warning
delta 0/0), `validate_docs.py` (195 packages, 564 pages, 362 source pages),
`verify_core_source_view.py`, and the complete `scripts/test_*.py` unit
suite.

### Core API audit evidence anchors

The shim edits moved 11 `cpp/opencv_core_shim.cpp` excerpts recorded in the
protected `docs/core-api-coverage.json`. The offline audit then reported
`stale source evidence: cpp/opencv_core_shim.cpp:14620`. Following the
CORE-FIN-02-R1 procedure, each stored excerpt was confirmed to match exactly
once in the new file, and only those 11 `start`/`end` pairs were changed.
Text, hashes, identities and classifications are untouched. The
practical-scope protected blob was relinked from `f2d257c5…` to `635a5e0b…`.
`audit_core_api.py --allow-incomplete`, `check_core_portable_scope.py` and
`tests/coverage` (101 tests) pass. `tests/test_external_shim_install.py`
and the `test_gnat12_*` suites fail 14 cases locally **identically on
unchanged main**: they need their dedicated GNAT 12 / installed-shim CI
environments, where they run unchanged.

## Public interface and ABI

- `git diff` from start main: no change under `src/`; `cpp/opencv_core_shim.h`,
  `opencv_core.gpr` and `opencv_core_shim.gpr` unchanged. `alire.toml`
  changes only one comment (`4.1-5.0` → `4.1-5.1` compatibility gate); no
  dependency, action or version field changed.
- `nm -g --defined-only` of the shim object: identical 626 `opencv_core_*`
  exports before and after. No signature, status code, type or SONAME change.
- The rolling and historical macOS lanes re-run the existing production
  linkage, relocatable-library and installed-consumer gates.

## Documentation integrity

`README.md` and `docs/interop-and-compatibility.md` are authored inputs.
Their exact SHA-256 values are pinned by the reviewed authored manifest
(`docs/enhancer-qualification/gnatdoc-authored-core-doc-ver-001.json`,
itself pinned in `docs/gnatdoc-enhancer.toml` and
`scripts/core_doc_requalification.py`). Editing their "4.1 through 5.0"
statements tripped that gate locally (`authored source changed: README.md`).
Resealing the authored manifest requires the separate documentation
requalification process (a new successor record and pins), which is outside
this compatibility task and must not be bypassed. Both files were therefore
restored byte-identical to main.

The supported range **4.1 through 5.1** is declared by this record, the
`CHANGELOG.md` entry and the `alire.toml` comment, none of which are authored
publication inputs. Updating the published README and guide range statements
is a follow-up documentation requalification. Until that lands, the
published guides still say 4.1–5.0. No source, body or native authorization
changed (`src/` is untouched), so the PR #105 source-browsing pins remain
valid.

## Remaining limitations

- **Hosted macOS rolling and Linux 5.1 container results** are evidence only
  for the hosted run of the delivered head. See the PR checks.
- **Float16 UMat min/max under active OpenCL** on AMD gfx1100 (5.0 and 5.1):
  device/OpenCL kernel behavior, unresolved; full OpenCL accelerator
  compatibility is not claimed.
- Accelerator results cover one AMD device only. No Apple Metal/OpenCL or
  Intel/NVIDIA OpenCL device was tested. Hosted runners have no active OpenCL.
- **Abs_Diff −0** (class E) and the **masked OpenCL bitwise zero fill** are
  corrected in the binding but were not reported upstream by this task.
- Cases 1–8 intentionally follow native 5.1 empty metadata (dims 0, retained
  type) as the existing contract permits. Code inspecting empty metadata sees
  version-specific results on 5.1, as it already did between 4.x and 5.0.
- Windows MSYS2 and MacPorts lanes were not run for this change (their
  existing conditions are preserved); Linux ARM64 runs only in hosted CI.
- Published README/guide range statements still say 4.1–5.0 pending a
  separate documentation requalification (see
  [Documentation integrity](#documentation-integrity)).

## R1 — independent review findings and hosted failures

Reviewed identity: head `2300aab0ca66716477f9e8931624382fe4137602`, tree
`c3a8acf87444c94185ed375854274e9fa7868dce`. Hosted run
[50656954513][r1-run] failed three jobs. All other mandatory jobs passed.
The failure lines and full-log digests are preserved in
[`hosted-run-50656954513-failures.txt`](compat-510-evidence/hosted-run-50656954513-failures.txt).
The R0 sections above are kept as historical record; where they differ, R1
supersedes them (the signed-zero gate and the documentation integrity
deferral). `origin/main` is still `543b837a…`, the merge base, so no merge
was needed.

### Finding 1 (P2): historical macOS Abs_Diff −0

**Root cause.** The failing operation was Float32 `Abs_Diff (L32, R32)` at
the even columns (`L = −0`, `R = +0`) of rows of width 1, 31 and 67 (odd
widths). It failed for the returned Mat, UMat (OpenCL inactive) and
destination forms, with optimizations on. The backend is the ARM **carotene
HAL** `absdiff32f`. Homebrew's build reports
`Custom HAL: carotene, KleidiCV`. Its `vtransform` covers 8-float NEON blocks,
then 2-float chunks, using `vabd` (never −0). The scalar remainder
(`hal/carotene/src/absdiff.cpp`, identical in 5.0.0 and 5.1.0) computes
`a >= b ? a - b : b - a`, which returns `−0 − (+0) = −0`. Only the last
column of an odd-width row reaches it. Linux x86-64 uses IPP/SIMD, so the
local 5.0 probes never saw it, and the R0 `≥ 5.1` gate was wrong. Float64 has
no carotene kernel. Float16 is widened to Float32 on 4.x, so it inherits the
path there. [`carotene_absdiff_model.cpp`](../tests/probes/carotene_absdiff_model.cpp)
reproduces the upstream partition without OpenCV
([output](compat-510-evidence/r1-carotene-absdiff-model.txt)).

**Correction.** The correction now applies on every supported version. It no
longer adds `+0`, which is not exact under round-toward-negative (`−0 + +0 =
−0`) or with FTZ. Instead it rewrites only elements whose bit pattern is
exactly negative zero, using an integer comparison. Every other bit,
including subnormals, ±∞ and NaN payloads, is untouched regardless of
floating-point environment. Contiguous results are processed as parallel
spans, Regions row by row (padding never touched), and N-D results through
`NAryMatIterator`. For UMat with OpenCL genuinely active on a device that
honours denormals for the depth, the pass stays on the device
(`compare(x, 0, EQ)` selects exactly ±0, then `setTo(+0)`). Otherwise the
exact host pass runs. OpenCL is never disabled.

**Regression.** `Compat R1 Abs_Diff signed zero Regions and odd widths`
covers widths 1/3/9/11 and 16F/32F/64F, with Region operands, a Region
destination (neighbors untouched), and reused and UMat destinations. The
actual-shim probe now compares every result bit with native `cv::absdiff`
over 3 depths × 10 widths (1–11, 31, 67) × both operand orders × rounding to
nearest and downward. That covers returned, fresh, reused and Region Mat
destinations, noncontiguous operands, and returned and destination UMat. As a
negative control it rejects the R0 shim on 5.1.0 under round-downward. The
historical macOS lane now also runs this actual-shim probe against the pinned
carotene build. Its bottle pins, baseline verifier and linkage checks are
unchanged.

**Numerical and performance impact.** Every non-(−0) bit equals native on
4.10.0, 5.0.0 and 5.1.0. The probe corrected 984 native −0 results on 5.1.0
x86-64, and 0 on 4.10/5.0 x86-64. On 5.1.0 x86-64 (32 threads, best of 15,
[data](compat-510-evidence/r1-absdiff-performance-5.1.0.txt)), the overhead
at 4096² is +58 % (16F), +41 % (32F) and +49 % (64F) over native, about equal
to R0's `+0` add (+42 %, +40 %, +51 %). The cost at 64² is about 1 µs fixed.

### Finding 2 (P2): Linux 5.1 scalar shim probe abort

**Exact failure.** `tests/probes/scalar_modes_shim_probe.cpp`, final check
`"OpenCV exception contained"`. The call was
`opencv_core_mat_scalar_arithmetic` with operation 0 (Add), source
`cv::Mat(1, 10, CV_8UC(5))` (UInt8, 5 channels) and Scalar (2, 3, 4, 5). The
probe expected a nonzero status and a null output. Reproduced with the CI
configuration (GCC 14.2, `-O1 -g -fsanitize=address,undefined`) against
upstream 5.1.0 (exit 134). It does not fail on 5.0.0 or 4.10.0.

**Classification: (c) incorrect historical probe expectation.** Native probes
([5.1.0](compat-510-evidence/r1-scalar-wide-channels-5.1.0.txt),
[5.0.0](compat-510-evidence/r1-scalar-wide-channels-5.0.0.txt),
[4.10.0](compat-510-evidence/r1-scalar-wide-channels-4.10.0.txt)) show that
OpenCV 4.1–5.0 reject every Scalar operation on 5- or 8-channel arrays
(`-209`). OpenCV 5.1's broadcasting engine treats the 4-element Scalar as a
4×1 array and accepts 1- and 4-row sources (4-row result) for every depth
and operation, while rejecting other row counts.

The other classes do not apply:

- (a) Not production behavior: the public Ada API rejects more than four
  channels before the ABI (`Validate_Scalar_Source`) on every version.
- (b) Not an upstream defect relevant to the binding: this is intended
  broadcast behavior of the 5.1 engine.
- (d) Not a build or sanitizer difference: an unsanitized build behaves the
  same.

**Correction.** The probe requires exact native parity for 4 depths × 5/8
channels × 1/2/4 rows × 6 operations:

- A native rejection must be contained as `OPENCV_CORE_ERROR_OPENCV` with a
  null output.
- A native result must be published with the native type, shape and values.
- At least one contained exception is still required (2-row sources are
  rejected on 4.1–5.1).

Failures print the step, operation, depth, channels, rows, OpenCV version and
last shim diagnostic. The production shim is unchanged for this finding, and
no public policy was added to C++.

**Results.**

- 4.10.0 and 5.0.0: 144/144 contained.
- 5.1.0: 48 contained and 96 published native-equal.

Regression `Compat R1 scalar arithmetic rejects more than four channels`
covers the 1-row C5 input that 5.1 accepts natively. Every existing
operation, depth, channel, alias, ROI, destination and sanitizer control is
preserved.

### Finding 3 (P2): external Alire consumer isolation

**Root cause.** The old check rejected any textual occurrence of the checkout
in the whole environment, which matched runner metadata (`GITHUB_WORKSPACE`,
`_`) and the PATH entry of the Alire executable installed under the
workspace. `alr show --solve … || true` and `ldd … || true` masked failures.

**Correction.** [`verify_alire_consumer_isolation.py`](../scripts/verify_alire_consumer_isolation.py)
decides isolation from retained evidence. It requires:

- a complete Alire solution: `opencv_core` pinned to the exported `git
  archive` snapshot, `opencv` resolved, nothing missing, forbidden or
  external;
- every project of the resolved GPR tree (`gprinspect -r --attributes`)
  inside the consumer work directory, with no checkout path in any path
  attribute or search path;
- generated include and library switches outside the checkout;
- loader evidence free of the checkout: `ldd` and `readelf` NEEDED/RPATH, or
  `otool -L` and LC_RPATH, for the executable and the macOS shim;
- the linked OpenCV Core soname and the reported runtime version equal to
  the expected version;
- dependency, include, library and loader search variables free of the
  checkout.

Runner metadata is recorded in `isolation.json` but not rejected. The Alire
executable is copied (byte-compared) outside the checkout, and checkout PATH
entries are dropped and recorded. The consumer runs from `/` under `env -i`.
Nothing is masked.

**Regression.** 20 fixtures:

- Rejected: a GPR project, project search path, Library_Dir, Source_Dirs,
  include switch, include variable, production shim, RPATH, loader variable
  or tool PATH in the checkout; a wrong runtime version; a wrong soname; a
  missing, unresolved, unpinned or checkout-pinned solution; a missing
  solution section; a failed run.
- Accepted: runner metadata and a sibling-prefix path.

Local real runs on 4.10 and 5.1 passed with a runner-like
`GITHUB_WORKSPACE` and `alire_install/bin`. Mutating the real evidence (wrong
version, checkout `-L`) was rejected.

### Finding 4 (P2): rolling Homebrew freshness

**Correction.** The workflow runs `brew outdated` before upgrading, which
distinguishes "already current" from "upgrade failed". It upgrades with
`brew upgrade --formula` without masking failures, then requires that nothing
is still outdated. It records `brew --version`, the HEAD of
`brew --repository` and `brew info --json=v2`.

The verifier derives `stable[_revision]` for opencv, tbb, hwloc and openblas
from the refreshed catalog. It requires:

- the installed keg is exactly that version, is the only installed keg, and
  is not outdated;
- no formula is pinned;
- the tap is `homebrew/core` with a `tap_git_head`;
- `opt/` resolves to that keg and the linked keg matches;
- OpenCV is at least 5.1;
- pkg-config resolves inside the keg;
- the Core/TBB and shim linkage are correct.

`--record` stores the catalog identity, the expected and installed versions,
the active kegs, the pkg-config result and the actual linkage. Every later
step runs `--expect` to reject drift: after Alire provisioning, build, tests,
both consumers, and at the end. The historical pinned 5.0 lane is unchanged.

**Regression.** 21 rolling fixtures; the 14 baseline fixtures are unchanged.
The new fixtures reject:

- an outdated but internally consistent OpenCV (catalog 5.1.1);
- a mismatched revision (5.1.0_6);
- an outdated dependency, and the outdated flag;
- a pinned dependency;
- a foreign tap;
- a wrong active OpenCV or dependency keg;
- a pkg-config source outside the keg;
- dependency and catalog drift.

A record-content check is also included.

### Finding 5 (P3): documented support range

README, [`interop-and-compatibility.md`](interop-and-compatibility.md),
[`core-operations-guide.md`](core-operations-guide.md) and the landing page
now state **OpenCV 4.1 through 5.1, CPU execution**. The `scaleAdd`
statement was re-verified in 5.1.0 `matmul.simd.hpp`: CPU kernels exist only
for 32F and 64F. The interop guide states that OpenCL is not fully qualified
and names the Float16 min/max limitation.

The existing `qualify_gnatdoc_enhancer.py` produced the authored successor.
It differs from VER-001R1 only in four input hashes. The fail-closed
[R1 record](enhancer-qualification/core-compat-510-001-r1-requalification.json)
is chained to the frozen VER-001R1 after-state. It authorizes only:

- those 4 inputs;
- 4 publication files: `api/gnatdoc-search-index.json`, `api/index.html`
  and two guides;
- one homepage sentence.

Every frozen record is byte-identical. No Ada source, native page or
source-view authorization changed. GNATdoc v0.1.10 spec and body browsing is
preserved.

Nine tests accept the chain and reject each of these:

- a missing or unreviewed record;
- a wrong predecessor hash;
- an unauthorized publication or authored file;
- a wrong successor hash;
- authored or publication changes outside the delta.

### Validation-boundary review (`cpp/opencv_core_shim.cpp`)

R1 changes only `canonicalize_abs_diff_zero` and its helpers. The new
conditions test result `depth` and `empty`, the iteration strategy
(`isContinuous`, `dims`) and the execution route (active OpenCL with device
denormal support). They choose how an unconditional result correction runs,
not which inputs are accepted. **No public semantic validation is duplicated
in the C++ shim.**

### Public interface and ABI

There are no changes under `src/`, `cpp/opencv_core_shim.h`,
`opencv_core.gpr` or `opencv_core_shim.gpr`. The shim object exports the same
626 `opencv_core_*` symbols at `origin/main`, `2300aab` and R1; the sorted
lists all hash to `9b6b803e…`. Status codes, types, SONAME and ownership are
unchanged. In `docs/core-api-coverage.json`, only `start`/`end` changed for
the 7 shim anchors (+75 lines, unique matches). The portable-scope lock is
relinked to `8ec579a4…`, and the audit and scope checks pass.

### Local qualification (Linux x86-64, R1 tree)

| Gate | 4.10.0 (Debian) | 5.0.0 | 5.1.0 |
| --- | --- | --- | --- |
| AUnit, OpenCL disabled | 2,066/2,066 | 2,066/2,066 | 2,066/2,066 |
| AUnit, OpenCL active (gfx1100) | — | 2,065/2,066; only the known Float16 UMat min/max limitation fails | 2,065/2,066; same single known failure |
| Scalar native + ASan/UBSan shim probe | PASS | PASS | PASS |
| Numerical norms, runtime identity | PASS | PASS | PASS |
| CORE-COMPAT actual-shim, native + ASan/UBSan, OpenCL off/on | PASS | PASS | PASS |
| Alire consumer + isolation verifier | PASS (`opencv=4.10.0`) | — | PASS (`OpenCV 5.1.0`, `.so.501`) † |

† Debian packages only 4.10, so Alire reports 4.10.0 while pkg-config selects
the local 5.1.0 build. The verifier confirmed the 5.1 soname and runtime
version. Alire's own resolution to 5.1 is qualified in the rolling hosted
lane.

These also passed:

- the carotene model;
- the verifier suites: rolling 21, baseline 14, isolation 20;
- documentation generation: GNATdoc warning delta 0/0; 195 packages,
  564 pages, 362 source pages;
- deterministic regeneration and `verify_core_source_view.py`;
- the full `scripts/test_*.py` suite;
- the historical/v0.1.4 comparison: 11 authorized changes and 198
  byte-identical resources against run 41163519341; 6 requalified changes and
  202 byte-identical files against v0.1.4. Also `verify_core_enhancer.py`;
- `audit_core_api.py` and `check_core_portable_scope.py`;
- YAML parse, `sh -n`/`dash -n`, GNATformat and `git diff --check`.

Browser, GNAT 12, release and consumer lanes run in hosted CI.

### Remaining limitations

- **OpenCL accelerator compatibility is not claimed.** On AMD gfx1100 with
  OpenCL active, Float16 UMat `Minimum`/`Maximum` special values still fail
  on 5.0 and 5.1 (`umat_tests.adb:992`). The test is kept and OpenCL is not
  disabled. Follow-up **CORE-OCL-F16-MINMAX-001** has these acceptance
  criteria:
  1. native probes of the half and float OpenCL `OP_MIN`/`OP_MAX` and of the
     CPU fallback for ±0 and NaN, on at least two GPU vendors;
  2. a documented Float16 UMat special-value contract that every qualified
     backend meets;
  3. the existing test passes with OpenCL genuinely active on those devices,
     with no tolerance change or suppression;
  4. the support statement is extended only to qualified devices.
- Only one OpenCL device was tested, and hosted runners have none. The
  device-side −0 pass for UMat is exercised locally only.
- ARM64 carotene behavior is exercised by the hosted macOS lanes. Ubuntu
  ARM64 uses distribution OpenCV 4.6.
- MacPorts and MSYS2 conditions are unchanged; skipped jobs are not passes.
- Hosted results apply only to the delivered head (see the PR checks).
## R2 — macOS Alire consumer filesystem identity

R1 head `052b38b0…` (tree `de4f3877…`), [run 50682535330][r2-run]: every lane
passed except **OpenCV macOS ARM64 (rolling Homebrew)**, which passed
2,066/2,066 AUnit tests and every native, sanitizer and installed-consumer
gate, then failed the external Alire consumer verifier:

```
error: GPR project-search-paths outside the consumer and toolchain:
/users/runner/.local/share/alire/toolchains/gnat_native_16.1.0_657cf254/aarch64-darwin/share/gpr/
```

The consumer itself had built and run (`OpenCV 5.1.0`, `PASS core consumer`,
`libopencv_core.501.dylib`). Its retained evidence is preserved byte-identical
in [`compat-510-evidence/hosted-run-50682535330-alire-consumer/`](compat-510-evidence/hosted-run-50682535330-alire-consumer/).

### Confirmed root cause

**Filesystem case**, not symbolic links or normalization.
`qualify_alire_consumer.sh` derived toolchain roots from
`command -v gnat gprbuild`, which follows `PATH`; `environment.txt` records
PATH as `/Users/runner/.local/share/alire/toolchains/…/bin`. GPRinspect
reports all seven toolchain search paths (four project, one source, one
object) as `/users/runner/…` — GNAT folds file names on macOS, where it
treats the file system as case-insensitive (it also wrote that spelling into
the executable's LC_RPATH). The 16 consumer-work search paths agree
lexically. On the runner's case-insensitive APFS volume both spellings are
one directory; R1's `inside()` compared `PurePosixPath` parents and rejected
it. Four of the `/users` project search paths (`aarch64-darwin/…`,
`share/gpr`, `lib/gnat`) also do not exist on the runner — GPR tools skip
absent default directories — so a purely existence-based check would also
have been insufficient.

Replaying the exact retained evidence (paths relocated below a scratch root,
spelling preserved, only the `/Users` directories created) reproduces the
cause: the R1 verifier fails with the hosted message on both a
case-insensitive (exFAT) and a case-sensitive (ext4) volume; the R2 verifier
passes on the case-insensitive volume and still fails with the hosted
message on the case-sensitive one, where `/users/runner` really is a
different, nonexistent directory.

### Correction

Confined to [`verify_alire_consumer_isolation.py`](../scripts/verify_alire_consumer_isolation.py),
[`qualify_alire_consumer.sh`](../scripts/qualify_alire_consumer.sh), their
test and the workflow.

- **Identity, not spelling.** Each path is resolved component by component;
  existing components through `realpath` (the kernel resolves symbolic links
  and `..`). Containment means the `(st_dev, st_ino)` of an authorized or
  prohibited root is the resolved path or one of its ancestors. Nothing is
  lowercased, no string prefix decides containment, and HOME, `/Users` and
  the Alire directory are not whitelisted. Case equivalence is accepted
  exactly when the volume makes it the same inode, so Linux and
  case-sensitive APFS stay case-sensitive.
- **Nonexistent paths.** An absent GPR search path is accepted only below an
  existing directory inside an authorized root. Rejected: `..` after a
  missing component (ambiguous), dangling or looping links, relative search
  paths, empty sections, missing project files, project directories or path
  attributes, and missing checkout, work or toolchain roots.
- **Authorized roots.** The consumer work directory (consumer crate and the
  exported snapshot; the Alire pin must resolve to the snapshot inode) and
  toolchain roots derived independently from `command -v`. A root must
  exist, provide an executable `bin/gnat` or `bin/gprbuild` whose `bin` is
  on the consumer PATH by identity, and contain neither HOME, the checkout
  nor the consumer — rejecting HOME, the Alire cache or `toolchains/` itself.
- **Checkout prohibition** by spelling and identity in GPR project files,
  directories, path attributes and search paths; include and library
  switches; every absolute token of the build log and loader evidence,
  including `@loader_path`, `@executable_path` and `$ORIGIN` entries
  resolved from the object that carries them; search and loader environment
  variables and tool PATH entries. `--checkout` is repeatable, so a
  disposable qualification clone and the development tree are both
  prohibited. Runner metadata remains recorded, not rejected.
- **Consumer qualification.** Roots are de-duplicated; `--alire` is passed;
  `work.txt` and `toolchains.txt` are retained; ELF linkage carries object
  headers for `$ORIGIN`. `CORE_CONSUMER_PROHIBITED` adds checkouts.
  `CORE_CONSUMER_WITHDRAW_CHECKOUT=1` renames the checkout aside right after
  `git archive` and restores it (same inode) before verification, so `alr
  init`, `with`, resolution, build, `printenv`, GPRinspect and the run happen
  with the source tree unavailable. The rolling lane now uses it.

### Regression tests

[`test_verify_alire_consumer_isolation.py`](../scripts/test_verify_alire_consumer_isolation.py)
now has 69 controls (from 20). Each builds real directory trees and calls the
production `verify()` (or the CLI); the volume class is probed by creating
`CaseProbe` and comparing the inode of `caseprobe` — nothing is mocked.
`CORE_REQUIRE_FILESYSTEM_CONTROLS` turns an unavailable class into a failure
instead of a skip.

| Class | Positive | Negative |
| --- | --- | --- |
| Hosted replay | exact run 50682535330 evidence accepted on a case-insensitive volume | same evidence rejected with the hosted message on a case-sensitive volume; `/users/…` checkout spelling added to linkage rejected |
| Case-insensitive | GPRinspect `/users` vs PATH `/Users` toolchain; lowercase root argument | alternate-case checkout in Source_Dirs and LIBRARY_PATH |
| Case-sensitive | case-distinct checkout name is a different directory | case-distinct toolchain directory with its own `bin/gnat`; lowercase-spelled (nonexistent) toolchain |
| Symbolic links | link into toolchain; toolchain root given as a link | link into checkout (Source_Dirs, search path, linkage); snapshot replaced by link; checkout given as a link; dangling link |
| Normalization | `bin/../lib/./gcc//…`, `./obj/../obj/…` | `..` escape from toolchain; `..` into checkout (attribute, `$ORIGIN`); `./`/`//` checkout spelling; `..` after a missing component |
| Containment | Linux layout, six projects | `-shadow` toolchain and `x` consumer siblings; missing path outside roots; project outside consumer; HOME, Alire cache, `toolchains/`, off-PATH or in-checkout root; overlap; second prohibited checkout |
| Evidence | R1 runner-metadata and sibling-prefix controls | missing project file, attribute, section or required project; relative search path; missing toolchain or checkout; wrong runtime version; wrong or missing OpenCV Core linkage; all R1 negatives |

Platform classes run on the applicable hosted platform: the rolling macOS
lane gains **macOS filesystem identity regression controls** (default
case-insensitive APFS plus an unprivileged `hdiutil` **Case-sensitive APFS**
image, personalities logged, all three classes required) and Release entry
point gains **Linux consumer isolation filesystem identity controls**
(case-sensitive and symlink classes required).

### Local qualification (Linux x86-64, R2 commit `a51c1cfb…`)

| Gate | Result |
| --- | --- |
| Isolation suite, `/tmp` ext4 only | 63 pass, 6 case-insensitive skips |
| Isolation suite, real exFAT loop volume + ext4, all classes required | **69/69** |
| Hosted replay, R1 verifier | rejected on exFAT and ext4 (reproduces hosted failure) |
| Hosted replay, R2 verifier | **accepted on exFAT**, rejected on ext4 |
| External Alire consumer, Debian `libopencv-dev` 4.10 | PASS — `OpenCV 4.10.0`, `.so.410` |
| External Alire consumer, upstream 5.1.0 via pkg-config | PASS — `OpenCV 5.1.0`, `.so.501` † |
| Real-evidence mutations (5.1) | rejected: link into development tree, `..` CPATH into it, runtime 5.0.0 |
| Rolling / baseline verifier suites | 21/21, 14/14 |
| `scripts/test_*.py` (documentation enhancer Python) | 360 OK; 6 skips are the case-insensitive controls on ext4, run above on exFAT |
| `sh -n`/`dash -n`, workflow YAML parse, `git diff --check` | pass |

Both consumers ran from a disposable `git clone --no-hardlinks` of the exact
commit, withdrawn (renamed) during the run and prohibited together with the
development worktree and main checkout. Inside an unprivileged user/mount
namespace both development trees were additionally overmounted with empty
tmpfs, so the development source tree was unavailable throughout; no other
worktree was renamed or disturbed.

† As in R1, Debian packages only 4.10, so Alire reports `opencv=4.10.0`; the
verifier confirmed the 5.1 soname and runtime. Alire's own resolution to 5.1
is qualified by the hosted rolling lane.

### Reused versus rerun

`git diff 052b38b a51c1cf` touches only the two consumer scripts, their test,
the workflow and the new evidence directory. Nothing under `src/`, `cpp/`,
`tests/`, `config/`, `containers/`, the GPR files, `alire.toml` or any
authored or pinned documentation input changed. **Reused** from R1: AUnit
2,066/2,066 (4.10, 5.0, 5.1), native and actual-shim probes, ASan/UBSan,
OpenCL controls, the 626-symbol export hash, validation-boundary review,
GNATdoc generation and requalification, audit and portable-scope checks.
**Rerun**: everything exercising a changed file — isolation suite, both
external consumers, verifier suites, script suite, shell/YAML/diff checks.
The production shim is untouched: **no public semantic validation is
duplicated in the C++ shim** (R1 review stands).

### Remaining limitations

- Local case-insensitive controls used exFAT; APFS case-insensitive and
  case-sensitive controls are hosted-only (macOS lane).
- Local consumers resolve Debian `opencv=4.10.0`; Alire resolution to
  Homebrew `opencv` 5.1 is hosted-only.
- R1 limitations (OpenCL Float16 min/max, single accelerator, MacPorts and
  MSYS2) are unchanged.

## R3 — historical homepage browser parity

Hosted `Ada API Documentation` [run 50694597117][r3-failure] on `26c20e0d…`
failed at `scripts/test_gnatdoc_landing_browser.cjs:182` with 197,469 changed
pixels outside the Ada example. The comparison rendered the authenticated
historical homepage (`index.html` `3b859c15…`, run 41163519341) against the
candidate unchanged, even though the support-range sentence had been changed
under the R1 authorization (Finding 5). The new sentence wraps onto one more
line and moves everything below it. The byte-level gate in
`compare_core_doc_examples.py` already applied the same authorization; only the
browser gate did not.

### Correction

The only change is in `test_gnatdoc_landing_browser.cjs`:

- The pinned R1 record (`core-compat-510-001-r1-requalification.json`,
  `0d9d2e20…`) is loaded and checked against its hash.
- The served historical homepage must hash to the record's
  `authored["docs/index.html"].before` (`3b859c15…`).
- It must contain exactly one copy of `landing.before`.
- That sentence is replaced by `landing.after` in an independent in-memory
  copy, which must then hash to the reviewed successor `ae5ebdca…`.
- The browser renders this copy by fulfilling the `before` navigation with it.
  The historical files and archive are never written, and a second fetch
  proves the served artifact is unchanged.
- The `before` comparison still requires 0 pixels changed outside the
  authorized Ada example and deep-equal layout metrics. There are no new
  exclusions or tolerances.
- The original/after, missing-rules and unauthorized-CSS controls are
  unchanged.

### New negative controls

Transform controls (pure, every configuration):

- Modified historical input is rejected by its identity check.
- Successor text that differs from the reviewed text is rejected by its
  successor hash.
- An ambiguous (duplicated) predecessor sentence is rejected.

Rendered controls, applied on top of the authorized copy:

| Control | Change | Pixels outside the example (1280 / 390) |
| --- | --- | --- |
| Unauthorized text | `4.1 through 5.1` → `5.2` | 58 / 61 |
| Unauthorized layout | one extra paragraph | ≥ 253,903 / ≥ 131,050 |

The layout control also requires the layout metrics to differ.

### Local qualification (Linux x86-64, Playwright 1.64.1 Chromium)

- Fresh `generate_docs.sh`, then `compare_core_doc_examples.py`: 11 authorized
  changes, 198 byte-identical resources. The historical archive (`23d77064…`)
  and `index.html` (`3b859c15…`) are unchanged after the runs.
- Landing gate with `DOC_BEFORE_URL`: all 8 width × scheme × JavaScript
  configurations pass, with 0 historical pixels outside the example and equal
  layout metrics.
- The navigation, symbols, search, cross-origin, oracle, migration, guides and
  examples browser suites all pass.
- The complete documentation Python suite passes: 360 tests, OK, 6 skipped.

### Reused versus rerun

No production source, shim, AUnit test, Alire consumer verification, Homebrew
provisioning, workflow, or authored or pinned documentation input changed.
All R1/R2 compatibility qualification is reused. The production shim is
untouched, so **no public semantic validation is duplicated in the C++ shim**
(the R1 review stands). The Pages-prefix source browser gate does not use the
landing script. It was not rerun locally and is covered by the hosted run.

[r3-failure]: https://github.com/zackboll/opencv_core_ada/actions/runs/50694597117/job/156429378284
[r2-run]: https://github.com/zackboll/opencv_core_ada/actions/runs/50682535330



[r1-run]: https://github.com/zackboll/opencv_core_ada/actions/runs/50656954513
[replay]: https://github.com/zackboll/opencv_core_ada/actions/runs/50552741678/job/155985272204
[main-run]: https://github.com/zackboll/opencv_core_ada/actions/runs/50583294014
