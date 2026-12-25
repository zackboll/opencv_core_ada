# CORE-QUAT-001 documentation blocker — ada-gnatdoc-enhancer v0.1.10

**Status: BLOCKED pending an officially released and independently qualified
upstream enhancer correction.** Core's documentation gates are unchanged, and
no package is excluded from the documentation.

## Summary

CORE-QUAT-001 adds two public packages:

- `OpenCV.Core.Quaternions`
- `OpenCV.Core.Float64_Matx3x3`, a standalone `Fixed_Matrices` instance that
  is the double-precision counterpart of `OpenCV.Core.Float32_Matx3x3`

GNATdoc 26.0.0 documents both with zero warnings: 199 pristine native API
pages, i.e. the 197 qualified pages plus 2 new ones; of the existing pages
only `api/index.html` changes.

The official enhancer v0.1.10 cannot publish the matrix instance:

1. A generic qualification record that lists only the existing 25 instances
   is rejected, because the enhancer discovers every `is new` instantiation
   of a supported template: `generic instance inventory mismatch
   (missing/additional instances)`.
2. A record that also lists `opencv.core.float64_matx3x3` is rejected while
   rendering the instance summary: `unsupported matrix conversion
   relationship`. In `generic_instances.render()` (v0.1.10 sdist, lines
   219–227), every `Fixed_Matrices` instance must be exactly
   `opencv.core.float32_matx3x3`, 3 × 3, `Float32_Value`, with
   `OpenCV.Core.Float32_Matx3x3_Conversions` as its conversion package.

No qualification-record or configuration input avoids (2). The schema-2
source view, search, navigation and verification all go through the same
qualified-instance inventory, so the publication cannot be generated at all.

## Reproduction

[`enhancer-0.1.10-matrix-instance-repro.py`](enhancer-0.1.10-matrix-instance-repro.py)
uses only the released wheel's library modules and a synthetic four-file
Ada tree. It uses no Core sources, no GNATdoc output and no Core scripts.

```sh
.doc-tools/enhancer/bin/python \
    docs/quaternion-qualification/enhancer-0.1.10-matrix-instance-repro.py
```

Observed with the wheel installed by `scripts/install_doc_enhancer.sh`
(SHA-256 `a330ad5f13ebef89032af80ea6ce170caf4ce78ea0e845e32d4659807ec1c553`):

```
1. single qualified matrix instance: REJECTED: generic instance inventory mismatch (missing/additional instances)
2. both matrix instances discovered: ['opencv.core.float32_matx3x3', 'opencv.core.float64_matx3x3']
3. Float64_Matx3x3 summary: REJECTED: unsupported matrix conversion relationship
```

The official v0.1.10 sdist used for inspection matches the release
`SHA256SUMS` entry
`136addc931f5124abe8d1ff1bb3fa8647f745bb31b3130c01cbad8e215e0dc42`.

## Requested upstream correction

Allow any qualified `Fixed_Matrices` instance whose actual element type is a
supported `ELEMENTS` entry, for example `Float64_Value` with dimensions 3 × 3:

- Render the matrix summary generically, as vectors already are.
- Emit the conversion-package paragraph and link only when the qualification
  record names a conversion package for that instance, and verify that
  package's declarations as today.
- Keep the existing Float32 rendering byte-identical, so Core's 25
  qualified instance pages, the publication accounting
  (`generic_conversion_package_links: 1`, `matrix_summaries: 1`) and
  historical comparisons remain unchanged for existing packages.
- Add positive and negative upstream tests for a second matrix instance
  with no conversion package.

## Core work deferred until that release

After the correction is released, checksum-verified and independently
qualified:

1. Adopt the release in `scripts/install_doc_enhancer.sh`.
2. Record a bounded successor requalification chained to the frozen
   CORE-DOC-VER-001R1 and CORE-COMPAT-510-001-R1 states, preserving every
   historical record byte-for-byte:
   - a generic qualification successor (26 instances, 197 sources, 199
     native pages);
   - a schema-2 source/native authorization reacquired with
     `pin_source_view.py`, with source browsing disabled (197
     specifications, 168 bodies);
   - a source-view destination record;
   - search, navigation and publication accounting for the two packages;
   - a reviewed configuration pin.
3. Regenerate deterministically, then verify source backlinks, declaration
   anchors, search indexing and browser navigation.

None of these gates is weakened in the meantime. The documentation workflow
is expected to fail on this branch. A pull request is not opened until the
documentation can be qualified.
