# Generic affine transformations and GNAT dimensions

`OpenCV.Core.Generic_Affine_Transforms` maps `p -> L * p + t` over your own
types. `L` is a dimensionless 3 x 3 matrix; `t` is a translation in your
position quantity. It works with OpenCV 4.1 through 5.1; the two quaternion
operations need 4.5.1.

[`dimensional_affine_example.adb`](../tests/probes/dimensional_affine_example.adb)
is a complete program with an application-defined dimension system
([`example_units.ads`](../tests/probes/example_units.ads)) and
`System.Dim.Generic_Mks`. The compatibility workflow builds and runs it.
[Generic rotations](dimensional-rotations.md) describes the quaternion and
matrix-vector packages it builds on.

## Representation

`L` and `t` are stored separately. A 4 x 4 homogeneous matrix holding both
would need elements of two physical dimensions, which an Ada array cannot
express. A homogeneous matrix is available on request, as plain numbers, with
a unit that you state.

## Instantiation

You instantiate the array, quaternion and product packages and pass them in,
so every result has your exact type:

```ada
package DCM is new OpenCV.Core.Fixed_Matrices (Real, 3, 3);
package Axes is new OpenCV.Core.Vectors (Real, 3);
package Positions is new OpenCV.Core.Vectors (Length, 3);
package Velocities is new OpenCV.Core.Vectors (Speed, 3);

package Attitude is new OpenCV.Core.Generic_Quaternions (Real, DCM, Axes);
package Position_Products is new
  OpenCV.Core.Generic_Matrix_Vector_Products (Real, DCM, Positions);
package Velocity_Products is new
  OpenCV.Core.Generic_Matrix_Vector_Products (Real, DCM, Velocities);

package Poses is new OpenCV.Core.Generic_Affine_Transforms
  (Real, DCM, Axes, Attitude, Positions, Position_Products);
package Pose_Velocities is new
  Poses.Free_Vectors (Velocities, Velocity_Products);
```

Instantiate `Free_Vectors` once for each quantity: velocity, acceleration,
angular velocity and so on.

## Points and free vectors

| You have | Call | Result |
| --- | --- | --- |
| A position | `Poses.Transform_Point` | `L * p + t` |
| A dimensionless direction | `Poses.Transform_Vector` | `L * v` |
| A velocity, acceleration or other quantity | `Transform_Vector` of a `Free_Vectors` instance | `L * v` |
| A displacement (same type as a position) | `Free_Vectors (Positions, Position_Products)` | `L * d` |

The translation is never added to a free vector. A velocity cannot be passed
to `Transform_Point`, and the translation cannot be added to a velocity: both
fail to compile.

The compiler cannot tell a displacement from a position, because they have the
same type. Use separate vector packages, or a `Free_Vectors` instance over
positions, to keep them apart.

Angular velocity is a pseudovector: `L * v` is its transformation only when
`L` is a proper rotation. Surface normals under a non-rigid map need the
inverse transpose.

## Static transformations only

A `Transform` is a fixed map between two frames. If the frames move relative
to each other, a velocity in one frame is not just the rotated velocity in the
other:

```
v_world = R * v_body + v_origin + omega x (R * p_body)
```

Accelerations add Coriolis, centripetal and Euler terms. The package does not
model any of these.

## General and rigid transformations

| Constructor | Accepts |
| --- | --- |
| `From_Linear` | any finite `L`: scale, shear, reflection, singular |
| `From_Rotation_Matrix` | a proper rotation within `Rigid_Tolerance` |
| `From_Quaternion` | a quaternion of norm at least 1.0E-6 |

`Rotation_Matrix` and `To_Quaternion` extract the rotation of a rigid value and
raise `OpenCV_Error` for any other. `Inverse` uses the rules of
`OpenCV.Core.Affine_Transforms.Inverse` on `L`; its translation is
`-(L**-1 * t)`.

## Homogeneous matrices and units

```ada
package Matrix_4 is new OpenCV.Core.Fixed_Matrices (Real, 4, 4);
package In_Millimetres is new
  Poses.Homogeneous (Matrix_4, (others => 1.0E-3 * Meter));

M : constant Matrix_4.Matrix := In_Millimetres.To_Matrix (Pose);
```

Column 3 holds `t / u`, where `u` is the unit you give. There is no default.
The three components must be equal, positive and finite, or the conversion
raises `OpenCV_Error`. A unit of the wrong dimension is rejected at compile
time. Division and multiplication by `u` round, so a round trip is exact only
for units such as powers of two.

`(others => ...)` is accepted as the actual. With GNAT, a unit that lacks a
dimension, such as `(others => 1.0)`, is rejected when positions carry one.

## Precision and errors

`Real_Type` must be IEEE binary32 or binary64 without a range constraint, as
for quaternions. Composition and inversion of `L` are evaluated by native
`cv::Affine3`, and quaternion conversions by native `cv::Quat`, at that
precision. The rigidity test and the exact singularity test run in Ada, as in
the non-generic API. Translations and quantity vectors are multiplied in Ada,
so they are never sent to native code.

Non-finite inputs and results raise `OpenCV_Error`. The Ada arithmetic is not
rescaled: an overflowing intermediate term raises even when the exact result
would be representable. The non-generic API has a rescaling step for extreme
translations in `Inverse`; the generic one does not.

## Suppressed checks

The package raises its exceptions from explicit tests, not from Ada run-time
checks, so `-gnatp` or `pragma Suppress` does not change them. No element type
here can have a range constraint: `Real_Type` cannot, and the positions,
quantities and homogeneous elements must statically match it. Range-constrained
angle and product types are covered by
[generic rotations](dimensional-rotations.md#range-constraints-and-suppressed-checks).

Checks in your own code follow your own settings.

## Streams

`'Write` stores 12 numbers, the rows of `[L t]`. There is no unit or precision
marker, so the writer and reader must use the same position unit and type.
`'Read` rejects NaN and infinity with `Data_Error` and leaves its target
unchanged. Representation copies (unchecked conversion, `Sequential_IO`) are
not validated.

## Limits of dimension checking

| Accepted by the compiler | Why |
| --- | --- |
| `Positions.Vector (Velocity)` | Array type conversions are not checked |
| A displacement passed to `Transform_Point` | Same type as a position |
| `Positions` instantiated with velocities or another quantity | The library cannot know which quantity is a position |
| A value routed through a type outside the dimension system | Conversions are not checked |

GNAT checks dimensions when it compiles an instance. Semantics-only
compilation (`-gnatc`) does not.
