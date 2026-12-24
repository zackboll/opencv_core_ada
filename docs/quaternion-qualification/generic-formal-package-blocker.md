# Publication limitation: formal packages (CORE-QUAT-001-R2)

This is separate from the
[Float64 matrix instance blocker](enhancer-0.1.10-blocker.md). Both remain.

GNATdoc 26.0.0 documents `Generic_Matrix_Vector_Products` and
`Generic_Quaternions`, including their nested packages, with zero warnings.
Publication cannot process them, because they declare formal packages
(`with package Matrices is new ...`).

## Corrected: formal packages in the source index

`scripts/link_gnatdoc_types.py` named a specification after the first
`package X is` in the file. For both new files that was the formal `Matrices`,
so staging stopped with `duplicate source package`. Formal packages are now
skipped and recorded as generic formals; `scripts/validate_docs.py` uses the
same rule, which also ignores usage examples in comments. Genuine duplicate
declarations are still rejected. Seven regression tests cover this, and all
197 R1 specifications parse exactly as before.

## Remaining failure: not attributable to the enhancer alone

`generate_docs.sh` now stops where it does on the R1 baseline, at
`public source inventory changed`: Core's own pin of 195 specifications (R1
has 197, this revision 199). The pin is unchanged. It can only move with a
reviewed requalification.

Behind that pin, Core's own tooling cannot yet process the native output
([reproduction](local-index-gaps.py)). These are not upstream defects:

| Native declarations not matched | R1 | R2 |
| --- | --- | --- |
| Operator functions such as `"*"` (not indexed) | 8 | 13 |
| Formal packages of a top-level generic | 0 | 4 |
| Declarations on nested package pages (`Angles`, `Rotations`) | 0 | 9 |

The operator gap dates from R1, where the inventory pin hid it.
`pages_and_targets` rejects the publication on any of these.

## ada-gnatdoc-enhancer v0.1.10

`generic_instances.discover` treats any `package X is new` in a specification
as an instantiation and then requires the whole file to be one. The
[reproduction](enhancer-0.1.10-formal-package-repro.py) reports
`unsupported complete generic instantiation/context` for both packages.

The open upstream correction for the matrix instance,
ada-gnatdoc-enhancer#58 at `40837bbf`, does not change that test (read from
its diff; not run).

## Deferred work

- Index operator functions, formal packages and nested generic packages in
  Core's own tooling, with positive and negative tests.
- Ask upstream to treat formal packages as formals, not instances.
- Then include these packages in the successor requalification already
  deferred for the matrix instance: source inventory, search, navigation,
  accounting and configuration pin.

No gate, pin or documentation script was changed.
