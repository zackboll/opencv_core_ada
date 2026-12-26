# CORE-DUALQUAT-001 — native dual quaternions and rigid transformations

**Status: LOCAL_QUALIFIED_DOCS_BLOCKED.** No new regression was observed in
[the verified builds](#implementation-qualification). This is not an all-green
result: the inherited test and consumer failures below remain failures, and
native documentation generation did not clear the publication gate.

The local branch `feature/core-dualquat-001` starts at the independently verified
head of draft PR #109, branch `corrective/core-affine-001-r2`:

- Commit: `a131c6af727eb633fc77e843277d6a78a09cbdb0`
- Tree: `a748b68f355766ae8745d8ddee3eed65e3f1ff7a`

PRs #108 and #109 and their qualification records are unchanged. The baseline
contains 688 C ABI exports. The inherited validity-profile, Alire consumer and
documentation failures are tracked in the
[affine reconciliation record](core-affine-001-r3-reconciliation.md). The
isolated profile comparison below uses the exact PR #109 head, not a previous
qualification commit or a GitHub merge ref.

## Native availability and coverage

Source of record: the exact lane images' installed `dualquaternion.hpp` and
`dualquaternion.inl.hpp`. The upstream 4.5.1 tag has no DualQuat header. The
header appears at 4.5.2, after
[OpenCV PR #19026](https://github.com/opencv/opencv/pull/19026).

| Lane | Header | Independent native probe | Same probe with ASan/UBSan |
| --- | --- | --- | --- |
| 4.1.0 | Absent | Unavailable path | Unavailable path |
| 4.6.0 | Present | Pass, both precisions | Pass, both precisions |
| 4.10.0 | Present | Pass, both precisions | Pass, both precisions |
| 5.0.0 | Present | Pass, both precisions | Pass, both precisions |
| 5.1.0 | Present | Pass, both precisions | Pass, both precisions |

The 4.6 and 4.10 declaration headers are byte-identical; their inline headers
differ only by three trailing semicolons on constructor definitions. The 5.0
and 5.1 declaration headers differ from 4.10 in their documentation group;
the inline files are byte-identical to 4.10. This comparison does not cover
untested builds or dependencies of `DualQuat`.

| Native surface | Findings for the binding |
| --- | --- |
| Default, eight scalars, `Vec<T, 8>`, `createFromQuat`, real/dual extraction | `DualQuatf` and `DualQuatd` hold real WXYZ followed by dual WXYZ. The default is zero, not the rigid identity. Component access does not check the unit conditions. |
| `createFromAngleAxisTrans`, `createFromPitch` | For rotation `r` and translation `t`, `d = (0,t) * r / 2`. Pitch is a separate screw-parameter interface, not required for rotation-plus-translation construction. |
| `createFromMat`, `createFromAffine3`, `toMat`, `toAffine3` | Source checks input matrix size and element type, but not rigidity or the homogeneous bottom row. Ada should reuse the existing affine API to validate before converting. |
| `getRotation`, `getTranslation`, `inv` | Unit overloads trust the caller. Translation is the vector part of `2*d*inverse(r)`. No native point-transform member exists; reuse affine and rotation operations. |
| Arithmetic | Non-mutating add, subtract, negate, multiply, scalar multiply and scalar divide are available. `A*B` applies `B` first for rigid transforms. No need for in-place or scalar add/subtract overloads. |
| `conjugate`, `norm`, `normalize` | Native conjugation conjugates each quaternion. Native norm returns a dual number, carried in the real and dual scalar slots. Normalization rescales both parts and removes the dual component parallel to the real part. |
| `sclerp`, `dqblend` | Binary paths align signs by the real quaternion dot product. Both verified with opposite signs. Exact supplied endpoints can be returned by Ada itself. |
| `gdqblend` | The `InputArray` overload writes normalized values through a Mat view unless told to assume unit inputs. The fixed `Vec` overload hard-codes `CV_64FC(8)`, unsuitable for binary32. Recommend deferring generalized blending. |
| Other operations | `dot`, `power`, `exp`, `log`, stream insertion and approximate `operator==` are not required. Native `dot` directly sums real and dual products and is unit-dependent. |

## Numerical observations

- Raw normalization rejects zero and subnormal-only real norms. With two
  maximal real components it silently returned a real part of zero in both
  precisions. Checking only finiteness would miss that failure.
- NaN propagated through normalization; infinity propagated through translation
  extraction; scalar division by zero returned a non-finite value. Extraction
  of a maximal pure translation was finite in both precisions.
- Screw midpoints were finite near zero and just below pi. At the exact half
  turn, rounding gave different signs for the real scalar in binary32 and
  binary64, selecting opposite valid arcs. Do not promise a
  precision-independent path at the tie.

These are observations of the raw library, not proposed Ada contracts. A rigid
private type needs explicit finite, unit and orthogonality checks (or storage
that cannot hold invalid coefficients), including on stream input.

## Dimensional proof of concept

A rigid transform has `||r|| = 1` and `r dot d = 0`. The real quaternion `r` is
dimensionless; all four coefficients of `d`, including its scalar coefficient,
have the dimension of translation. Divide `d` by the physical value of one
translation unit to pass it to OpenCV, and multiply by that unit on the way
back. A dimensionless interpolation weight never carries a translation unit.

`tests/probes/dualquat_dimensions_poc.adb` uses an explicit length unit and
caller-supplied `Vectors` instances in `System.Dim.Generic_Mks`. It compiles
with full code generation for binary32 and binary64 on GNAT 12.2 and 16.1.
The proof-of-concept controls reject velocity coefficients at the conversion
boundary and a time unit at the generic instance. A second group of controls
exercises the public generic itself: accepts the MKS example and rejects a
wrong dual dimension, a time unit, a length-three coefficient package and a
range-constrained floating subtype. All eight controls pass on both GNAT 12.2
and GNAT 16.1.

## Ada interface and invariants

`OpenCV.Core.Dual_Quaternions.Float32` and `.Float64` expose the two native
precisions. The parent package accepts the existing native quaternion and
affine types. `OpenCV.Core.Generic_Dual_Quaternions` uses the caller's existing
quaternion, direction cosine matrix, position vector and affine instances.
Instantiate `Free_Vectors` with the caller's velocity or acceleration instance
for a static change of frame; translation is never applied to those quantities.
Motion of the frame itself is not modeled.

`Dual_Quaternion` is a general pair of coefficients, not a pose. The private
`Rigid_Transform` stores a normalized quaternion and the exact position vector.
Its default is the identity. In the rigid-to-coefficient direction it encodes
`d = (0,t)*r/2`; the inverse conversion checks unit length and orthogonality
and then extracts translation natively. `q` and `-q` are different coefficient
values for the same pose when both parts change sign. A coefficient round trip
is numerical, not necessarily bit-exact. Compose applies the first operand
first; multiplication applies its right operand first. Affine conversion
rejects non-rigid linear parts according to the existing rotation tolerance;
it does not silently project a scale, shear, or reflection into a rotation.

`Sclerp` follows the native screw motion and `Blend` is normalized linear
blending of two poses. Both align the end quaternion to the start hemisphere,
return the stored start at fraction zero and the sign-aligned finish at one.
An exactly half-turn tie does not prescribe a unique path. These operations
check their native output before constructing a rigid map. Generalized
blending, pitch parametrization, exponentiation and logarithms are not bound.

Native norms, normalization and inversion use power-of-two range scaling;
non-finite intermediates or final values that cannot be represented raise
`OpenCV_Error`. The unit check bounds the error in squared norm by `2e-6`
(binary32) or `2e-13` (binary64). The orthogonality check uses the same bound
after scaling the dual part by its largest magnitude. Native translation
units must be positive, finite and equal on the three axes. Underflow and
rounding of the coefficients can lose small quantities; interpolation or
conversion through native coefficients may reject extreme poses even when
the stored typed translation is finite. The generic rejects constrained
floating subtypes and unsupported representations through its matching
quaternion instance; it does not claim to enforce assignments to additional
caller subtypes outside the package.

Streams encode seven native-precision Ada scalars: quaternion WXYZ, then
translation XYZ in application units. This is not a portable wire format;
writer and reader must agree on precision, scalar stream format and units.
`Read` and `Input` reject a nonunit rotation or non-finite component with
`Ada.IO_Exceptions.Data_Error`; truncation raises `End_Error`. `Read` does
not change its target when validation fails. This validation does not require
OpenCV and remains in force with ordinary Ada checks suppressed.

Compilable examples: `tests/probes/dualquat_example.adb` and
`tests/probes/dimensional_dualquat_example.adb`. Build with
`alr -C tests -n exec -- gprbuild -P probes/dualquat_examples.gpr -p`.

## Publication and evidence

Official ada-gnatdoc-enhancer
[v0.1.11](https://github.com/zackboll/ada-gnatdoc-enhancer/releases/tag/v0.1.11)
exists as a non-prerelease with wheel, source archive, checksums and provenance.
Its presence is not an enhanced-publication pass. The unchanged repository
gate still uses v0.1.10. On candidate `c19e969`, GNATdoc 26.0.0 produced 212
HTML pages with zero warnings. The checked-in gate then failed during source
staging: the local declaration index treats the convenience package renames as
nested scopes (`unclosed Ada scope`). The inherited pin and enhancer gaps have
not been requalified. No gate or independent campaign was changed.

The exact source and authentic GNATdoc output, including generated compiler
configuration and the full gate log, are archived with SHA-256 checksums in
`/home/zboll/git/opencv/core-dualquat-001-evidence/publication-c19e969`.

Native logs are in `/home/zboll/git/opencv/core-dualquat-001-evidence`. The
systemd unit `core-dualquat-001-native.service` had a two-CPU quota, 4 GiB
memory ceiling and 15-minute wall-clock limit. Read the terminal summary with
`tail /home/zboll/git/opencv/core-dualquat-001-evidence/native-summary.log`;
its completion marker is `DUALQUAT_NATIVE_CAMPAIGN_DONE status=0`.

## Implementation qualification

- Candidate: `c19e969bb063f2875eafb145f756c1191be6ca52`
- Tree: `605de2d3e14a5df98f64ce57a9e1d270f5943859`
- Example-only correction: `a25194cc56cf7a13ebfda72d1630dfc2f96bd6d8`,
  tree `94010f4c9c47aaf3339dfc85084bdcc3d6790e56`. The first lane run
  correctly failed the example build on an unused `use` clause. The
  corrected example replay passed on all five OpenCV lanes; the 4.1 lane
  explicitly exercised the unavailable path in both examples.
- Additional compile control: `5fbd2f13087458eb920505bd57e9f670b443a2fd`,
  tree `a3172ce94a364a182d5456b76df50193a021ef7d`. No runtime code changed
  in either follow-up.
- Host checked suite: 2,174/2,174. Checkout-free, Alire-free Debian 12
  installed and relocated consumer: pass, including dimensioned round trip.
- Host ABI comparison: 693 exports, all 688 retained, five added. No
  public semantic validation is duplicated in the C++ shim. The new shim
  guards check null pointers and dispatch; range scaling is adaptation of
  native algorithms, not public policy.
- API coverage audit in snapshot mode (`--allow-incomplete`) passed. This
  does not certify exhaustive Core coverage or change the pinned inventory.
- No new SPARK units. The new boundary and stream handling are ordinary Ada;
  GNATprove was not run against them.

### Compatibility gates

Linux x86-64, GNAT 16.1.0. Each lane checkout was at `c19e969` with no
tracked changes. The per-gate exit files agree with the lane summaries.

| OpenCV | Default AUnit | All-family AUnit | Layout | Native + shim, plain and ASan/UBSan | Installed + relocated | Independent Alire |
| --- | ---: | ---: | --- | --- | --- | --- |
| 4.1.0 | 2174/2174 | 2174/2174 | pass | unavailable path, shim pass | pass | **fail (1)** |
| 4.6.0 | 2174/2174 | 2174/2174 | pass | pass | pass | pass |
| 4.10.0 | 2174/2174 | 2174/2174 | pass | pass | pass | **fail (127)** |
| 5.0.0 | 2174/2174 | 2174/2174 | pass | pass | pass | **fail (1)** |
| 5.1.0 | 2174/2174 | 2174/2174 | pass | pass | pass | **fail (1)** |

Both native precisions ran on the four supporting releases. No sanitizer
report appeared. On 4.1, availability and ABI error handling were exercised,
not native dual quaternion arithmetic. The checked-in examples originally
failed on the redundant `use` clause; the successful correction is recorded
separately above. The original host run also exited 1 at this example step,
after its successful AUnit run.

The independent Alire failures match the affine campaign's failure modes.
On 4.1, 5.0 and 5.1 the consumer could not find `opencv.ads` or any of the
other imported Core specs. The newly imported dual quaternion spec was the
only addition to the missing-file lists. On 4.10, the qualification script
could not find `python3` at line 179. The installed-consumer results do not
supersede those failures.

The GNAT 12.2.0 / OpenCV 4.6 production library, bridge, compile controls
and default suite passed (2174/2174). Its original example build exited 4
with the unused clause and size diagnostics. A focused build of the corrected
example in an isolated copy linked and ran both programs successfully; both
library archives were byte-identical to the originals. The original campaign
contained seven dimension controls; the eighth, for the restricted subtype,
was verified separately on both compilers.

### Exact profile comparison

The isolated GNAT 16.1 / OpenCV 4.10 host comparison forced recompilation
with `gprbuild -f`. Both detached checkouts matched the commits and trees
above. The verbose logs show 386 Ada compilations per baseline build and 389
per candidate build, including the dual quaternion units and tests with the
requested switches. The run lists differ only by the five new AUnit cases.

| Profile | Affine `a131c6a` | Candidate `c19e969` | Result |
| --- | ---: | ---: | --- |
| `-O2` | 2169/2169 | 2174/2174 | pass |
| `-O2 -gnatp` | 2167/2169 | 2172/2174 | **one assertion failure, one error** |
| `-gnatVa` | 2159/2169 | 2164/2174 | **ten errors** |

After removing the suite total from the result labels, failure names, kinds
and first two diagnostic lines matched exactly. No new dual quaternion case
failed. The two suppressed-check cases are **Float64 copied row validation
rejects invalid input** (`OpenCV_Error`, negative row) and **Invalid N-D
view shapes are rejected before Process** (the test's unreachable assertion
at `nd_mat_view_tests.adb:1688`). Both rely on checks in the test unit.

The ten `-gnatVa` errors are all `Constraint_Error: invalid data`:

| Source and line | Affected tests |
| --- | --- |
| `opencv-core-float64_access.adb:96` | Magnitude Phase special classifications; Polar special classifications |
| `opencv-core-internal-typed_access.adb:1121` | Mat Float16 Minimum and Maximum special C3; UMat Float16 min max special values |
| `opencv-core-float32_access.adb:137` | N-D extrema native floating specials |
| `opencv-core-sparse-typed_impl.adb:30` | Sparse non-finite extrema; Sparse one-sided extrema boundaries |
| `opencv-core-float32_access.adb:96` | UMat sqrt special values; Compat 5.1 Abs_Diff values unchanged; Compat 5.1 UMat Sqrt negative CPU route |

**Limits of the lane profile logs.** The later per-lane invocations were not
forced rebuilds. After the installed consumer had built Core in development
mode, the GNAT 16 `O2` step only rebound and relinked, and the other two
steps reported the executable up to date. All 15 executions failed with
2164/2174 and the same ten validity diagnostics. On GNAT 12 all three
alternate builds reported up to date and reran the passing default binary.
These are not independent profile results. Only the isolated host builds
above establish the switch-by-switch comparison; there is no independent
GNAT 12 or five-lane alternate-profile matrix for this change.

### ABI and evidence provenance

Re-extraction from the exact baseline archive found 688 C exports. The
isolated candidate, all five compatibility archives and the GNAT 12 archive
had the same 693-symbol set. There were no removals. The additions are:

- `opencv_core_dualquat_available`
- `opencv_core_float32_dualquat_evaluate`
- `opencv_core_float32_dualquat_translation`
- `opencv_core_float64_dualquat_evaluate`
- `opencv_core_float64_dualquat_translation`

There are no per-instance exports. The only files changed after `c19e969`
are the ordinary example, compile controls and this record. The last local
head before this documentation update was
`fc8070850e44b47b27c885596d6dfc9bffd86b01`, tree
`fbf3fb1e6454cc16948a640af7c3c1a0909638ee`.

The original logs remain under `/home/zboll/git/opencv/core-dualquat-001-evidence`.
The lane supervisor ran with an eight-CPU quota, 14 GiB memory limit and
110-minute deadline, at most two lanes at a time. `DUALQUAT_QUALIFICATION_DONE`
and `DUALQUAT_PROFILE_MATRIX_DONE` record completion, not universal success.
The individual results come from:

- `qualification-c19e969bb063f2875eafb145f756c1191be6ca52/` — lane exit files,
  build/test logs, ABI lists, probes, layout and consumer logs;
- `profiles-c19e969bb063f2875eafb145f756c1191be6ca52/` — verbose builds and
  complete baseline and candidate AUnit outputs;
- `examples-a25194cc56cf7a13ebfda72d1630dfc2f96bd6d8/` and
  `gnat12-example-only.RBMHnF/check.log` — corrected examples;
- `debian12-c19e969/artifacts/` — checkout-free consumer evidence;
- `publication-c19e969/` — verified SHA-256 manifest, source archive,
  unmodified native output and failed publication log.
