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

[replay]: https://github.com/zackboll/opencv_core_ada/actions/runs/50552741678/job/155985272204
[main-run]: https://github.com/zackboll/opencv_core_ada/actions/runs/50583294014
