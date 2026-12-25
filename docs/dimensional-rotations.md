# Generic rotations and GNAT dimensions

Two packages let an application keep its own numeric types while OpenCV does
the quaternion mathematics:

- `OpenCV.Core.Generic_Matrix_Vector_Products` multiplies a 3 x 3 matrix by a
  3-vector. It is pure Ada and works on every supported OpenCV release.
- `OpenCV.Core.Generic_Quaternions` provides quaternions backed by native
  `cv::Quatf` or `cv::Quatd` (OpenCV 4.5.1 or newer).

[`dimensional_example.adb`](../tests/probes/dimensional_example.adb) is a
complete program using both, with an application-defined dimension system
([`example_units.ads`](../tests/probes/example_units.ads)) and
`System.Dim.Generic_Mks`.

For rotation combined with translation, scale or shear, see
[generic affine transformations](dimensional-affine.md).

## Instantiation and type identity

You instantiate `Fixed_Matrices` and `Vectors` yourself and pass the instances
in. The generic packages use those exact types, so
`To_Rotation_Matrix` assigns straight into your matrix and a rotated position
is your position vector type:

```ada
package DCM is new OpenCV.Core.Fixed_Matrices (Real, 3, 3);
package Axes is new OpenCV.Core.Vectors (Real, 3);
package Positions is new OpenCV.Core.Vectors (Length, 3);

package Attitude is new OpenCV.Core.Generic_Quaternions (Real, DCM, Axes);
package Turn_Positions is new Attitude.Rotations (Positions);
package Products is new
  OpenCV.Core.Generic_Matrix_Vector_Products (Real, DCM, Positions);

R : constant DCM.Matrix := Attitude.To_Rotation_Matrix (Q);
A : constant Positions.Vector := Products."*" (R, Start);
B : constant Positions.Vector := Turn_Positions.Rotate (Q, Start);
```

Instantiate `Rotations` and the products package once for each quantity:
directions, positions, velocities and so on. The elements of a vector package
must statically match `Real_Type`, so a range-constrained quantity subtype
cannot be used with an unconstrained `Real_Type`.

## Multiplication is not always rotation

`Multiply` and `"*"` accept any finite matrix, including scales and shears.
`Rotate` also requires a proper rotation matrix: orthonormal within 1.0E-4
(single) or 1.0E-8 (double), with a positive determinant.

## Range constraints and suppressed checks

A vector or angle type may have a range constraint. These behaviors do not
change when the application compiles the instances with `-gnatp`, or under
`pragma Suppress`:

| Case | Exception |
| --- | --- |
| A finite product result outside the range of `Real_Type` | `Constraint_Error` |
| A finite rotation vector component outside the range of `Angle_Type` | `Constraint_Error` |
| A product result or scaled component that is not finite | `OpenCV_Error` |
| A product operand that is NaN, infinite or outside the range of `Real_Type` | `OpenCV_Error` |
| A matrix that is not a rotation, passed to `Rotate` | `OpenCV_Error` |
| Non-finite input, non-finite native result or native failure | `OpenCV_Error` |

Only the range checks on the two results are forced on; nothing else in your
build changes. Checks in your own code follow your own settings. With checks
suppressed, converting or assigning a value to a constrained subtype before or
after a call is not checked. GNAT ignores dimension aspects, not range
constraints, so this applies to dimensioned subtypes too.

## Conventions

A quaternion is `W + X i + Y j + Z k`, with `W` the scalar part. `"*"` is the
Hamilton product. Rotations are active and right-handed, and matrices act on
column vectors. `Compose (First, Second)` is `Second * First`. `Q` and `-Q`
are the same rotation; use `Same_Rotation`.

## Angles

Angle operations live in a nested package that you give your angle type, a
vector package for rotation vectors and the value of one radian:

```ada
package Turns is new Attitude.Angles (Angle, Triples, Radian);
Q := Turns.From_Axis_Angle ((0.0, 0.0, 1.0), (Value => Quarter_Turn));
```

Values are divided by `One_Radian` before native code and multiplied by it on
the way back. For degrees, pass 180 / pi.

The angle is a record because GNAT only checks the dimension of an argument
when the parameter is itself dimensioned. `System.Dim.Mks` makes `Angle`
dimensionless, so a plain parameter would accept a length or an angular rate.

Interpolation parameters have the type `Fraction` and must lie in 0.0 .. 1.0.
Tolerances have the type `Tolerance_Value`; `Same_Rotation` requires 0.0 ..
1.0, like the non-generic API. Literals such as `0.5` need no conversion.

## Native precision

`Real_Type` must be IEEE binary32 or binary64, judged by radix, mantissa,
exponent limits and denormals. Other formats and range-constrained types are
rejected at instantiation. `System.Dim.Mks` itself uses `Long_Long_Float`:
on x86-64 that is 80-bit, so use `System.Dim.Generic_Mks (Long_Float)` or
`(Float)` for quaternions. The matrix product accepts it. Where
`Long_Long_Float` is binary64, as on AArch64 Linux, quaternions accept it too.

## Conversion boundaries and limitations

Conversions between your type and the native precision happen inside the
package and are exact, because only binary32 and binary64 are accepted. Angles
cross that boundary in radians. Vectors of physical quantities are not sent to
native code: they are multiplied in Ada by the rotation matrix.

Three limits matter most:

1. **MKS cannot tell a ratio from a plane angle.** Both are dimensionless, so
   `(Value => Arc_Length / Radius)` and `(Value => Width / Height)` are
   accepted alike. A system with angle as a base dimension rejects both.
2. **Explicit conversions can bypass the checks.** GNAT rejects a direct
   conversion between two dimensioned scalar subtypes, such as
   `Time (Some_Length)`, but not a route through a type outside the system,
   such as `Time (Float (Some_Length))`, nor an array type conversion.
3. **Native quaternions exist only for binary32 and binary64.**

GNAT's dimension checking has gaps that these packages cannot close:

| Accepted by the compiler | Why |
| --- | --- |
| A ratio such as `m / m` as an MKS angle | MKS defines angles as dimensionless |
| `Velocities.Vector (Position)` | Array type conversions are not checked |
| `Fraction (Elapsed_Time)` | Explicit conversion to a distinct type |
| A length returned by an expression function declared as a time | Those results are not checked |
| `Angles` instantiated with `Length` and one metre | The library cannot know which quantity is an angle |

Semantics-only compilation (`gcc -gnatc`) does not check generic instance
bodies, so it accepts instantiations that a normal build rejects.

On GNAT 12, a unit that has any error also reports size mismatches from the
internal file `opencv-internal-c_api.ads`. Fix the first diagnostic that names
your own file.
