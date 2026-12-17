# CORE-DOC-SOURCE-001 — blocked by the released source renderer

**Disposition: `BLOCKED`.** The official v0.1.9 release is available and its
assets passed verification. Schema 2 produces the Core source pages, but none
has a link back to its API documentation page. The required source-to-API
journey fails with the unmodified release, even though the tagged
[source-view documentation][source-view] says both source pages link to the
package heading. A browser Back action works after following an API link; it
does not help a reader who opens a shared source URL directly.

## Required upstream corrective task

In `ada-gnatdoc-enhancer`, render an ordinary relative **API documentation**
anchor on every schema-2 specification and body page, including specifications
with no corresponding body. Derive its destination from the already
reconciled package and pinned pristine GNATdoc page, not from a generated
output manifest or an incoming URL. Verify the exact target and markup in the
upstream reconstruction gate. Add Chromium coverage for source pages entered
directly at a line anchor, under a hosting prefix, with JavaScript disabled.
Preserve exact source text, existing source navigation and the source-disabled
publication. Publish the correction as an official checksum-qualified release
before restarting Core adoption.

In the v0.1.9 source distribution, `source_view.py` builds each source page
with `render`. It passes only the optional `source_navigation` block, which
links within the current source file or to the corresponding `.ads`/`.adb`
page. `enhance_page` adds links in the other direction, from the API to the
source. The released `[source_view]` schema accepts no backlink option. A
Core postprocessor would neither be the released implementation nor pass the
released exact-output verification. No such workaround was introduced.

## Release and Core identities

- [GitHub release 477662975][release], published 2026-12-11 04:11:43 UTC;
  neither draft nor prerelease.
- Annotated tag object `e48e4b8f02c42ed3467663ec6c54c20ae9a56373` peels to
  `39198ef71aa15b1b237c26742cd2bcf98d1ba008`, tree
  `706f983f337fbb53949f264e2bad897f836d0610`. The GitHub tag and commit API
  results agree with the downloaded provenance record. The sdist's renderer
  bytes also match the tagged `source_view.py`.
- Refreshed Core `origin/main` and the starting feature-branch commit:
  `b4253d4af31f0bacd6c6e2828d4657a9842cb71e`, tree
  `0b8eaacc41535a6b914c36c6d293839850d7dc29`.
- No integration candidate was submitted. No PR, review request, hosted CI
  run or Pages deployment exists for this probe.

Actual release downloads matched GitHub's asset digests and the independently
downloaded `SHA256SUMS`:

| Asset | SHA-256 |
| --- | --- |
| `ada_gnatdoc_enhancer-0.1.9-py3-none-any.whl` | `62089381b58853a2737c53ad7c3207bc7b6e0e2ff4f006167faa357250e9d811` |
| `ada_gnatdoc_enhancer-0.1.9.tar.gz` | `d1bb5ff9772a7d8493babe14d3b9c828d951ef4c1842c5e2e5651457391535c2` |
| `release-provenance.json` | `7cce77b011ff627946106a216ad7e96a4274b5ab0c8f828958ca2ca756dfa02f` |
| `SHA256SUMS` | `4c61110d1348ef06041cdcde407bd5a1fc1d86d6ceff01536af1d1f3b2a5139c` |

## Acquisition and publication comparison

The detached baseline worktree at `/tmp/core-doc-source-001-baseline` ran the
unmodified installer, generator, 208 Python regression tests (all passed),
and both authenticated historical comparators (passed). GNATdoc reported
zero warnings and zero added/removed warning identities. It produced 197
pristine native files, 195 packages and 1,293 declaration sections. The
existing independent checks confirmed 2,758 type links, 25 generic summaries,
242 incoming instance references, 1,487 search records, 39 Ada example blocks
and 27 verified example links. Existing navigation, symbols, search,
cross-origin, migration, landing, guide and example Chromium results are
retained alongside the source-specific probe logs.

All three publications used the same pristine native input. A v0.1.5 replay
against the same body-inclusive staged tree was byte-identical to the untouched
baseline. The probe used only direct `src/*.adb` files alongside the existing
public specifications, in a disposable copy; the existing compiler evidence
stayed separate. This is not a production staging change or a completed
publication-policy review of private sections and body helpers.

