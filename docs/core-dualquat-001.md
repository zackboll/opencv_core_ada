# CORE-DUALQUAT-001 — native dual quaternion audit

**Status: audit and dimensional proof of concept only.** No binding API, new
C ABI symbol, qualification claim or pull request yet.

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
