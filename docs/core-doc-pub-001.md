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
