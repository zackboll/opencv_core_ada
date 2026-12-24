# CORE-QUAT-001-R2: generic quaternions and GNAT dimensions

**Status:** the Phase 1 gate below was resolved by choosing option B. The
production packages are implemented; qualification of the candidate commit is
in progress.

## Identities

| Item | Value |
| --- | --- |
| Baseline commit (local, remote, PR #108 head) | `6cf35d155ff07cd9ca37db9c1da5f67ea9e840b1` |
| Baseline tree | `e5750aa214f10eca95d9a6b02f4150df5377d7de` |
| PR #108 | open, draft, unchanged |
| PR #109 head | `5d0d2b08e66aec93b4f93b94f71277ab9a75d3a7`, not modified |

## Compilers

- GNAT 12.2.0, Debian 12, OpenCV 4.6.0.
- GNAT 16.1.0 (Alire-pinned), Debian 13 host, OpenCV 4.10.0.

The unchanged baseline passed `tests/gnat12/run_production.sh` with
2,097 of 2,097 AUnit cases.

## Finding that stops the work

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

Recommendation: B for angles, and a distinct `Fraction` type (as in C) for
`T` and tolerances, where literals such as `0.5` need no conversion.
Under B, a dimensionless ratio is still accepted as an angle, because MKS
itself defines it that way. A `Fraction` type rejects a length passed
directly, but not an explicit `Fraction (Length)` conversion.

## What works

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

## Architecture proposed for the production phases

- `Generic_Matrix_Vector_Products`: independent of quaternions, pure Ada,
  `Multiply` and `"*"`. A `Rotate` there would have to validate that the
  matrix is a proper rotation.
- `Generic_Quaternions`: formals `Real_Type`, `Matrices`, `Vectors`, with
  nested generics for quantity vectors and angles. Native work goes through
  the existing C ABI, so no export is added.

Open obligation, not covered by the proof of concept: the Ada product must
reject non-finite inputs and overflowing results, to match the existing
`OpenCV_Error` contract.

## Controls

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

- PR #109: no change needed now.
- Generic affine transforms: the dimensionless linear part can use the same
  product, with a translation in the caller's length vector.
- CORE-DUALQUAT-001: the dual part carries length. A record of `Real_Type`
  would reject it, so it needs array instances to carry the dimension.
- GNATdoc publication: formal packages and nested generics are a new shape,
  in addition to the existing enhancer blocker.

## Not done

Production packages, AUnit tests, the five-version OpenCV matrix,
sanitizers, ABI and layout checks, consumers, GNATdoc and API audit.
