# CORE-CI-VERSION-001 — macOS OpenCV baseline

The [compatibility policy](../README.md#opencv-compatibility) covers OpenCV
**4.1 through 5.0**. OpenCV 5.1 is not yet qualified. The macOS ARM64 job selects
`5.0.0_12` from the last green job instead of the latest Homebrew formula.
No binding, tests, consumers, or sanitizer controls changed.

## Environment comparison

| Item | [Green main job][green] | [Failed PR #105 job][failed] |
| --- | --- | --- |
| Source | `b4253d4af31f0bacd6c6e2828d4657a9842cb71e` | `73e72de9c5fb0819ee46d7a03f348a0828780b30` |
| `macos-26-arm64` image | `20261026.0455.2` | `20261215.0569.1` |
| macOS | 26.6.2 (`25G83`) | 26.7.3 (`25G342`) |
| Homebrew (runner inventory) | [7.0.11][green-image] | [7.0.21][failed-image] |
| Homebrew/core metadata commit | `7e39c20430085fe55b8891a643e466961f3ed8c9` | `1aef07f8188e2e4973a3ed52f013ed0c611ce4cf` |
| OpenCV `arm64_tahoe` | `5.0.0_12` (`opencv5=5.0.0`) | `5.1.0_5` (`opencv5=5.1.0`) |
| TBB / hwloc / OpenBLAS | `2023.1.0` (bottle rebuild 1) / `2.15.0` / `0.3.34` | `2023.2.0` / `2.16.0` / `0.3.34` |
| Apple toolchain | Xcode 26.6 (17F113), Clang 21.0.0 (`clang-2100.1.1.101`), macOS 26.5 SDK | Same |
| Ada toolchain | Alire 2.1.1, GNAT 16.1.0 (`gnat_native_16.1.0_657cf254`), GPRbuild crate 26.0.1 (binary 26.0.0, 2026-04-15) | Same |
| `setup-alire@latest` | `1ff7d9224297858cc9ecce29b08bc6109f93e49a` | `7722fe52c9265b4b20b97e21872cf88cf697d249` |
| AUnit | 2,054/2,054 passed | 2,041/2,054 passed, 11 assertion failures, 2 errors |

PR #105 leaves the compatibility workflow, production sources, build inputs,
compatibility scripts and test crate byte-identical to `main`. The
[unchanged-main dispatch][replay] independently reproduced all 13 named cases
and the 2,041 / 11 / 2 result on the same runner image, macOS build, OpenCV
`5.1.0_5`, TBB, hwloc, Apple Clang/SDK and GNAT/GPRbuild versions as the failed
PR job. The [Debian OpenCV 5.0 job][linux] passed on the PR head. This rules out
a PR #105 code regression. The different macOS builds and bottle dependencies
of the original green and failed jobs do not isolate every native difference.

## All 13 cases

Source comparison: OpenCV [5.0.0][v50] versus [5.1.0][v51]. Each row describes
the first assertion or exception reached, not all affected subcases.

| Case | Observed failure and attribution |
| --- | --- |
| Convert destination Mat empty | `convert_destination_tests.adb:274`: empty output shape. Native `Mat::convertTo` now uses the source `MatShape` on empty input, rather than forcing 2-D `size()` for rank ≤ 2. |
| Normalize destination Mat empty metadata | `normalize_destination_tests.adb:463`: empty shape/type recreation. Native unmasked `normalize` delegates to the changed `Mat::convertTo`. |
| Normalize destination UMat Float16 compatibility | `normalize_destination_tests.adb:528`: empty half metadata. The shim releases empty half UMat for norms other than MinMax; MinMax goes to native normalize and can reach the changed conversion. The exact failing subcase/backend is not logged. |
| Multiply destination Mat empty parity | `multiply_destination_tests.adb:542`: output rank. 5.1's new arithmetic engine releases on empty input, recreating only with explicit `dtype`. Separate that native branch from the existing shim's mixed-empty helper in follow-up probes. |
| Minimum destination Mat empty parity | `min_max_destination_tests.adb:704`: output rank. The native Mat overload moved from `binary_op` to the new engine, which releases without recreating for implicit depth. |
| Minimum destination Mat OpenCL disabled | Same rank assertion with OpenCL disabled; enabled OpenCL is not required to trigger it. |
| Maximum destination Mat empty parity | Same rank assertion and upstream transition as Minimum. |
| Maximum destination Mat OpenCL disabled | Same rank assertion with OpenCL disabled. |
| Mat Float16 Abs_Diff symmetry and signed zero | `mat_arithmetic_tests.adb:82`: `0x0000` versus `0x8000` for reversed operands. The shim delegates half absdiff on 5.x. The new native `EwAbsdiff` scalar comparison/subtraction can be operand-order-dependent at signed zero; the SIMD path uses `v_absdiff`. Confirm the executed kernel and scalar/SIMD behavior. |
| Reduce empty and invalid depth combinations | `mat_reduction_tests.adb:275`: empty shape/default depth. Native `reduce` now sends every empty input through `convertTo`, not just rank-zero inputs. The assertion does not implicate invalid-depth handling. |
| UMat sqrt special values | `umat_math_tests.adb:161`: a negative input did not yield NaN. The nonempty shim path delegates to native `sqrt`; 5.1 UMat routes through `pow(0.5)`, whose CPU fallback changed. The operand, bits, and backend are not logged; no CPU/OpenCL/toolchain attribution is proven. |
| Insert channel Extract round trip and empty behavior | Native 5.1 `mixChannels` now rejects empty arrays (`channels.cpp:118`), matching the translated OpenCV exception. |
| Copy_Make_Border empty Mat behavior | Native 5.1 `copyMakeBorder` now rejects an empty source (`copy.cpp:1247`), matching the translated OpenCV exception. |

## Acquisition and qualification

[`install_macos_opencv_baseline.sh`](../scripts/install_macos_opencv_baseline.sh)
pins the SHA-256 of the exact ARM64 Tahoe bottle for each of OpenCV, TBB,
hwloc, and OpenBLAS. OpenCV, TBB, and hwloc digests match the green job's
[sanitizer metadata artifact][green-artifact] and the immutable Homebrew/core
[OpenCV][formula], [TBB][tbb] and [hwloc][hwloc] formulas. The OpenBLAS bottle
matches the green job's installed version and is pinned to the same snapshot's
[formula][openblas]. All four GHCR downloads were verified before submission,
including the expected package/version paths. This is digest verification
against upstream metadata, not signature verification. Homebrew still provisions
OpenBLAS's own dependencies; this is not an immutable runner image.

The workflow requires `opencv5=5.0.0`, the pinned prefix, and the `500` dylib
link in the production shim. It retains the full AUnit suite, linker and ABI
checks, installed and relocated consumer, actual-shim and independent ASan/UBSan
controls, and relocatable library smoke test. Hosted qualification must pass
before treating the baseline as restored.

## Follow-up: CORE-COMPAT-510-001

Qualify 5.1 on the same ARM64 runner and toolchain with pinned 5.0 and 5.1
acquisitions. Compare direct native C++ calls with Ada/shim calls and capture
empty rank, extents, depth, channels, destination ownership and alias survival.
For half Abs_Diff and UMat sqrt capture result bits, optimized and unoptimized
CPU paths, and active and disabled OpenCL. Compare Linux native probes to
separate portable release changes from ARM64 dispatch. Decide explicitly which
Ada contracts to preserve before changing any expectations; review ABI safety
and run full compatibility, consumer, and sanitizer qualification before
extending the supported range.

## R1 — enforce all four pins after provisioning

The six PR workflows passed on reviewed head
`92f8fed195ce1d445947066e71fe42ddf45bd2a5`, including 2,054/2,054 AUnit tests
with no failed assertions or unexpected errors on the [reviewed macOS job][r1-job].
That result is not evidence of an exact four-package baseline. Homebrew 7.0.21
logged `Upgrading tbb dependency: hwloc (2.15.0 -> 2.16.0)` after the original
hwloc check. The final inventory reported both versions and the [sanitizer
artifact][r1-artifact] records `linked_keg: 2.16.0` for hwloc. Disabling Homebrew
auto-update did not stop the dependency solver from using its current catalog.
The original compiler probe also let Alire install the latest OpenCV before
baseline provisioning, while synchronizing system packages during `alr exec`.

R1 provisions before Alire setup and workspace synchronization. It verifies
all four archive digests and their package paths using the shared
[bottle manifest](../scripts/macos_opencv_baseline_bottles.txt). The installer
removes runner-provided copies, disables uninstall autoremove, installs the
unpinned GCC/libomp/pkgconf prerequisites first, and uses `brew pin` on each
poured keg. Normal dependency resolution remains enabled for the prerequisites,
OpenBLAS and hwloc. The unsupported `brew install --ignore-dependencies` is
limited to pouring the two historical TBB and OpenCV archives: the current
catalog would replace or reject historical hwloc for TBB, and this Core-only
job does not need the other OpenCV modules' dependencies. Removing any existing
baseline formulas uses `brew uninstall --ignore-dependencies --force` only on
this disposable runner, to allow replacement of kegs used by other runner
packages. There is no global bypass of installed-dependent linkage checks.

The [verifier](../scripts/verify_macos_opencv_baseline.py) requires exactly one
installed and pinned version per formula, confirms each active `opt` path
resolves into the exact Cellar keg, checks the actual `opencv5.pc` file and
version, and validates Mach-O linkage and physical targets: production shim →
OpenCV Core → TBB and OpenBLAS; TBB binding → hwloc; and the allocator aliases
used by the sanitizer probes. It verifies the expected OpenBLAS GCC/libomp
links and that they resolve within their active Homebrew kegs; GCC and libomp
are not themselves version-pinned. The workflow repeats verification after the
Alire linker probe, library build, AUnit, installed/relocated consumers, and
all macOS gates. The verifier logs the inventory and resolved paths and fails
on mismatch rather than restoring the pins and hiding drift.

Local validation covers workflow and shell syntax, all four bottle digests
against immutable Homebrew formula metadata, and verifier regression tests
using command fixtures and real symlinks. The regressions include the exact
late hwloc upgrade pattern, missing/wrong/competing kegs, wrong active links,
wrong pkg-config resolution and wrong library paths or Mach-O versions.
Native installation, loader behavior and the full macOS suite must be checked
on the corrected hosted head; the historical green result does not carry over.

[r1-job]: https://github.com/zackboll/opencv_core_ada/actions/runs/50553527885/job/155987715288
[r1-artifact]: https://github.com/zackboll/opencv_core_ada/actions/runs/50553527885/artifacts/17335479492



[green]: https://github.com/zackboll/opencv_core_ada/actions/runs/41549115034/job/125631909647
[failed]: https://github.com/zackboll/opencv_core_ada/actions/runs/50545565422/job/155962849583
[replay]: https://github.com/zackboll/opencv_core_ada/actions/runs/50552741678/job/155985272204
[linux]: https://github.com/zackboll/opencv_core_ada/actions/runs/50545565422/job/155962849517
[green-image]: https://github.com/actions/runner-images/tree/macos-26-arm64%2F20261026.0455/images/macos
[failed-image]: https://github.com/actions/runner-images/tree/macos-26-arm64%2F20261215.0569/images/macos
[green-artifact]: https://github.com/zackboll/opencv_core_ada/actions/runs/41549115034/artifacts/13191565295
[formula]: https://github.com/Homebrew/homebrew-core/blob/7e39c20430085fe55b8891a643e466961f3ed8c9/Formula/o/opencv.rb
[tbb]: https://github.com/Homebrew/homebrew-core/blob/7e39c20430085fe55b8891a643e466961f3ed8c9/Formula/t/tbb.rb
[hwloc]: https://github.com/Homebrew/homebrew-core/blob/7e39c20430085fe55b8891a643e466961f3ed8c9/Formula/h/hwloc.rb
[openblas]: https://github.com/Homebrew/homebrew-core/blob/7e39c20430085fe55b8891a643e466961f3ed8c9/Formula/o/openblas.rb
[v50]: https://github.com/opencv/opencv/tree/40738fb16ceddb5fb3fea747585f7ce6abb0605b/modules/core/src
[v51]: https://github.com/opencv/opencv/tree/e4f78fbcf1a773fbed69e14500e8b734963eb585/modules/core/src
