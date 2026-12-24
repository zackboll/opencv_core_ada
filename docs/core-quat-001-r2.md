# CORE-QUAT-001-R2: generic quaternions and GNAT dimensions

**Status:** `LOCAL_QUALIFIED_DOCS_BLOCKED`. Option B resolved the Phase 1
gate. Runtime qualification is complete, with one inherited failure (the
independent Alire consumer in four container lanes). Documentation publication
is blocked by both Core's own tooling and the upstream enhancer.

## Identities

| Item | Value |
| --- | --- |
| Baseline commit (local, remote, PR #108 head) | `6cf35d155ff07cd9ca37db9c1da5f67ea9e840b1` |
| Baseline tree | `e5750aa214f10eca95d9a6b02f4150df5377d7de` |
| Runtime candidate | `26055a581d9fceb8e687fe8772ac5ed537730db9`, tree `cfa6a26656172cb0ef32276eafa25836bb99b7d1` |
| Documentation tooling | `821f0e384417c168e043d8dbea02b133af4a5f38`, tree `3e488e1168a45e16af292dec58bf4c196f7cb222` |
| `main` | `7f87dd9b2d39d381c92c06596c75243b47123a19` |
| PR #108 | draft; the pushed head adds only `docs/` after the tooling commit |
| PR #109 head | `5d0d2b08e66aec93b4f93b94f71277ab9a75d3a7`, not modified |

## Compilers

- GNAT 12.2.0, Debian 12, OpenCV 4.6.0.
- GNAT 16.1.0 (Alire-pinned), Debian 13 host, OpenCV 4.10.0.

The unchanged baseline passed `tests/gnat12/run_production.sh` with
2,097 of 2,097 AUnit cases.

## Phase 1 gate (resolved: option B)

GNAT checks an actual parameter's dimension only when the formal is
dimensioned. `Analyze_Dimension_Call` in `sem_dim.adb` (GCC 12 and 16
branches) tests `Exists (Dims_Of_Formal)` before comparing.

In `System.Dim.Mks` and `Generic_Mks`, `Angle` is dimensionless. So these
calls compile without a diagnostic:

```ada
Turn (3.0 * m);        --  length as a rotation angle
Turn (2.0 * rad / s);  --  rate as a rotation angle
Slerp (0.5 * s);       --  time as an interpolation parameter
```

The same applies to any dimensionless formal in a custom system. Where
angle is a base dimension, an `Angle` formal is checked correctly.

Phase 5 and the negative controls require incorrect dimensioned rotation
arguments to be rejected. A plain parameter cannot do that for the GNAT
MKS systems.

### Alternatives for scalar angle arguments

| | Public shape | Rejects a length or rate under MKS | Remaining hole and cost |
| --- | --- | --- | --- |
| A | `Angle : Angle_Type` | No | Checked only where angle is a base dimension |
| B | `Angle : Rotation_Angle`, a record with one `Value : Angle_Type` | Yes | Call sites write `(Value => A)` |
| C | `Angle : Radians`, a distinct derived type | Yes, by type | Callers must convert, and `Radians (Length)` is accepted |

Chosen: B for angles, a distinct `Fraction` type for `T` and a distinct
`Tolerance_Value` type, where literals such as `0.5` need no conversion.
Under B, a dimensionless ratio is still accepted as an angle, because MKS
itself defines it that way. A `Fraction` type rejects a length passed
directly, but not an explicit `Fraction (Length)` conversion.

## Proof-of-concept results

- `R * Position` returns the caller's exact vector type. Position, velocity,
  acceleration and angular velocity keep their dimensions.
- A matrix with dimensioned elements is rejected, as are foreign float
  types and wrong matrix or vector shapes.
- A candidate quaternion package uses the caller's `Fixed_Matrices` and
  `Vectors` instances, with a nested generic for quantity vectors.
- `Compile_Time_Error` on radix, mantissa, exponent limits, denormals and
  range rejects unsupported representations.
- A `One_Radian : Angle_Type` generic object is dimension checked.

For one Float32 rotation, the DCM product and the candidate quaternion
rotation were equal, and matched the existing native `Rotate` exactly on
both OpenCV versions. Other representations were instantiated but not
executed through the quaternion candidate. The candidate's angle operations
were compiled but not executed.

## Compiler limitations that shape the design

| Behavior | Consequence |
| --- | --- |
| Formal-package matching ignores dimensions | Only statements in the instance body can reject a wrong vector instance |
| Formal arithmetic operators lose dimensions; a correct `Real * Length` fails | Use predefined arithmetic on array components in the instance body |
| `-gnatc` accepts an invalid instantiation | Negative controls need full compilation |
| Expression function results are unchecked | Library bodies use return statements |
| Array type conversion is unchecked | It can turn positions into velocities |
| Conversion through a type outside the system erases dimensions | Native boundary conversions rely on review and tests |
| On GNAT 12, a unit with any error also prints false size mismatches from `opencv-internal-c_api.ads` | Controls must match the intended diagnostic |

`System.Dim.Mks` uses `Long_Long_Float`, which matches neither `cv::Quatf`
nor `cv::Quatd`. It works with the pure Ada matrix product, but quaternion
instances need `Generic_Mks (Float)` or `Generic_Mks (Long_Float)`.

## Implemented architecture

Usage is described in [dimensional-rotations.md](dimensional-rotations.md).

- `OpenCV.Core.Generic_Matrix_Vector_Products`: independent of quaternions,
  pure Ada. `Multiply` and `"*"` accept any finite matrix; `Rotate` requires a
  proper rotation.
- `OpenCV.Core.Generic_Quaternions`: formals `Real_Type`, `Matrices` and
  `Vectors`; nested `Rotations` for quantity vectors and `Angles` for angles.
- Quaternion operations are delegated to `OpenCV.Core.Quaternions`. The
  existing API is therefore not rebuilt on the generic one: its sources,
  types and behaviour are unchanged.
- One difference: the generic `Rotate` multiplies the native rotation matrix
  by the vector in Ada. Tests allow 2.0E-6 (Float32) and 4.0E-15 (Float64)
  against the existing `Rotate`.
- Overflow and validity checks are suppressed in the generic bodies, so that
  consumers using `-gnateF` or `-gnatVa` still get `OpenCV_Error`.

No file under `cpp/` or `src/internal/` changed. No public semantic validation
is duplicated in the C++ shim.

## Tests added

- 12 AUnit cases (2,097 to 2,109).
- `tests/test_gnat12_dimensional_controls.py`: 26 rejected and 9 accepted
  sources, plus `Long_Long_Float` and `-gnatc` behaviour. It runs under the
  existing GNAT 12 controls workflow.
- `tests/probes/dimensional_example.adb`, added to the compatibility workflow.
- Generic instantiations in the installed and Alire consumers.

## Proof-of-concept controls

On each compiler, two executables pass and 42 compile checks pass: 24
rejected units (each matched against its expected diagnostic), 17 accepted
units (positive controls, and `gap_*` files recording limitations) and one
`-gnatc` check.

Sources and logs are outside the repository, in
`/home/zboll/git/opencv/core-quat-001-r2-poc`: `clean/`,
`controls-gnat12.log`, `controls-gnat16.log` and `baseline-gnat12-logs/`.

```sh
GPR_PROJECT_PATH=<Core checkout> sh clean/run_controls.sh "$PWD/clean" /tmp/poc-obj
```

## Implications for dependent work (inferred, not tested)

- PR #109: not modified. It changes six files that the R2 candidate also
  changes (`CHANGELOG.md`, the compatibility workflow, `tests/.gitignore`,
  both consumer programs and `mat_tests.adb`), so restacking it may conflict.
- Generic affine transforms: the dimensionless linear part can use the same
  product, with a translation in the caller's length vector.
- CORE-DUALQUAT-001: the dual part carries length. A record of `Real_Type`
  would reject it, so it needs array instances to carry the dimension.
- GNATdoc publication: formal packages and nested generics are a new shape,
  in addition to the existing enhancer blocker.

## Qualification

Linux x86-64. Logs are in
`/home/zboll/git/opencv/core-quat-001-r2-evidence` and are unmodified.

### Lanes on the runtime candidate

| Gate | 4.1.0 | 4.6.0 | 4.10.0 | 5.0.0 | 5.1.0 |
| --- | --- | --- | --- | --- | --- |
| AUnit | 2,109 | 2,109 | 2,109 | 2,109 | 2,109 |
| Quaternion shim probe, native and ASan/UBSan | 7 (unavailable) | 65 | 65 | 65 | 65 |
| Other native, sanitized and layout controls | pass | pass | pass | pass | pass |
| C ABI exports against the baseline | identical | identical | identical | identical | identical |
| Dimensional example, installed and relocated consumer | pass | pass | pass | pass | pass |
| Independent Alire consumer | **fail** | pass | **fail** | **fail** | **fail** |
| Lane exit status | 1 | 0 | 1 | 1 | 1 |

The Alire consumer also fails on the unchanged baseline `6cf35d1` in the same
four images. On 4.1, 5.0 and 5.1 Alire reports the `opencv` external dependency
as unavailable. On 4.10 the program passes and the isolation check then needs
`python3`, which the image lacks.

On 4.1, tests that need native quaternions return early; the unavailable
behaviour and the pure matrix products are what is asserted there. Where the
Alire consumer cannot resolve `opencv`, its generic instantiations were not
built; they were on 4.6 and the host.

### Other gates on the runtime candidate

| Gate | Result |
| --- | --- |
| GNAT 12.2 production script, AUnit 2,109, installed consumers | pass |
| Compile controls: GNAT 12.2, AArch64 GNAT 12.2 (compile only) | 12/12 each |
| Dimensional compile controls, GNAT 16.1 | 4/4 |
| Debian 12 checkout-free, Alire-free consumer | pass |
| Host 4.10: AUnit 2,109, installed, root-value, relocatable, Alire | pass |
| API audit (`--allow-incomplete`), portable scope | pass |
| `tests/coverage` | 101 tests, 1 skipped |
| Cross-configuration and install, module bridge, AdaCore 25 synthetic | 56, 3, 7 pass |

These results are carried forward to the tooling commit and the pushed head:
`src/`, `cpp/`, `tests/`, `containers/`, `.github/`, the GPR files and
`alire.toml` are unchanged since `26055a5`.

Not run: macOS, Windows, Ubuntu ARM64 and full AArch64 lanes, GNATprove (no
SPARK code) and GNATcov.

## Documentation gates

GNATdoc 26.0.0 documents the new packages with 0 warnings: 202 native pages
(198 at R1).

### Parser correction

The source index named both new specifications after their formal package
`Matrices` and stopped at `duplicate source package`. It now skips formal
packages; duplicate detection and every source pin are unchanged. All 197 R1
specifications parse as before, and seven new tests cover the change (six fail
and one errors against the old parser).

| Tree | `generate_docs.sh` | Script tests |
| --- | --- | --- |
| `main` | **passes** (196 pages) | 360; 9 errors, 7 skipped |
| R1 `6cf35d1` | fails: `public source inventory changed` | 360; 1 failure, 91 errors, 38 skipped |
| R2 `821f0e3` | fails: `public source inventory changed` | 367; 1 failure, 91 errors, 38 skipped |

The failing test names are identical for R1 and R2. All 9 errors on `main`
arise because a fresh clone has no `.doc-tools` directory, and they also occur
on R1 and R2.

Control for the parser change: on a fresh `main` checkout with only the three
changed scripts overlaid, `generate_docs.sh` also passes, and all 573 published
files are byte-identical to those from unmodified `main`.

There the script tests number 367 and end with the same 9 errors and 7 skips as
unmodified `main`, so the seven new tests pass with publication working.

### What blocks publication

The failure is **not** attributable to the upstream enhancer alone.

1. **Core pin.** The reviewed inventory expects 195 specifications; `main` has
   195, R1 197 and R2 199. It moves only with a reviewed requalification.
2. **Core index gaps** behind that pin: operator functions, formal packages and
   nested package pages. Eight of the 26 unmatched declarations already exist
   at R1.
3. **Enhancer v0.1.10** rejects the second matrix instance and both new generic
   packages. v0.1.10 is the latest release; its pull request 58 is open and
   addresses the matrix instance only.

Details and reproductions:
[matrix instance](quaternion-qualification/enhancer-0.1.10-blocker.md),
[formal packages and index gaps](quaternion-qualification/generic-formal-package-blocker.md).

### Publication inputs

`publication-inputs/core-quat-001-r2-publication-inputs.tar.gz` in the evidence
directory holds the `821f0e3` source tree, generated configuration, unenhanced
GNATdoc output and log, with per-file checksums. SHA-256:
`7171519d5980964efa1dd6564c5d4e7a9ffd4444911ffe7859522643f127132d`.
The staged enhancer input cannot be produced while the inventory pin fails.
