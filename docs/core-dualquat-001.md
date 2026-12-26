# CORE-DUALQUAT-001 — native dual quaternions and rigid transformations

**Status: implementation; qualification in progress.** The native audit below
records the behavior of the unwrapped OpenCV library.

The local branch `feature/core-dualquat-001` starts at the independently verified
head of draft PR #109, branch `corrective/core-affine-001-r2`:

- Commit: `a131c6af727eb633fc77e843277d6a78a09cbdb0`
- Tree: `a748b68f355766ae8745d8ddee3eed65e3f1ff7a`

PRs #108 and #109 and their qualification records are unchanged. The baseline
contains 688 C ABI exports. The inherited validity-profile, Alire consumer and
documentation failures are tracked in the
[affine reconciliation record](core-affine-001-r3-reconciliation.md); this
report does not reclassify or remeasure them.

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
The corresponding compile controls reject velocity coefficients at the
conversion boundary and a time unit at the generic instance. This is not yet
the public interface or a test of the installed Ada library.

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
Its presence is not an enhanced-publication pass. No gate or documentation
campaign was changed, and native GNATdoc has not been run for any new binding.

Native logs are in `/home/zboll/git/opencv/core-dualquat-001-evidence`. The
systemd unit `core-dualquat-001-native.service` had a two-CPU quota, 4 GiB
memory ceiling and 15-minute wall-clock limit. Read the terminal summary with
`tail /home/zboll/git/opencv/core-dualquat-001-evidence/native-summary.log`;
its completion marker is `DUALQUAT_NATIVE_CAMPAIGN_DONE status=0`.
