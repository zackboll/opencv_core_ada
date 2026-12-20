# CORE-DOC-SOURCE-001 — schema-2 Ada source browsing

**Current status (CORE-DOC-SOURCE-001-R1):** source browsing is enabled with
official `ada-gnatdoc-enhancer` v0.1.10. That release corrects the blocker
recorded below. See [Resumption with v0.1.10](#resumption-with-v0110-core-doc-source-001-r1).
The v0.1.9 record that follows is kept unchanged as historical evidence.

## Historical record: v0.1.9 probe (blocked)

**Disposition at the time: `BLOCKED`.** The official v0.1.9 release is available and its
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

## Resumption with v0.1.10 (CORE-DOC-SOURCE-001-R1)

**Prior blocker resolution.** Upstream PR #53 (GNATDOC-SOURCE-RETURN-001,
merge `36528746b2d27d9e1b901522dbfd0863b5212f27`) adds the required
**Back to API documentation** link to every schema-2 specification and body
page. The renderer derives the link from the reconciled native package page.
PR #53 is an ancestor of the v0.1.10 tag. The released wheel's
`source_view.render` emits that link. The Core oracle described below
independently reconstructs it. No Core post-processor or workaround was added.

### Release provenance (independently verified)

- [GitHub release 488737623][release-0110], published 2026-12-19 03:22:07 UTC;
  neither draft nor prerelease. It is the repository's latest release.