| Publication | Files | Exact delta from previous row |
| --- | ---: | --- |
| v0.1.5 baseline | 210 | — |
| v0.1.9, source disabled | 210 | `api/presentation.json` changes only `enhancer_version`; 209 byte-identical files |
| v0.1.9, schema 2 | 573 | 195 API pages gain only source links and a source stylesheet reference; `api/presentation.json` changes; 362 source HTML pages and one stylesheet are added; no deletions |

Removing only the released source anchors and stylesheet reference restored
all 195 changed API pages byte-for-byte to the disabled build. The index,
search data, router, generic summaries, type links, guides, example markup,
landing page and other assets had no unrelated drift. A second fresh enabled
build matched the first byte-for-byte. Repeated enhancement on Python 3.11
returned `verified` and retained the complete output hashes; released verifier
runs on Python 3.12 and 3.13 also passed. These do not constitute a full Core
regression suite against a source-enabled integration candidate.

The Debian 13 / OpenCV 4.10.0 and Ubuntu 24.04 / OpenCV 4.6.0 acquisitions
used Alire 2.1.1, GNAT 16.1.0, the GPRbuild 26.0.1 Alire release and GNATdoc
26.0.0 (20260415). Their 197 pristine native files matched byte-for-byte.
The existing compiler-map selection chose the respective Debian and Ubuntu
maps. The official sdist pin utility, run with `--schema-version 2` before
configuring `[source_view]`, independently produced the same manifest in both
acquisitions: `886c361d0ada962fee1cafa0f88d5e41ec7e54782b2ebe121c7f6135273e2f30`.
It contains 195 specs, 167 bodies and the exact pristine native inventory.
The probe checked the file digests separately from the renderer's metadata.
Enabled publications using the two staged compiler maps differed only in
`api/presentation.json`'s staged configuration hash. No active authorization
was committed.

## Measured source navigation

The independent local audit reconstructed all 362 source pages' code text
byte-for-byte from HTML. It reconciled each native declaration snippet to its
Ada specification, checked emitted source-line anchors, and verified all 426
linked implementations against GNAT ALI defining-token references. It did not
use the generated manifest as the authority for a defining location.

| Measure | v0.1.5 | v0.1.9 schema-2 probe |
| --- | ---: | ---: |
| Published specifications | 0 | 195 / 195 |
| Published bodies | 0 | 167 / 167 (28 packages have no body) |
| Documented declarations with verified specification destinations | 0 | 1,287 / 1,293 (99.54%) |
| Documented callables with verified body destinations | 0 | 426 / 1,071 (39.78%) |
| Ordinary / expression-function destinations | 0 / 0 | 384 / 42 |
| Callables without a body destination | 1,071 | 645 |
| Source pages with an API backlink | 0 | 0 / 362 |

The six unlinked native declaration snippets are the root `OpenCV_Error`
exception and five generic formals in `OpenCV.Core.Fixed_Matrices` and
`OpenCV.Core.Vectors`; both generic packages have specification pages. The
released body omission categories are 580 `unsupported-or-unresolved-profile`,
64 `implementation-renaming`, and one `no-qualified-package-body`.
For example, the compiler maps `With_Selected_View` to a body, but its
anonymous access-to-subprogram parameter is outside the released profile
matcher. `OpenCV.Make_Scalar` is an expression function in its specification;
there is no corresponding `.adb`. The 580 lexical omissions are not evidence
that their Ada implementations are absent. Full independent classification of
all unlinked callable profiles remains an integration gate.

Chromium 156.0.8078.4 exercised 18 representative API-to-source journeys under
`/opencv_core_ada/` in desktop/light and narrow/dark viewports, all with
JavaScript disabled. These included both `Clone` overloads, an ordinary
procedure, a multiline expression function, sparse and typed access, matrix
conversion, and both bodyless generic templates. Specification/body
correspondence, line targets, reload, Back/Forward, static highlighting and
no unexpected network or console errors passed. The required source-to-API
assertion failed: zero backlinks on the visited specification/body pages.

