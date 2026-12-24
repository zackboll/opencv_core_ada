# Publication limitation: formal packages (CORE-QUAT-001-R2)

This is separate from the
[Float64 matrix instance blocker](enhancer-0.1.10-blocker.md). Both remain.

GNATdoc 26.0.0 documents `Generic_Matrix_Vector_Products` and
`Generic_Quaternions`, including their nested packages, with zero warnings.
Publication cannot process them, because they declare formal packages
(`with package Matrices is new ...`).

## 1. Repository source index

`scripts/link_gnatdoc_types.py`, `Source.__init__`, names a specification
after the first `package X is` in the file. For both new files that is the
formal `Matrices`, so `scripts/stage_gnatdoc_sources.py` stops with
`duplicate source package`. On the R1 baseline it stopped later, at
`public source inventory changed`.

## 2. ada-gnatdoc-enhancer v0.1.10

`generic_instances.discover` treats any `package X is new` in a specification
as an instantiation and then requires the whole file to be one. The
[reproduction](enhancer-0.1.10-formal-package-repro.py) reports
`unsupported complete generic instantiation/context` for both packages.

The open upstream correction for the matrix instance,
ada-gnatdoc-enhancer#58 at `40837bbf`, does not change that test (read from
its diff; not run).

## Deferred work

- Make the source index skip generic formal parts, with positive and negative
  tests.
- Ask upstream to treat formal packages as formals, not instances.
- Then include these packages in the successor requalification already
  deferred for the matrix instance: source inventory, search, navigation,
  accounting and configuration pin.

No gate, pin or documentation script was changed.