- Annotated tag object `e4f686ba80b6514e62de655d40756258643b2dcd` (`v0.1.10`,
  tagged 2026-12-19 03:22:01 UTC) peels to commit
  `9dbc8bc91a0f916d033c62a5f2e106bf44036e2a` (merge of upstream PR #52), tree
  `75b4918e6a66670fd7ce1181ed208ca6f93043b9`. A fresh clone agrees with the
  GitHub tag, commit and release APIs and with `release-provenance.json`
  (`expected_source_commit`, `expected_source_tree`, `release_version = 0.1.10`).
  The tag is on upstream `main`. The tag object is not signed (GitHub
  `verification.verified = false`), as with earlier releases.
- Downloaded bytes match GitHub's asset digests and `sha256sum -c SHA256SUMS`:

| Asset | SHA-256 |
| --- | --- |
| `ada_gnatdoc_enhancer-0.1.10-py3-none-any.whl` | `a330ad5f13ebef89032af80ea6ce170caf4ce78ea0e845e32d4659807ec1c553` |
| `ada_gnatdoc_enhancer-0.1.10.tar.gz` | `136addc931f5124abe8d1ff1bb3fa8647f745bb31b3130c01cbad8e215e0dc42` |
| `release-provenance.json` | `85b317c2d7f08b2a1d5c0b51154550684bf60e43b6a1d714426696ad0d59d28d` |
| `SHA256SUMS` | `ae1f0ae7a5b0de8c55e09686190102717542e5ab92101e50cb46d956e2c5ee66` |

- The wheel's `ada_gnatdoc_enhancer/` package is byte-identical (`diff -r`) to
  `src/ada_gnatdoc_enhancer` in `git archive v0.1.10`. The wheel reports
  `Version: 0.1.10`, `__version__ = "0.1.10"`, and `gnatdoc-enhancer --version`
  prints exactly `0.1.10`. The sdist contains the tagged tree's `src/`,
  `scripts/`, `tests/` and `docs/source-view.md`. It omits only `docs/evidence/` and
  some `research/` qualification archives, and adds the generated
  `PKG-INFO`, `setup.cfg` and `egg-info`.
- SOURCE-RETURN-001 in the wheel: `source_view.render(..., api_page=...)`
  emits `<p><a href="../../<native page>">Back to API documentation</a></p>`
  outside `<code>`. It was introduced by upstream commit `9a1c930`.

The installer, generator, `test_install_doc_enhancer.py`,
`verify_core_enhancer.py` and `test_core_examples.py` now pin these v0.1.10
identities. The v0.1.5 identities remain recorded in
`docs/verified-examples/README.md` and `qualification.json` and in the
historical qualification records. Those files are unchanged. Installer tests
also reject the v0.1.5 and v0.1.9 provenance, and the `0.1.1` and `0.1.100`
prefix/suffix confusions.

### Branch and integration

`feature/core-doc-source-001` was found locally, one commit (`2f04fe4`, the
blocker record) ahead of `origin/main`. It had never been pushed, and no PR
existed. `origin/main` was refreshed and is still
`b4253d4af31f0bacd6c6e2828d4657a9842cb71e`, so the merge was a no-op
("Already up to date"). The original v0.1.9 probe evidence is retained
unchanged under `/tmp/core-doc-source-001`.

### Source-browsing configuration and authorization

`docs/gnatdoc-enhancer.toml` adds exactly one table:

```toml
[source_view]
schema_version = 2
mode = "public-specifications-and-bodies"
native_manifest = "docs/source-native-bodies.json"
native_manifest_sha256 = "886c361d0ada962fee1cafa0f88d5e41ec7e54782b2ebe121c7f6135273e2f30"
```

`syntax_highlighting = true` is unchanged. The new configuration SHA-256,
`3c2f27fa06e1e2e5e0969415a913bd73fa0611ca5fa9faebcd952062f3b0d3a0`, is pinned
in `verify_core_enhancer.CONFIG_SHA`. Its comment keeps the earlier digests.

**Source/native authorization** (`docs/source-native-bodies.json`). The
official v0.1.10 sdist `scripts/pin_source_view.py --schema-version 2` was run
before `[source_view]` was configured, against pristine GNATdoc 26.0.0 output.
It reproduced, byte-for-byte, the manifest independently acquired on Debian 13
and Ubuntu 24.04 during the v0.1.9 probe. Independent review:

- `files` equals the 197-entry pristine inventory in the pinned
  `gnatdoc-generic-qualification-core-doc-ver-001.json`.
- `sources` is exactly the 195 `src/*.ads` public specifications.
- `bodies` is exactly the 167 direct `src/*.adb` completions of those
  specifications, each declaring its own package.
- The 28 bodyless packages are the 25 generic instances, 2 generic
  templates and the root `OpenCV`.

Never eligible or staged: `src/internal/` (30 Internal units), `config/`,
`cpp/`, `tests/`, `docs/example.adb` and dependencies. Bodies are published
complete, including private helpers. They are Apache-2.0 sources of a public
repository, and a scan found no machine-local paths.

**Reviewed destination record**
(`docs/enhancer-qualification/source-view-core-doc-source-001.json`, SHA-256
`2de76b773f18938524e92b8829a120ea38cce37a4fb1a491ed79b234ae22575c`, pinned in
`verify_core_source_view.RECORD_SHA`). For every native declaration it
records:

- the specification line;
- either the ALI-verified body line and its ordinary/expression form, or
  the released omission and an independent category;
- the exact SHA-256 of all 362 source pages.

`verify_core_source_view.py --acquire` only drafts a requalification record.
The draft carries no authority until it is reviewed and pinned.

**Stale authorization is rejected.** Before trusting any output,
`check_inputs` recomputes the configuration table, the pin, every
spec/body hash and package identity, and the native inventory. Tests reject
each of the following:

- a changed body or specification;
- an added or removed body;
- a changed native hash;
- a rehashed manifest with an updated config pin;
- a schema, mode or highlighting downgrade;
- a removed `[source_view]`.

### Independent oracle

`scripts/verify_core_source_view.py` does not import the enhancer. For each
package it:

1. Derives specification lines from Ada source plus native snippets, verifies
   each body line against the GNAT ALI `b` reference for that entity, and
   classifies the body form from source text.
2. Reconstructs the exact API-page insertions (**View specification** /
   **View body** after each native heading, plus one stylesheet reference),
   verifies them and removes them.
3. Reconstructs each source page's shell exactly:
   - title;
   - SHA-256;
   - **Back to API documentation**, derived from the pinned native page;
   - reciprocal spec↔body navigation.
4. Checks the `<code>` content:
   - it equals the original file byte-for-byte;
   - `L1..Ln` are the physical lines;
   - the token classes are valid, with no unhighlighted reserved words;
   - there is no script, event handler or non-relative link.
5. Requires that the stylesheet equal the wheel's
   `assets/gnatdoc-source.css`, that the file inventory be exact, and that
   the `source_view` metadata, source counts and output hashes equal the
   independently reconstructed values.

The process then yields a **verified source-disabled equivalent**. The
unchanged pre-existing oracles run on it: publication, search, guides,
examples, landing and both historical comparators. `validate_docs.py` checks
links and anchors on the real publication, including all source pages. The
shared `SECTION` pattern now tolerates only the exact released link shape
between a heading and its snippet, with no new capture group. Four existing
browser tests locate the snippet with `h4:target ~ pre` (first) instead of
`+ pre`. No historical gate, count or record was relaxed.

### Publication comparison

All three use the same pristine native input: 197 files, zero GNATdoc
warnings, zero warning-identity delta.

| Publication | Files | Exact delta from previous row |
| --- | ---: | --- |
| v0.1.5 baseline (`b4253d4`) | 210 | — |
| v0.1.10, source disabled | 210 | only `api/presentation.json`, identical after normalizing `enhancer_version` |
| v0.1.10, schema 2 (this branch) | 573 | 195 API pages gain only the reconstructed source links + one stylesheet reference; `presentation.json` gains `source_view`, 5 counts, source output hashes, new config hash; 362 source pages + `api/gnatdoc-source.css` added; 0 removed |

Removing the reconstructed insertions restores all 195 API pages
byte-for-byte to the disabled build. The 210-file historical (run
41163519341) and v0.1.4 exact-main comparators pass unchanged.

### Coverage (measured on this revision)

`src/` is identical to the v0.1.9 probe revision (`b4253d4`), so the
historical references apply directly.

| Measure | v0.1.9 | v0.1.10 | Historical reference |
| --- | ---: | ---: | ---: |
| Specifications / bodies / source pages | 195 / 167 / 362 | 195 / 167 / 362 | 195 / 167 / 362 |
| Declaration → specification destinations | 1,287 / 1,293 | 1,287 / 1,293 | 1,287 / 1,293 |
| Verified body destinations (of 1,071 callables) | 426 | **724** | 724 |
| — ordinary / expression function | 384 / 42 | 680 / 44 | — |
| Verified API backlinks | **0 / 362** | **362 / 362** | 362 / 362 |

**Reconciliation:**

- **Retained:** all 426 v0.1.9 destinations, at the same lines (0
  regressions). That includes all 42 expression-function destinations.
- **Added:** 298 destinations: 296 ordinary bodies plus the multi-line
  expression functions `OpenCV.Core.Arg_Minimum` and `Arg_Maximum`.
- **ALI verification:** all 724 destinations match a GNAT ALI body reference.
- **Without a specification destination (6, unchanged):** the root
  `OpenCV_Error` exception and five generic formals of
  `Fixed_Matrices`/`Vectors`.

**Categorized omissions (347; 100% classified)**

| Released reason | Independent category | Count |
| --- | --- | ---: |
| `implementation-renaming` | body `renames` an instance subprogram | 64 |
| `unsupported-or-unresolved-profile` | body `renames` (`For_Each_Stored`) | 32 |
| ″ | anonymous access-to-subprogram with nested `aliased` profile | 128 |
| ″ | type mark selected through a generic instance | 84 |
| ″ | defaulted parent/non-owned enumeration (`Angle_Unit`, `Norm_Kind`, …) | 32 |
| ″ | aggregate default | 4 |
| ″ | based or exponent literal default | 2 |
| `no-qualified-package-body` | `OpenCV.Make_Scalar` (bodyless spec) | 1 |

Each of the 346 omissions in packages with bodies has a GNAT ALI body
reference. They reflect limits of the released lexical matcher, not missing
implementations, and no destination was guessed.

### Qualification

Local environment: Debian 13 / OpenCV 4.10.0, Alire 2.1.1, GNAT 16.1.0, the
GPRbuild 26.0.1 Alire release, GNATdoc 26.0.0 (20260415), Chromium
156.0.8078.4 via Playwright 1.64.1. Container: `ubuntu:24.04` / OpenCV 4.6.0,
Python 3.12.3.

- **Generation:** `install_doc_enhancer.sh` and `generate_docs.sh` pass end to
  end. Results: zero GNATdoc warnings; warning delta 0/0; released `verify`
  reports `verified`; `validate_docs.py` reports 564 HTML pages (362 source),
  with all local links and anchors resolving.
- **Python regression suite:** the complete `test_*.py` suite passes. It
  includes `test_core_source_view.py`, which has two classes:
  - regression and mutation tests: backlink removal or redirection, altered
    or shifted source text, dropped or misclassified highlighting, injected
    script, wrong reciprocal line, unauthorized or missing or symlinked
    pages, wrong or swapped or fabricated or removed body links, stylesheet
    tampering, and forged metadata or counts;
  - authorization tests: stale or substituted authorization.

  Python 3.11, 3.12 and 3.13 each ran 247 tests and exited with status 0
  (393.510 s, 384.485 s and 358.484 s, respectively). The final suite logs
  supersede the earlier run with three guide diagnostic-order failures.
- **End-to-end reproducibility:** two independent Debian checkouts of
  `c49daab04fd19339ecafb9cccfbd61c8cdf2951a` (tree
  `40744ec6e33a8da97f09cad938a9c39b28bd9b4d`) each ran `generate_docs.sh`
  and the source oracle. Both runs produced identical inventories and hashes
  for all 197 native files and all 573 published files. The published hashes
  also match the retained Debian baseline. Both runs reported zero GNATdoc
  warnings. The qualification runner exited with status 0.
- **Enhancement replay:** separately, a second `enhance` over the publication
  changes nothing. Fresh enhancement with the same wheel on Python 3.12 and
  3.13 is byte-identical to the 3.11 publication.
- **Ubuntu 24.04:** clean checkout, official installer and generator. Alire
  produced the reviewed Ubuntu configuration (`bed2db88…`), and the Ubuntu
  compiler map was selected. Results:
  - The 197 native files are byte-identical to Debian.
  - All 573 published files are identical except one value:
    `api/presentation.json`'s staged-config hash differs, because staging
    substitutes the platform's reviewed map pin.
  - The source oracle and the 37 source-view tests pass.
- **Historical gates:** the authenticated historical (run 41163519341) and
  v0.1.4 publication comparators pass unchanged.
- **Real Chromium:** the existing navigation, symbols, search, cross-origin,
  migration, landing, guide and example campaigns pass against the
  source-enabled site. `test_gnatdoc_source_browser.cjs` runs 22
  JavaScript-disabled journeys with 44 source → API returns. It runs both
  over HTTP under `/opencv_core_ada/` and from `file://` (offline). Any
  request outside the publication fails the run. Representative screenshots
  (`source-*-nojs-source.png`, `*-api-return.png`) are uploaded by CI.
- **Production integrity:** `src`, `cpp`, `alire.toml`, all GPR files and
  `tests` are unchanged, so the Ada/C++ implementation and API/ABI are
  untouched.

CI (`documentation.yml`) adds the source oracle, the source tests and both
source-browser runs. The diagnostics artifact includes `obj/docs/source-browser.json`
(HTTP) and `obj/docs/source-browser-file.json` (offline). Pages
deployment remains `main`-push only. `docs/documentation.md` and the pinned
authored records are unchanged; this report is not one of their pinned
inputs.

### Rollback and requalification

To roll back, revert the adoption commit as one change. That restores the
v0.1.5 pins, the 210-file publication and the CORE-DOC-VER-001R1
configuration hash.

After any change to `src/*.ad[sb]` or the native output, requalify:

1. Remove `[source_view]` and re-run the sdist `pin_source_view.py`.
2. Review the new manifest and pin it.
3. Regenerate the publication.
4. Draft a new record with `verify_core_source_view.py _site --acquire`.
5. Review the record, then pin `RECORD_SHA`.

[release-0110]: https://github.com/zackboll/ada-gnatdoc-enhancer/releases/tag/v0.1.10

## Baseline reconciliation (CORE-DOC-SOURCE-001-R2)

[PR #105](https://github.com/zackboll/opencv_core_ada/pull/105) retains its
original branch and history. The previously qualified head was
`73e72de9c5fb0819ee46d7a03f348a0828780b30`, tree
`86275c1794cd2751dca14aa2c8c23c4249dbfe63`. A normal, conflict-free merge
(`a9a3d5c5bb5c180d6fdc37bc68a93706336b1280`) incorporated refreshed `main`
at `188e4281ada12f5c185bddc62329d6141db4cc19`, tree
`582dd32079b2c3b9fb745a5ea4cab898f5cff4be`. That main commit is the
[PR #106](https://github.com/zackboll/opencv_core_ada/pull/106) merge of
`96ba96bf263f29ea89381b878f2c005d1a7e3463` (2026-12-20 03:30:10 UTC).

The delta against refreshed main is documentation-only. The compatibility
workflow, exact macOS dependency verifier, installer, bottle pins, and
verifier tests match main byte-for-byte. Production Ada and C/C++, GPR and
Alire declarations, AUnit tests, and numerical tolerances are unchanged.
The historical qualification and authorization files were not regenerated.

### Evidence reconciliation

- **Release provenance rerun.** Fresh official GitHub release downloads match
  all four R1 digests, `SHA256SUMS`, and the release API. The tag object, peeled
  commit, tree, and provenance record agree; the tag is unsigned. The wheel's
  package bytes match the tagged source. CI continues to use the same
  checksum-pinned installer as local generation. The installer regression
  gate passed all 18 tests.
- **Clean-generation and replay evidence reused.** Neither PR #106 nor the R2
  browser-test change affects GNATdoc, the compiler/project inputs, staging,
  the renderer, dependency pins, or any authored publication inputs. The two
  R1 clean generation ledgers still agree, including with the retained
  publication once paths are sorted consistently. The R1 Ubuntu map selection,
  enhancement replay and Python 3.12/3.13 output equivalence therefore remain
  applicable. Neither a new two-checkout campaign nor a new authorization was
  needed.
- **Publication rerun.** One local generation on the integrated tree passed
  with zero warnings (warning delta 0/0); its 197 native and 573 published
  files matched the R1 clean inventories and hashes exactly. The released
  verifier, independent source oracle, link/anchor validator, and both
  historical comparators passed. The oracle verified the source bytes and
  physical line anchors, 195 specifications, 167 bodies, 362/362 static API
  backlinks, 1,287 declaration-to-specification destinations, and 724
  ALI-backed callable destinations (44 expression functions). The 347
  categorized body omissions and six native declarations without source
  destinations remain excluded.
- **Python qualification split.** The R1 results of 247 documentation tests
  each on Python 3.11, 3.12 and 3.13 are reused: those test modules, fixtures,
  tool/dependency pins and expected publication are unchanged by R2. PR #106
  adds one module to CI's `test_*.py` discovery. Its 14 fixture tests were
  run separately and passed on each of Python 3.11.17, 3.12.15 and 3.13.16.
  The combined discovery now includes 261 tests; this is not a claim that the
  entire expanded suite was rerun locally on each interpreter. The fixtures
  do not replace the hosted macOS dependency and AUnit checks.
- **Source-browser gate rerun.** The first HTTP replay exposed a timing race:
  Chromium had reached the expected URL before the target line was attached.
  The test now waits for that exact anchor before asserting uniqueness, text,
  and highlighting. No generated markup or expected destination changed.
  Chromium 156.0.8078.4 (Playwright 1.64.1) then passed 22 journeys and 44
  API returns in each mode, prefixed HTTP and offline `file://`, with
  JavaScript disabled. Both reports and representative screenshots were
  retained. The other R1 browser results are reused: those tests and all
  publication bytes are unchanged.
- **Syntax and policy rerun.** Actionlint 1.7.12 and shell syntax checks passed.
  The older actionlint 1.7.7 did not recognize the unchanged `macos-26` label.
  The documentation build uploads a review artifact on PRs and captures both
  source-browser reports. Configure/upload for production Pages and the deploy
  job require a push to `refs/heads/main`. Optional compatibility job conditions
  are unchanged; no deployment or release action was requested.

R1 hosted evidence was checked against the actual [documentation job log]
and downloaded artifacts. Review artifact `17334890131` includes all 573 files
and 362 source pages, plus the source stylesheet. The only difference from the
Debian publication is the expected staged-config hash in `api/presentation.json`.
Diagnostics artifact `17334596505` contains both browser reports, each with
22 journeys and 44 API returns. That run checked out the R1 head, so it does
not qualify the delivered R2 head.

R2 hosted qualification must verify the actual documentation logs and both
artifacts, the exact macOS ARM64 four-package baseline and 2,054/2,054 AUnit
results, Core API audit evidence, cross-configuration controls, GNAT 12
production, and GNAT 12 aggregate source-unit controls on the delivered head
or verified merge-preview tree. Independent manual technical review is a
separate gate. Keep the PR open; neither this record nor a successful local
run authorizes merging, releasing, or deploying Pages.

[documentation job log]: https://github.com/zackboll/opencv_core_ada/actions/runs/50545565333/job/155962849015
