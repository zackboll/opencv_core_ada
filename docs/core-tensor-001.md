# CORE-TENSOR-001 — N-dimensional transpose, flip and broadcast

`OpenCV.Core.Tensors` exposes three native OpenCV operations on Mats of any
rank: `Transpose_ND`, `Flip_ND` and `Broadcast`. The branch starts at
`origin/main` and uses nothing from PRs #108, #109, #111 or #112.

## Native API inventory

Sources: `core.hpp` and `matrix_transform.cpp` of the tags
[4.1.0](https://github.com/opencv/opencv/blob/4.1.0/modules/core/include/opencv2/core.hpp),
[4.6.0](https://github.com/opencv/opencv/blob/4.6.0/modules/core/src/matrix_transform.cpp),
[4.10.0](https://github.com/opencv/opencv/blob/4.10.0/modules/core/src/matrix_transform.cpp),
[5.0.0](https://github.com/opencv/opencv/blob/5.0.0/modules/core/src/matrix_transform.cpp) and
[5.1.0](https://github.com/opencv/opencv/blob/5.1.0/modules/core/src/matrix_transform.cpp).
The headers of 4.7, 4.8 and 4.9 were read to find the first release of each
operation. Behavior was run only on the five qualified releases.

| | `transposeND` | `flipND` | `broadcast` |
| --- | --- | --- | --- |
| First declared | 4.6 | 4.7 | 4.9 |
| 4.1 | absent | absent | absent |
| 4.6 | present | absent | absent |
| 4.10, 5.0 | present | present | present |
| 5.1 | deprecated name for `transpose` with an order | present | present |
| Channels | one; any from 5.1 | any | one |
| Non-continuous source | rejected; accepted from 5.1 | accepted | rejected |
| Depths probed | all eight | all eight | all eight |
| Result | new continuous storage | new continuous storage | new continuous storage |

Other observed behavior:

| Case | 4.6 | 4.10 | 5.0 | 5.1 |
| --- | --- | --- | --- | --- |
| `transposeND`, zero extent, null data | exception | exception | exception | empty result |
| `transposeND`, zero extent, allocated data, identity order | **SIGFPE** | **SIGFPE** | **SIGFPE** | empty result |
| `transposeND` in place | exception | exception | exception | correct |
| `flipND`, zero extent | – | released, rank 0 | shape kept | shape kept |
| `broadcast` expansion to a target ending in 1 | – | assertion | correct | correct |
| `broadcast` of one element to a zero extent | – | **SIGSEGV** | empty result | empty result |
| `broadcast` of one element to extent -1 | – | exception | **Mat with extent -1** | **Mat with extent -1** |

The trailing-1 assertion is still in the 4.11, 4.12 and 4.13 sources.

## Public API

| Declaration | Purpose |
| --- | --- |
| `Axis_Number` | Axis counted from 1, as in `Extent`; translated to the native 0-based axis |
| `Axis_Permutation` | Element I names the source axis that becomes result axis I |
| `Capability`, `Is_Available` | Version-dependent features; callable on every release |
| `Transpose_ND (Self, Permutation)` | Reorders the axes |
| `Flip_ND (Self, Axis)` | Reverses one axis |
| `Broadcast (Self, Target)` | Expands to a `Dimension_Array` shape |

- **Capabilities.** `Transposition` (4.6), `Axis_Reversal` (4.7),
  `Broadcasting` (4.9) and `General_Transposition` (5.1: multi-channel and
  non-continuous Mats). They describe the OpenCV headers the shim was built
  with. An unavailable operation raises `OpenCV_Error`; there is no
  substitute algorithm.
- **Broadcasting rules.** Shapes are aligned at the last axis. Each source
  extent must be 1 or equal the target extent. Missing leading axes count as 1.
- **Ownership.** Every result has its own storage, including identity
  requests. No native operation returns a view.
- **Rejected in Ada.** Empty Mats, wrong permutation length, repeated or
  out-of-range axes, unsupported layouts, targets of fewer than 2 or more than
  32 dimensions, zero extents and incompatible shapes.

[`tests/probes/tensor_example.adb`](../tests/probes/tensor_example.adb) is a
compilable example.

## C ABI

Four functions are added: `opencv_core_tensor_available`,
`opencv_core_mat_transpose_nd`, `opencv_core_mat_flip_nd` and
`opencv_core_mat_broadcast`. No existing function, type or public Ada
declaration changed.

### Validation boundary

The shim repeats three conditions that Ada also checks, for safety:

| Condition | Why it stays in the shim |
| --- | --- |
| Source is not empty | SIGFPE in `transposeND` before 5.1; indexing of a released Mat in `flipND` before 5.0 |
| Target extents are positive | SIGSEGV on 4.10; a Mat with a negative extent on 5.x |
| Permutation and target length limits | They bound reads from the caller's buffer and writes to fixed native shape tables, which hold 10 dimensions on OpenCV 5 |

These checks exist only in the shim, because they protect native arithmetic or
memory: null pointers, a target of at most 2**31 - 1 elements, the byte count,
a negative flip axis, and before 5.1 the product of the extents ahead of the
flip axis. They run before the native operation allocates its result.
Permutation validity, shape compatibility, channels and continuity are left to
Ada and to OpenCV.

## Identities

| Item | Commit | Tree |
| --- | --- | --- |
| Starting `origin/main` (PR #107) and test baseline | `7f87dd9b2d39d381c92c06596c75243b47123a19` | `e91ce4b63c2d9688eecc0bcdb3c8710b0ac7ec37` |
| `origin/main` merged into the branch (PR #110) | `a7c2482c7824fecd62926c3dad81283549dbb3d7` | `68f5bbd44fe71a0a84e4446dcbcf3a62d699bb0f` |
| Candidate A: GNAT 16 lanes, probes, audits, Alire consumers, documentation | `187da07a7ee4c2633742b7deb4cab98588433527` | `f1dec77d16646cbdd900ba678c63e8a61f996cec` |
| Candidate B: GNAT 12 lanes, installed consumers | `c94bdd6b01cec84fc4bdfa7a4816c61fd538b2ca` | `fc1993730d86ae6bae213f815e9b158f0e5aecf0` |

B differs from A only in `tests/installed_mat_consumer.adb`. Its new code used
bracket aggregates, which GNAT 12 rejects in its default Ada 2012 mode. The
library, shim and test suite are identical, so the results for A were kept.

PR #110 merged while this branch was being qualified, and both candidates
include it. It changes only documentation tooling, so the test baseline
remains valid: `src`, `cpp`, `tests`, `containers`, the workflows and the
library projects are the same in both main commits. The commit that adds this
record is identified in the pull request.

## Qualification

### Test suite

The suite has 2,078 tests, 12 of them new. On releases that lack an operation,
the new tests check that it raises `OpenCV_Error`. Every profile was built with
forced recompilation or in a fresh clone.

| Compiler and profile | 4.1 | 4.6 | 4.10 | 5.0 | 5.1 |
| --- | --- | --- | --- | --- | --- |
| GNAT 16.1, default | pass | pass | pass | pass | pass |
| GNAT 16.1, release | pass | pass | pass | pass | pass |
| GNAT 16.1, development with `-O2` | E | E | E | E | E |
| GNAT 16.1, `-O0 -gnatVa` | E | E | E | E | E |
| GNAT 12.2, default | pass | pass | pass | pass | pass |
| GNAT 12.2, `-O2` | pass | pass | pass | pass | pass |
| GNAT 12.2, `-O0 -gnatVa` | E | E | E | E | E |

GNAT 12.2 with OpenCV 4.6 is a native Debian 12 environment. The other GNAT 12
lanes run the Debian 12 compiler inside the matching OpenCV image. The baseline
runs used for comparison were made on the exact baseline commit during
CORE-DEPTH-001; they were not repeated.

**E is not a pass.** In those runs 2,068 tests succeed and 10 raise
`Constraint_Error` on special floating-point values. The baseline has the same
10 errors, with the same test names, exceptions and source locations. None of
the new tests is among them.

### Probes, ABI and layout

| Gate | 4.1 | 4.6 | 4.10 | 5.0 | 5.1 |
| --- | --- | --- | --- | --- | --- |
| Native probe: correct results / wrong results | absent | 52 / 0 | 137 / 0 | 140 / 0 | 148 / 0 |
| Shim probe checks, plain and with ASan/UBSan | 35 | 69 | 118 | 118 | 119 |
| `tensor_example` | pass | pass | pass | pass | pass |
| Layout controls (GNAT 16) | pass | pass | pass | pass | pass |
| Installed and relocated consumers, GNAT 16 and GNAT 12 | pass | pass | pass | pass | pass |

All shim checks passed. The shim exports 630 functions: the 626 of the baseline
and the four listed above. The builds gave no compiler warnings.

### Audits and independent Alire consumers

| Gate | Candidate | Baseline |
| --- | --- | --- |
| API audit with `--allow-incomplete` | pass | pass |
| Portable scope check | pass | pass |
| `tests/coverage` (101 tests, 1 skipped) | pass | pass |
| Strict API audit | **fails** | fails, identical output |
| `--check-discovery` | **fails** | fails, identical output |
| Alire consumer, OpenCV 4.6, 4.10, 5.0, 5.1 | pass | not rerun |
| Alire consumer, OpenCV 4.1 | runs, then **fails** isolation | same failure |

The 4.1 consumer builds and prints `PASS core consumer`. The isolation check
then reads the library name `.so.4.1` as version `4` and rejects it, so 4.1
isolation is not certified.

### Documentation

GNATdoc 26.0.0 reports 0 warnings, 0 added and 0 removed.

**Publication is blocked.** `scripts/generate_docs.sh` stops at the protected
inventory check, `public source inventory changed`. The new package makes 196
public specifications and 168 bodies; 195 and 167 are authorized. No pin was
changed and the later publication gates did not run. A reviewed
requalification with the pinned enhancer 0.1.10 is needed.

## Remaining gaps

- **UMat.** Only Mat is supported. UMat behavior was not examined.
- **Ranks above 10.** The Ada tests stop at rank 10 for transposition and rank
  5 for flips and broadcasts. A separate sanitized run of the shim, not part
  of CI, passed at ranks 10, 11 and 32 on 4.10. It passed at rank 10 on 5.0
  and 5.1, where broadcast targets of rank 11 and 32 were rejected.
- **Releases between the qualified ones.** The 4.7 and 4.9 thresholds come
  from the headers; no 4.7, 4.8 or 4.9 build was run.
- **Flip extent guard.** The check on the extents ahead of the flip axis needs
  a Mat of more than 2**31 - 1 elements to trigger, so no test reaches it.
- **OpenCV itself is not instrumented.** ASan and UBSan cover the shim and the
  probe code, linked with ordinary OpenCV libraries.
- **Coverage inventory.** `docs/core-api-coverage.json` is a protected
  snapshot and still lists these operations as missing. It was not edited.
- **New OpenCV 5 depths.** PR #112 adds them; they are not covered here.
- **SPARK.** No proof was attempted: the package works on controlled Mats and
  calls foreign code.
