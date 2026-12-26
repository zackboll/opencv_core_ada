# CORE-DOC-PUB-001: declaration identities in the documentation tooling

First increment of CORE-DOC-CAMPAIGN-001. It changes Core's own documentation
scripts and their tests. The public API, the published site, every pin and
every historical record are unchanged.

## Published baseline

Measured on `main` `7f87dd9b2d39d381c92c06596c75243b47123a19` with GNATdoc
26.0.0 and ada-gnatdoc-enhancer v0.1.10. v0.1.11 had been merged upstream
(PR #59) but not published when this was written, so v0.1.10 stays pinned.

| Measure | Value |
| --- | ---: |
| Public packages / instances among them | 195 / 25 |
| Native declarations (1,071 callables, 216 types, 5 generic formals, 1 exception) | 1,293 |
| Linked to their specification line | 1,287 |
| Callables linked to their body | 724 of 1,071 |
| Callables with one body in GNAT's cross-references | 1,070 of 1,071 |
| Source pages, all with an API backlink | 362 |
| Search records | 1,487 |
| Type links / incoming instance references | 2,758 / 242 |
| GNATdoc warnings | 0 |
| Callables whose text states no error behavior | 64 of 1,071 |

No destination is known to be wrong. The missing ones are:

- **Upstream:** 346 bodies the compiler can identify and the enhancer does not
  link. 250 have a profile its matcher does not support, and 96 are renamings.
- **Upstream:** the exception and the five generic formals have no
  specification link.
- **By design:** `OpenCV.Make_Scalar` has no body; it is an expression function
  in a specification.

## Defects corrected

`main` uses none of the affected Ada forms, so its publication never showed
these. The quaternion branch (PR #108) does. Each defect was reproduced with
unmodified `main` tooling first.

| Construct | Behavior before |
| --- | --- |
| Formal package | The library unit was named after it, silently |
| Operator function | Not indexed. If a later parameter began a line, the scan stopped with `unbalanced parenthesis` |
| `"+"` and `"-"` with equal profiles | Indistinguishable, because string literals are dropped |
| Subprogram renaming, or `overriding` on the same line | No match for the native profile |
| Formal subprogram | Not indexed |
| Nested package | Its page was unknown and its declarations were mixed into the outer package |
| `private` in a nested package | Ended the outer package's public part |
| Two nested units with a formal of one name | Ambiguous diagnostic |
| GNATdoc diagnostic about an operator | Could not be mapped to a declaration |
| Body containing nested bodies | Rejected as ambiguous |
| Body that declares no entity of its own | Its GNAT ALI evidence was lost |

`validate_docs.py` now takes the package inventory from the index the
generator uses, instead of a second pattern.

Two checks are new. A native heading must name the declaration it is matched
to, and two native sections may not share one declaration.

The formal-package correction is commit `2f555af` of PR #108, cherry-picked.

## Evidence

`scripts/fixtures/native_declarations` is a compiled Ada project with the
unmodified GNATdoc output, log and ALI files. The tests alter copies of that
output, and regenerate it when the pinned GNATdoc is installed.

`scripts/audit_native_declarations.py` is a new read-only diagnostic. It
reconciles native output, Ada source and ALI evidence in both directions. It
needs no enhancer, so it also runs on a blocked branch.

| Native declarations | `main` | PR #108 `b232fc7` | PR #109 `aaff5f5` |
| --- | ---: | ---: | ---: |
| Pages, of them nested | 195, 0 | 201, 2 | 207, 4 |
| Declarations | 1,293 | 1,378 | 1,450 |
| Unmatched before | 0 | 26 | 41 |
| Unmatched now | 0 | 0 | 0 |
| Callables and operators with one body | 1,070 of 1,071 | 1,132 of 1,134 | 1,185 of 1,187 |

"Before" uses each branch's own tooling. Both feature branches already have the
formal-package correction; unmodified `main` tooling stops on them at
`duplicate source package`. Their additional callable without a body is a
renaming in a specification. The PR #109 head was published after this
correction was written, so it is an independent check of it.

On unchanged `main`, all 533 index, source and type-target records are equal
under the old and new tooling.

## Qualification

Tooling commit `b4e65c3559af59bf6c3eee76ad91e936d0cd7356`, tree
`2c2042fd37b76feb4851457d6ecb7321d8f2b7e1`; later commits change only this
file. Debian 13, Alire 2.1.1, GNAT 16.1.0, GNATdoc 26.0.0, Python 3.13.

| Gate | Result |
| --- | --- |
| Generation in two independent worktrees | pass, 0 warnings, warning delta 0/0 |
| Native output against `main` and between the two | 197 files, byte-identical |
| Published site against `main` and between the two | 573 files, byte-identical |
| Source-view and publication oracles, `validate_docs.py` | pass, coverage unchanged |
| Complete documentation test suite | 397 tests, 6 skipped (need a case-insensitive filesystem) |
| Historical and v0.1.4 publication comparison | pass |
| API audit (`--allow-incomplete`) and portable scope, on `main` and both feature heads | pass |
| `tests/coverage` | 101 tests, 1 skipped |

The publication did not change, so no destination needed accounting and the
browser campaigns were not repeated locally; the hosted workflow runs them.
Ada tests were not run: no library source changed.

An earlier candidate, `7103354`, failed one existing test because a new check
preceded an older diagnostic. The order was corrected, the test was not
changed, and every gate was run again. In that second run the historical
comparison first refused input left by the first run; it passed once acquired
afresh.

## CORE-DOC-PUB-001-R1: standalone audit (P2)

Reproduced at `083cd9c8cc853293ba9ccd40995d48218b8c1468` (tree
`bd4d5bcfe845e34c5d852b81d1f88fb02fba2724`). Each run copied the authentic
fixture (Git tree `ae2ac5cdd1d5160e9ae4d0e95c9e72d37a97a721`) to a separate
root, with the ALI files under `obj/development`. The unmodified command and
`pages_and_targets()` agreed only on the positive control. Counts below are
specification matches / unique callable body matches, **not** published links.

| Change to Demo.Operators | Reviewed audit: exit, matches, problems | Reviewed `pages_and_targets()` | R1 audit: exit, diagnostic |
| --- | --- | --- | --- |
| None | 0, 40 / 19, 0 | accepted | 0, 10 packages, 40 / 19, 0 problems |
| Repeat `"abs"` with an ID of 64 `f`s | 0, 41 / 20, 0 | one declaration for two native sections | 1, `demo.operators."abs"` at `demo-operators.ads:58:13` |
| Replace only its heading with `"not"` | 0, 40 / 19, 0 | heading/declaration mismatch | 1, `demo.operators."not" declares "abs"` |
| Copy page to `second.html` | 0, 40 / 19, 0 | unknown/duplicate public package | 1, duplicate `demo.operators` in `second.html` |

The original `--json` SHA-256 was
`3d719a4adf46f231b3f1733b8a3ef91b787b180d7c6f4dc97054f8bacc9e6997`
for the repeated section and
`1dcbb066cb364d0520c27392eb54fa5e3c0a6b7fef4a0846ecb305926669dfb5`
for **each** other input. The audit appended every matching profile, used
a set only to find omissions and overwrote pages by package name. Its own
HTML scan ignored headings and skipped unrecognized sections.

Both consumers now use `native_page`. It checks the package, snippet
structure, anchors, headings and unique defining positions before returning
any matches. A position is a line and column within the matched package's
specification, not a name or a profile shared across nested units. The audit
also rejects matches outside the direct declaration inventory and checks the
reverse direction. Rejected pages contribute no partial counts; a later
duplicate cannot replace an accepted page. A report with problems is not a
qualification. Plain prose examples on the feature branches are not sections.

`StandaloneAudit` passed one positive and 22 negative controls. Each negative
requires exit 1, empty stderr and the identity-specific problem on stdout and
in JSON. The tests run Python with `-S` and cover the three reproductions,
missing/ambiguous/malformed headings, unknown/internal packages, the reserved
index, duplicate or malformed anchors, type identities, unmatched profiles,
orphaned, altered or malformed snippets, a component incorrectly promoted to
a declaration, and missing declarations and pages. The positive checks include
overloaded operators, repeated nested `Scale`, formals and the specification
renaming `Scaled` (no unique body).

### R1 qualification identities

Tooling commit `5979c276396c66b44a1898d7d8bf9a5c03f4fa56`, tree
`c3cf726b12d89a46f2640d2c4a497b0e14da7c2d`, `scripts` tree
`309e267c5b2cc797579b2d6d6b3e35d43185be99`. The evidence-only successor
is identified by this record and that parent. Refreshed `origin/main` is
`7f87dd9b2d39d381c92c06596c75243b47123a19` (tree
`e91ce4b63c2d9688eecc0bcdb3c8710b0ac7ec37`), an ancestor. Thus the exact
prospective tree is the successor's own tree; the PR delivery report records
the final commit and `git merge-tree --write-tree` result outside that tree.

| Read-only diagnostic input | Git tree | Packages | Matches | Unique bodies | Problems |
| --- | --- | ---: | ---: | ---: | ---: |
| Refreshed main above | `e91ce4b63c2d9688eecc0bcdb3c8710b0ac7ec37` | 195 | 1,293 | 1,070 / 1,071 | 0 |
| #108 `b232fc7bd7926caa8e0909ba5723520dec291a9e` | `f60ef90f38647eb62bee92d295b999fdea2d39e8` | 201 | 1,378 | 1,132 / 1,134 | 0 |
| #109 `aaff5f5770c63cd29928402842ba76efa2b87f77` | `ff573fff33eff5d9c42c42609abe05da2188077c` | 207 | 1,450 | 1,185 / 1,187 | 0 |

The two detached feature inputs use their recorded native output and ALI
evidence. Neither branch was updated or qualified for publication. The API
audit (`--allow-incomplete`) and portable scope checks passed on all three.
The refreshed baseline generated with zero warnings. Exact-tree gates are
the full Python suite, both historical comparisons, the oracles and two
independent generations against that baseline (197 native and 573 published
files, 1,287 specification and 724 body destinations). `git diff --check`
is clean for R1. Comparing the entire PR against main also reports the seven
original compiler-produced `.ali` final blank lines, unchanged from review;
the fixture has not been edited or exempted from whitespace checks.

## Not solved here

- **PR #108 and #109 remain blocked.** Their source inventory pins need a
  reviewed requalification, and the released enhancer rejects their new
  generic units and matrix instances.
- The search oracle leaves out operator functions, as the enhancer does. The
  source-view oracle rejects nested packages because no released publication
  of them has been reviewed. Both belong to the release that supports them.
- Type links are still not resolved in a file that has nested packages.
- PR #108 and #109 conflict with this change in `link_gnatdoc_types.py`,
  `validate_docs.py` and `test_link_gnatdoc_types.py`. Take `main`'s version of
  all three; it contains their correction.

## Backlog

In priority order. Each item is one pull request.

1. **Released enhancer.** When v0.1.11 is published: verify checksums,
   provenance and wheel identity, then regenerate. Accept when every changed
   byte is accounted for and all 1,287 and 724 destinations remain.
2. **CORE-DOC-API-001.** Review the 64 callables without error text (58 in
   `OpenCV.Core`, 4 in `OpenCV.Core.Sparse`). Many, such as `Is_NaN`, cannot
   fail; others, such as `Reshape`, `Slice` and `Convert_To`, can. Accept when
   each one that can raise says when, as shown by the implementation and tests,
   with 0 warnings and no code change.
3. **CORE-DOC-EXAMPLES-001.** Add examples for linear algebra, fixed matrices
   and conversions. Accept when each one compiles in CI, asserts its numerical
   result, and has verified links to the exact overloads.
4. **CORE-DOC-READY-001.** Qualify both feature branches with the released
   enhancer and, for diagnosis only, the PR #58 candidate. Accept when every
   additional declaration has a destination or a recorded upstream blocker.
5. **Upstream, after checking for existing issues.** Formal packages, operator
   functions in search and source links, and the 250 unsupported profiles.
