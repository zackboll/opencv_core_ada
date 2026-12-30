# CORE-DEPTH-001-R1 — documentation publication requalification

## Scope and identity

R1 merges main into `feature/core-depth-001`, adopts the released enhancer
v0.1.11 and requalifies the documentation publication for the OpenCV 5 dense
depths. It changes no library source, shim or test. The original native
qualification stays in [core-depth-001.md](core-depth-001.md), unedited.

| Object | Commit | Tree |
| --- | --- | --- |
| Feature head before R1 | `5917bbf52886f5942f71cba5c45402d608314d43` | `df2b5e89a99f7bb1c6534015fb2ba4b65c518835` |
| Merged main (PR #110) | `a7c2482c7824fecd62926c3dad81283549dbb3d7` | `68f5bbd44fe71a0a84e4446dcbcf3a62d699bb0f` |
| Merge commit, no conflicts | `84401feb31406534ef3fea9c6b96894632e8231f` | `51fa051c0d4c388188871449a7c502d5477b36e7` |

The final commit, its tree and the hosted results are recorded in PR #112.

## Reuse of the native evidence

These trees are identical in the tested revision
`27af7fe5574592daab84f48afaff05384c235012`, in `5917bbf` and in R1:

| Directory | Tree |
| --- | --- |
| `src` | `9a618d66753640aa5d46c96459cff2b3d9e476d1` |
| `cpp` | `c6f977fa721b4c08acd94c6a6a340be963cff129` |
| `tests` | `49124f8e6d3ca3d67e9fb0546bfebe5b21f40817` |

`alire.toml` and the project files also equal `5917bbf`. The native matrix was
therefore not repeated. Its two recorded failures remain failures: the ten
`-gnatVa` special-value errors, and the 4.1 Alire isolation check. Both also
occur on main.

## Enhancer v0.1.11

| Object | Identity |
| --- | --- |
| Tag object (unsigned) | `bc043f2ed428f44983b2f39e8b21890abdc289f9` |
| Commit | `fab97ae8fa546f82cdf2fe3b0e4b59b89f1b0c8e` |
| Tree | `5df2841f4abdf8242dfcd07dc9835862c367c69b` |
| Wheel SHA-256 | `ebe60b3edc7caa1491f58411847633c28dfe8649cb04e271646239f6241d1f1b` |

## Cause of the hosted failure

Documentation run 51909855464 stopped at the pinned inventory of 195
specifications and 167 bodies. The feature adds eight specifications and one
body, so 203 and 168 are correct.

Correcting that count exposed three defects in Core's own independent checks.
None is an enhancer defect:

* GNATdoc prints an enumeration of more than ten literals as the first eight,
  `…` and the last, so the 15-literal `Depth_Type` no longer matched its source.
  `link_gnatdoc_types.py` now accepts exactly that abbreviation.
* `Channel_Access.Required_Depth` is the first published generic formal object
  whose type is an OpenCV type. The enhancer links it correctly, but the
  independent resolver looked for type marks only in types and subprograms. It
  now also reads a formal object of the form `Name : Mark;`, through the same
  visibility rules.
* The source-view check ordered packages by title. Published records are ordered
  by case-folded name, which first differs for `Float8_E4M3FN_Access` and
  `Float8_E4M3FNUZ_Access`.

Unit tests cover the accepted and rejected forms of each.

## Publication delta

| Measure | Before | After |
| --- | ---: | ---: |
| Public specifications / bodies | 195 / 167 | 203 / 168 |
| Native declarations | 1,293 | 1,311 |
| Type links | 2,758 | 2,776 |
| Search records | 1,487 | 1,511 |
| Specification source links | 1,287 | 1,303 |
| Body source links | 724 | 725 |
| Callables without a body link | 347 | 355 |
| Source pages | 362 | 370 |
| HTML pages | 564 | 580 |

* No declaration, page or source destination was removed. Every earlier
  destination keeps its body-link state. Line numbers may move.
* Two existing native declarations changed: `Depth_Type`, which gains seven
  literals, and `Sparse_Mat`, whose description changed.
* Four existing native files and four further publication files changed. The
  homepage is byte-identical.
* `docs/enhancer-qualification/core-depth-001-r1-requalification.json` lists
  every added and changed file with its hashes. The validators accept exactly
  that delta from the frozen earlier records and reject any removal.

## Compiler maps

Both homepage example maps were regenerated with the tag's unmodified
generator (`81ff58b5ba014a370dcf0fc6285dd946c4dd0350d59ad9ef5eff43ed4e9e516d`):

| Map | SHA-256 |
| --- | --- |
| `debian-core-depth-001-r1.json` | `5e1495346b18e141649367b1db00adf3047888c68702d0702b70f6b79cd5a60a` |
| `ubuntu-core-depth-001-r1.json` | `bc6bcffc07c7debc05230fbce8d4e8b9830399269b7b157257a73e550b04f400` |

Compared with the CORE-DOC-VER-001R1 maps, three of the 27 inputs changed
(`opencv.ads`, `opencv-core.ads` and the internal C API specification), the four
declarations moved down 27 lines, and the fingerprints bound to those inputs
changed. Profiles, identities, call coordinates, the skipped end-name and the
compiler and Libadalang fingerprints are equal.

Two deviations:

* `docs/compat-510-evidence` and `scripts/fixtures` were left out of the
  generation snapshots. Their extra project files would have changed the
  reviewed input list.
* The Ubuntu map was generated on Debian 13 with the byte-identical qualified
  Ubuntu configuration project (`bed2db88…`), not in an Ubuntu environment.

## Local qualification results

Run on Debian 13 on 2026-12-29, on the content of the R1 commit except this
section, which was added afterwards. This file is not a publication input.

| Check | Result |
| --- | --- |
| Full generation and site validation | pass; 203 packages, 1,311 declarations, 580 HTML pages |
| Independent source view | pass; 1,303 specification and 725 body destinations |
| Python suite | 435 run, 429 pass, 6 skipped, no failures |
| Second fresh generation | native output and site byte-identical |
| Repeated enhancement | site byte-identical |
| Original publication comparison | pass; 209 to 218 files, 13 authorized changes, 196 byte-identical |
| v0.1.4 publication comparison | pass; 210 to 218 files, 11 authorized changes, 199 byte-identical |
| Chromium 156.0.8078.4 | all 11 checks pass, including source pages under the Pages prefix and offline |
| Installed and relocated Mat consumer | pass, from a clean clone of the merge commit |

The six skipped tests need a case-insensitive filesystem.

The first full run failed in its first generation, at the source-view check
(`presentation source_view record differs`). Later gates and the browser checks
did not run. A check of that same site then exposed the `Required_Depth`
mismatch. The published site was correct in both cases; only Core's checks
changed. The qualified run then repeated every gate from the start. The failed
logs are retained in the local evidence directory:

| Log | SHA-256 |
| --- | --- |
| `gates-attempt1.log` | `7fe46804a245fc17b8155bff1cf7a2af76eb2245fe956e81a6da9f50af32b1e7` |
| `gates-attempt1/generate-1.log` | `851487230e1a9cb3d4456df7503accdd74269547a4915efaa932b10635bbf8d4` |
| `browser-attempt1.log` | `d3174cecd9bd8be78afdc099825519ef6adcb5154cbfdf7b0a82a4b9408fa39e` |
| `precheck.log` (partial, stopped) | `94be93bb82d117a5f40ee079fa6acffac9f2247121144bd521cb276bd221b67d` |
| `final.log` (qualified run) | `3e35e5225c5b63896cdb2cb7966059d929e15d57cef454e084d534474a845355` |

## Limits of the published pages

* v0.1.11 does not publish the body of a generic library package. The eight
  `Channel_Access` operations therefore have specification links but no body
  links. The unpublished body is pinned by hash.
* The enhancer summarizes only vector and matrix instances. The seven new access
  packages are published without an instantiated-member summary and are
  listed as `unsupported_instances`.