## Reproduction and retained evidence

Use a detached worktree at the starting Core commit. The ordinary baseline
commands are:

```sh
cd /tmp/core-doc-source-001-baseline
sh scripts/install_doc_enhancer.sh
sh scripts/generate_docs.sh
.doc-tools/enhancer/bin/python -m unittest discover -s scripts -p 'test_*.py' -v
sh scripts/acquire_core_doc_baseline.sh
.doc-tools/enhancer/bin/python scripts/acquire_core_doc_v014.py
.doc-tools/enhancer/bin/python scripts/compare_core_doc_examples.py
```

Download v0.1.9 with `gh release download v0.1.9 --repo
zackboll/ada-gnatdoc-enhancer` into a separate release directory. Compare its
digests against the release API, run `sha256sum -c SHA256SUMS`, then install
the checked wheel with `pip install --no-index --no-deps` in a fresh venv.
Install the existing Markdown requirements separately. Use a disposable copy
of `obj/docs/enhancer-input` and `obj/docs/native`; never add body files to a
live publication as an ad hoc workaround. For this reproduction the local
paths are:

```sh
evidence=/tmp/core-doc-source-001
"$evidence/v019/bin/python" \
  "$evidence/release/ada_gnatdoc_enhancer-0.1.9/scripts/pin_source_view.py" \
  --schema-version 2 --source-root "$evidence/probe-input" \
  --config docs/gnatdoc-enhancer.toml \
  --site /tmp/core-doc-source-001-baseline/obj/docs/native \
  --output "$evidence/probe-input/docs/acquisition-recheck.json"
cmp "$evidence/probe-input/docs/acquisition-recheck.json" \
  "$evidence/probe-input/docs/source-native-bodies.json"
"$evidence/v019/bin/gnatdoc-enhancer" verify \
  --source-root "$evidence/probe-full-input" \
  --config docs/gnatdoc-enhancer.toml --site "$evidence/v019-full"
PYTHONPATH=/tmp/core-doc-source-001-baseline/scripts python3.11 "$evidence/audit.py"
node "$evidence/probe-browser.cjs"
```

The final command expects the local HTTP server on port 8074 serving
`/tmp/core-doc-source-001/web`, with `opencv_core_ada` pointing to `v019-full`.
With the published wheel the last assertion is expected to fail. Evidence
retained locally includes `baseline-*.sha256`, `v019-*.sha256`, the pristine
native HTML/CSS, the staged probe manifest, `source-audit.json` (per-package
native anchors, line locations, compiler evidence and file deltas),
`source-browser.json`, two `source-*-nojs.png` screenshots, and the command
logs under `/tmp/core-doc-source-001`. No generated HTML was committed.

## Resume and rollback

Once the correction is officially released, rebase the work on current
`origin/main`. Review the complete eligible Ada files, including private
sections and helpers, before allowing publication. Stage by library package
identity, exclude compiler-only inputs from the public scan, generate pristine
native output on both platforms, and deliberately acquire a new schema-2 pin
with the verified sdist utility and source browsing disabled. Compare exact
source and native input hashes, then commit the reviewed immutable evidence
and its config pin. Normal generation must verify the pin, never rewrite it.
Complete the remaining independent omission analysis, active staging and
validator edits, CI and adversarial tests before submitting a Pages candidate.

The normal build continues to use v0.1.5 and requires no rollback. Discarding
the disposable worktree and probes cannot change the deployed site. After a
future adoption, rollback should revert the adoption as one change so the
installer pin, staging, configuration, validators and CI remain aligned.
The published-site instructions in `docs/documentation.md` are unchanged:
source browsing is not deployed, and this file is itself pinned by the
existing authored manifest. Do not reseal that historical record to describe
an undeployed feature.

[release]: https://github.com/zackboll/ada-gnatdoc-enhancer/releases/tag/v0.1.9
[source-view]: https://github.com/zackboll/ada-gnatdoc-enhancer/blob/v0.1.9/docs/source-view.md#layout-and-navigation