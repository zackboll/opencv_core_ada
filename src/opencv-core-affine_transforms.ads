with Ada.Streams;
with OpenCV.Core.Float32_Matx3x3;
with OpenCV.Core.Float32_Matx4x4;
with OpenCV.Core.Float32_Vec3;
with OpenCV.Core.Float64_Matx3x3;
with OpenCV.Core.Float64_Matx4x4;
with OpenCV.Core.Float64_Vec3;
with OpenCV.Core.Quaternions;

--  Native OpenCV 3-D affine transformations (cv::Affine3f and cv::Affine3d)
--  as Ada values.
--
--  Float32_Affine3 and Float64_Affine3 are values with no native handle,
--  heap allocation or finalization; assignment copies. Construction,
--  extraction, composition, inversion and point transformation are evaluated
--  by native cv::Affine3 in the C++ shim; this package adds Ada argument
--  validation and exception translation.
--
--  A value represents the map p -> L * p + t, where L is a 3 x 3 linear part
--  and t a translation, stored as the 4 x 4 homogeneous matrix
--
--     [ L  t ]
--     [ 0  1 ]
--
--  Conventions:
--
--  * Column vectors. A point is a column vector multiplied on the right:
--    p' = L * p + t.
--  * Indexing. Matrix elements are (Row, Column) from zero. L is rows and
--    columns 0 .. 2, t is column 3 of rows 0 .. 2, and row 3 is
--    (0, 0, 0, 1).
--  * Composition. A * B is the matrix product: B is applied first, then A.
--    Compose (First, Second) is Second * First. Composition is not
--    commutative.
--  * Coordinate direction. When a value holds the pose of frame B in frame
--    A, it maps coordinates expressed in B to coordinates expressed in A:
--    P_In_A = Transform_Point (A_From_B, P_In_B). Chains read inward,
--    A_From_C = A_From_B * B_From_C, and B_From_A = Inverse (A_From_B).
--  * Translation. t is the image of the origin and is expressed in the
--    destination frame. It affects positions (Transform_Point) and not
--    directions (Transform_Vector).
--  * Rotation angles are radians, right-handed, and rotate vectors (active
--    rotation). A rotation vector is the unit axis scaled by the angle.
--  * Quaternions follow OpenCV.Core.Quaternions: Hamilton order, W scalar
--    part, and Q equivalent to -Q.
--
--  General and rigid transformations. L is any finite 3 x 3 matrix: it may
--  scale non-uniformly, shear, reflect or be singular, and no operation
--  assumes that it is a rotation. A rigid-body transformation is one whose L
--  is a proper rotation (orthonormal with determinant +1); test this with
--  Is_Rigid. Values built from a rotation vector or quaternion are rigid,
--  and composing or inverting rigid values stays rigid up to rounding.
--
--  Worked example: a sensor mounted 1.0 m ahead of a robot base and turned
--  90 degrees about the base Z axis, with the base at (10, 0, 0) in the
--  world.
--
--     declare
--        use OpenCV.Core.Affine_Transforms;
--        Half_Pi           : constant Float64_Value := Ada.Numerics.Pi / 2.0;
--        World_From_Base   : constant Float64_Affine3 :=
--          From_Rotation_Vector ((0.0, 0.0, 0.0), (10.0, 0.0, 0.0));
--        Base_From_Sensor  : constant Float64_Affine3 :=
--          From_Rotation_Vector ((0.0, 0.0, Half_Pi), (1.0, 0.0, 0.0));
--        World_From_Sensor : constant Float64_Affine3 :=
--          World_From_Base * Base_From_Sensor;
--        Seen              : constant OpenCV.Core.Float64_Vec3.Vector :=
--          Transform_Point (World_From_Sensor, (2.0, 0.0, 0.0));
--        --  Seen is (11.0, 2.0, 0.0) within rounding.
--        Back              : constant OpenCV.Core.Float64_Vec3.Vector :=
--          Transform_Point (Inverse (World_From_Sensor), Seen);
--        --  Back is (2.0, 0.0, 0.0) within rounding.
--     begin
--        null;
--     end;
--
--  Availability. cv::Affine3 is present on every supported OpenCV release
--  (4.1 through 5.1). Only From_Quaternion and Rotate_By_Quaternion need
--  native quaternions; when OpenCV.Core.Quaternions.Is_Available is False
--  they raise OpenCV_Error.
--
--  Non-finite behavior. Every input element, component and tolerance must be
--  finite, and every native result is checked to be finite (so overflow is
--  reported); violations raise OpenCV_Error. A transformation value produced
--  by this package therefore never contains NaN or infinity and always has
--  the row (0, 0, 0, 1). Stream input enforces the same invariant. Features
--  that copy the object representation bypass it: unchecked conversions,
--  address overlays, Ada.Sequential_IO, Ada.Direct_IO and System.Storage_IO.
--
--  Streams. 'Write and 'Output write the 16 elements of the 4 x 4 matrix row
--  by row, each with the predefined 'Write of Float32_Value or Float64_Value,
--  with no header, tag or precision marker. 'Read and 'Input accept that
--  representation and apply the checks of From_Matrix:
--
--  * Ada.IO_Exceptions.Data_Error is raised when an element is NaN or
--    infinite or row 3 is not (0, 0, 0, 1). All 16 elements have then been
--    consumed.
--  * Ada.IO_Exceptions.End_Error is raised when the stream ends inside a
--    value. Other exceptions raised by the stream propagate unchanged.
--
--  A failed 'Read leaves its target unchanged. In a 'Read of a composite
--  value, components already read keep their new, valid, values. Data that
--  happens to be a valid affine matrix is accepted whatever wrote it, so
--  stream input is not an integrity or precision check.
--
--  Singular behavior. A singular linear part is valid for construction,
--  composition and point transformation. Only Inverse rejects it.

package OpenCV.Core.Affine_Transforms is

   --  Single-precision affine transformation (native cv::Affine3f). The
   --  default value is the identity transformation. Predefined "=" compares
   --  the matrix elements exactly.
   type Float32_Affine3 is private;

   --  Double-precision affine transformation (native cv::Affine3d). The
   --  default value is the identity transformation. Predefined "=" compares
   --  the matrix elements exactly.
   type Float64_Affine3 is private;

   --  Largest deviation from orthonormality, per element of L * L^T - I,
   --  accepted for a single-precision rotation.
   Float32_Rigid_Tolerance : constant :=
     OpenCV.Core.Quaternions.Float32_Rotation_Matrix_Tolerance;

   --  Largest deviation from orthonormality, per element of L * L^T - I,
   --  accepted for a double-precision rotation.
   Float64_Rigid_Tolerance : constant :=
     OpenCV.Core.Quaternions.Float64_Rotation_Matrix_Tolerance;

   --  Default limit for single-precision Inverse on the ratio of the smallest
   --  to the largest singular value of L.
   Float32_Singular_Tolerance : constant := 1.0E-6;

   --  Default limit for double-precision Inverse on the ratio of the smallest
   --  to the largest singular value of L.
   Float64_Singular_Tolerance : constant := 1.0E-12;

   --  Single-precision operations.

   --  The identity transformation (native cv::Affine3f::Identity). The
   --  expected type selects the precision.
   --  @return The identity.
   --  @exception OpenCV_Error Raised when the native call fails.
   function Identity return Float32_Affine3;

   --  Transformation from a 4 x 4 homogeneous affine matrix.
   --  @param Matrix Finite matrix whose row 3 is exactly (0, 0, 0, 1).
   --  Projective matrices are not affine transformations and are rejected.
   --  @return The transformation.
   --  @exception OpenCV_Error Raised when an element is not finite or row 3
   --  is not (0, 0, 0, 1).
   function From_Matrix
     (Matrix : OpenCV.Core.Float32_Matx4x4.Matrix) return Float32_Affine3;

   --  General transformation p -> Linear * p + Translation. Linear need not
   --  be a rotation.
   --  @param Linear The 3 x 3 linear part.
   --  @param Translation The translation.
   --  @return The transformation.
   --  @exception OpenCV_Error Raised when an input is not finite.
   function From_Linear
     (Linear      : OpenCV.Core.Float32_Matx3x3.Matrix;
      Translation : OpenCV.Core.Float32_Vec3.Vector := (0.0, 0.0, 0.0))
      return Float32_Affine3;

   --  Rigid transformation that rotates by a rotation vector (native
   --  Rodrigues formula) and then translates. A rotation angle below the
   --  native threshold (binary64 epsilon) gives exactly the identity
   --  rotation.
   --  @param Rotation Unit axis times angle in radians.
   --  @param Translation The translation.
   --  @return The transformation.
   --  @exception OpenCV_Error Raised when an input is not finite or the
   --  angle overflows.
   function From_Rotation_Vector
     (Rotation    : OpenCV.Core.Float32_Vec3.Vector;
      Translation : OpenCV.Core.Float32_Vec3.Vector := (0.0, 0.0, 0.0))
      return Float32_Affine3;

   --  Rigid transformation that rotates by a quaternion and then translates.
   --  The quaternion is normalized, and Q and -Q give the same value.
   --  @param Rotation The orientation; it need not be unit length.
   --  @param Translation The translation.
   --  @return The transformation.
   --  @exception OpenCV_Error Raised when quaternions are unavailable, an
   --  input is not finite, or the quaternion norm is below 1.0E-6 or
   --  overflows.
   function From_Quaternion
     (Rotation    : OpenCV.Core.Quaternions.Float32_Quaternion;
      Translation : OpenCV.Core.Float32_Vec3.Vector := (0.0, 0.0, 0.0))
      return Float32_Affine3;

   --  The 4 x 4 homogeneous matrix.
   --  @param Transform The transformation.
   --  @return The matrix; row 3 is (0, 0, 0, 1).
   function To_Matrix
     (Transform : Float32_Affine3) return OpenCV.Core.Float32_Matx4x4.Matrix;

   --  The 3 x 3 linear part L. It is a rotation only when Is_Rigid is True.
   --  To obtain the orientation of a rigid value as a quaternion, pass the
   --  result to OpenCV.Core.Quaternions.From_Rotation_Matrix, which rejects
   --  matrices that are not rotations.
   --  @param Transform The transformation.
   --  @return The linear part.
   --  @exception OpenCV_Error Raised when the native call fails.
   function Linear_Part
     (Transform : Float32_Affine3) return OpenCV.Core.Float32_Matx3x3.Matrix;

   --  The translation t, the image of the origin.
   --  @param Transform The transformation.
   --  @return The translation.
   --  @exception OpenCV_Error Raised when the native call fails.
   function Translation
     (Transform : Float32_Affine3) return OpenCV.Core.Float32_Vec3.Vector;

   --  Matrix product Left * Right: apply Right first, then Left.
   --  @param Left The transformation applied second.
   --  @param Right The transformation applied first.
   --  @return The composed transformation.
   --  @exception OpenCV_Error Raised when the result overflows.
   function "*" (Left, Right : Float32_Affine3) return Float32_Affine3;

   --  The single transformation equivalent to applying First, then Second.
   --  @param First The transformation applied first.
   --  @param Second The transformation applied second.
   --  @return Second * First.
   --  @exception OpenCV_Error Raised when the result overflows.
   function Compose (First, Second : Float32_Affine3) return Float32_Affine3;

   --  Inverse of a general affine transformation, computed by native LU
   --  decomposition of the homogeneous matrix.
   --
   --  Three separate conditions reject a value. None depends on the
   --  translation.
   --
   --  * Exact singularity: the determinant of the stored elements of L is
   --    zero. It is evaluated without rounding and rejected at every
   --    Tolerance.
   --  * Ill-conditioning: with a positive Tolerance, the smallest singular
   --    value of L is not greater than Tolerance times the largest. The
   --    singular values are computed natively with rounding; in double
   --    precision a ratio below about 1.0E-150 may be computed as zero and
   --    rejected. A Tolerance of 0.0 disables this test.
   --  * Numerical singularity: native LU computes, with rounding, a pivot
   --    smaller in absolute value than its fixed floor (about 1.2E-6 in
   --    single and 2.2E-14 in double precision). This also rejects a
   --    uniformly tiny but well-conditioned scale, and can reject an
   --    invertible value whose pivot is lost to cancellation.
   --
   --  An accepted ill-conditioned value loses accuracy roughly in proportion
   --  to its condition number. With a Tolerance of 0.0 an invertible but
   --  badly conditioned value can give a result with no correct digits.
   --
   --  Elements within a factor of 16 of the largest finite value are rescaled
   --  by a power of two around the native decomposition so that it cannot
   --  overflow; the pivot floor is then up to 16 times higher relative to the
   --  unscaled linear part.
   --  @param Transform The transformation to invert.
   --  @param Tolerance Reciprocal condition limit, in 0.0 .. 1.0.
   --  @return The inverse.
   --  @exception OpenCV_Error Raised when Transform is exactly singular,
   --  ill-conditioned or numerically singular, Tolerance is not in
   --  0.0 .. 1.0, or the result overflows.
   function Inverse
     (Transform : Float32_Affine3;
      Tolerance : Float32_Value := Float32_Singular_Tolerance)
      return Float32_Affine3;

   --  Maps a position: L * Point + t.
   --  @param Transform The transformation.
   --  @param Point The position.
   --  @return The transformed position.
   --  @exception OpenCV_Error Raised when the input is not finite or the
   --  result overflows.
   function Transform_Point
     (Transform : Float32_Affine3; Point : OpenCV.Core.Float32_Vec3.Vector)
      return OpenCV.Core.Float32_Vec3.Vector;

   --  Maps a direction or displacement: L * Vector, ignoring translation.
   --  Surface normals under non-rigid transformations need the inverse
   --  transpose instead.
   --  @param Transform The transformation.
   --  @param Vector The direction.
   --  @return The transformed direction.
   --  @exception OpenCV_Error Raised when the input is not finite or the
   --  result overflows.
   function Transform_Vector
     (Transform : Float32_Affine3; Vector : OpenCV.Core.Float32_Vec3.Vector)
      return OpenCV.Core.Float32_Vec3.Vector;

   --  Applies a further rotation about the destination origin, after
   --  Transform. Both L and the translation are rotated.
   --  @param Transform The transformation applied first.
   --  @param Rotation Rotation vector in radians.
   --  @return From_Rotation_Vector (Rotation) * Transform.
   --  @exception OpenCV_Error Raised when an input is not finite or the
   --  result overflows.
   function Rotate
     (Transform : Float32_Affine3; Rotation : OpenCV.Core.Float32_Vec3.Vector)
      return Float32_Affine3;

   --  As Rotate, with the rotation given as a matrix.
   --  @param Transform The transformation applied first.
   --  @param Rotation A proper rotation matrix within
   --  Float32_Rigid_Tolerance. For a general linear map compose with
   --  From_Linear instead.
   --  @return The rotated transformation.
   --  @exception OpenCV_Error Raised when Rotation is not a finite proper
   --  rotation or the result overflows.
   function Rotate_By_Matrix
     (Transform : Float32_Affine3;
      Rotation  : OpenCV.Core.Float32_Matx3x3.Matrix) return Float32_Affine3;

   --  As Rotate, with the rotation given as a quaternion.
   --  @param Transform The transformation applied first.
   --  @param Rotation The rotation; it need not be unit length.
   --  @return The rotated transformation.
   --  @exception OpenCV_Error Raised when quaternions are unavailable, an
   --  input is not finite, the quaternion norm is below 1.0E-6 or
   --  overflows, or the result overflows.
   function Rotate_By_Quaternion
     (Transform : Float32_Affine3;
      Rotation  : OpenCV.Core.Quaternions.Float32_Quaternion)
      return Float32_Affine3;

   --  Applies a further translation in the destination frame, after
   --  Transform. L is unchanged.
   --  @param Transform The transformation applied first.
   --  @param Offset The added translation.
   --  @return The translated transformation.
   --  @exception OpenCV_Error Raised when the input is not finite or the
   --  result overflows.
   function Translate
     (Transform : Float32_Affine3; Offset : OpenCV.Core.Float32_Vec3.Vector)
      return Float32_Affine3;

   --  Whether Transform is a rigid-body transformation: L orthonormal within
   --  Tolerance with a positive determinant. Translation is not considered.
   --  @param Transform The transformation.
   --  @param Tolerance Largest accepted element of abs (L * L^T - I), in
   --  0.0 .. 1.0.
   --  @return True for a proper rotation plus translation.
   --  @exception OpenCV_Error Raised when Tolerance is not in 0.0 .. 1.0.
   function Is_Rigid
     (Transform : Float32_Affine3;
      Tolerance : Float32_Value := Float32_Rigid_Tolerance) return Boolean;

   --  Double-precision operations. Each has the same contract as the
   --  corresponding single-precision operation above.

   --  The identity transformation (native cv::Affine3d::Identity).
   --  @return The identity.
   --  @exception OpenCV_Error As for the Float32 overload.
   function Identity return Float64_Affine3;

   --  Transformation from a 4 x 4 homogeneous affine matrix.
   --  @param Matrix Finite matrix whose row 3 is exactly (0, 0, 0, 1).
   --  @return The transformation.
   --  @exception OpenCV_Error As for the Float32 overload.
   function From_Matrix
     (Matrix : OpenCV.Core.Float64_Matx4x4.Matrix) return Float64_Affine3;

   --  General transformation p -> Linear * p + Translation.
   --  @param Linear The 3 x 3 linear part.
   --  @param Translation The translation.
   --  @return The transformation.
   --  @exception OpenCV_Error As for the Float32 overload.
   function From_Linear
     (Linear      : OpenCV.Core.Float64_Matx3x3.Matrix;
      Translation : OpenCV.Core.Float64_Vec3.Vector := (0.0, 0.0, 0.0))
      return Float64_Affine3;

   --  Rigid transformation from a rotation vector and translation. See the
   --  Float32 overload.
   --  @param Rotation Unit axis times angle in radians.
   --  @param Translation The translation.
   --  @return The transformation.
   --  @exception OpenCV_Error As for the Float32 overload.
   function From_Rotation_Vector
     (Rotation    : OpenCV.Core.Float64_Vec3.Vector;
      Translation : OpenCV.Core.Float64_Vec3.Vector := (0.0, 0.0, 0.0))
      return Float64_Affine3;

   --  Rigid transformation from a quaternion and translation. See the
   --  Float32 overload.
   --  @param Rotation The orientation; it need not be unit length.
   --  @param Translation The translation.
   --  @return The transformation.
   --  @exception OpenCV_Error As for the Float32 overload.
   function From_Quaternion
     (Rotation    : OpenCV.Core.Quaternions.Float64_Quaternion;
      Translation : OpenCV.Core.Float64_Vec3.Vector := (0.0, 0.0, 0.0))
      return Float64_Affine3;

   --  The 4 x 4 homogeneous matrix.
   --  @param Transform The transformation.
   --  @return The matrix; row 3 is (0, 0, 0, 1).
   function To_Matrix
     (Transform : Float64_Affine3) return OpenCV.Core.Float64_Matx4x4.Matrix;

   --  The 3 x 3 linear part. See the Float32 overload.
   --  @param Transform The transformation.
   --  @return The linear part.
   --  @exception OpenCV_Error As for the Float32 overload.
   function Linear_Part
     (Transform : Float64_Affine3) return OpenCV.Core.Float64_Matx3x3.Matrix;

   --  The translation, the image of the origin.
   --  @param Transform The transformation.
   --  @return The translation.
   --  @exception OpenCV_Error As for the Float32 overload.
   function Translation
     (Transform : Float64_Affine3) return OpenCV.Core.Float64_Vec3.Vector;

   --  Matrix product Left * Right: apply Right first, then Left.
   --  @param Left The transformation applied second.
   --  @param Right The transformation applied first.
   --  @return The composed transformation.
   --  @exception OpenCV_Error As for the Float32 overload.
   function "*" (Left, Right : Float64_Affine3) return Float64_Affine3;

   --  Apply First, then Second.
   --  @param First The transformation applied first.
   --  @param Second The transformation applied second.
   --  @return Second * First.
   --  @exception OpenCV_Error As for the Float32 overload.
   function Compose (First, Second : Float64_Affine3) return Float64_Affine3;

   --  Inverse of a general affine transformation. See the Float32 overload.
   --  @param Transform The transformation to invert.
   --  @param Tolerance Reciprocal condition limit, in 0.0 .. 1.0.
   --  @return The inverse.
   --  @exception OpenCV_Error As for the Float32 overload.
   function Inverse
     (Transform : Float64_Affine3;
      Tolerance : Float64_Value := Float64_Singular_Tolerance)
      return Float64_Affine3;

   --  Maps a position: L * Point + t.
   --  @param Transform The transformation.
   --  @param Point The position.
   --  @return The transformed position.
   --  @exception OpenCV_Error As for the Float32 overload.
   function Transform_Point
     (Transform : Float64_Affine3; Point : OpenCV.Core.Float64_Vec3.Vector)
      return OpenCV.Core.Float64_Vec3.Vector;

   --  Maps a direction: L * Vector, ignoring translation.
   --  @param Transform The transformation.
   --  @param Vector The direction.
   --  @return The transformed direction.
   --  @exception OpenCV_Error As for the Float32 overload.
   function Transform_Vector
     (Transform : Float64_Affine3; Vector : OpenCV.Core.Float64_Vec3.Vector)
      return OpenCV.Core.Float64_Vec3.Vector;

   --  Further rotation about the destination origin. The rotation matrix is
   --  evaluated in double precision.
   --  @param Transform The transformation applied first.
   --  @param Rotation Rotation vector in radians.
   --  @return From_Rotation_Vector (Rotation) * Transform.
   --  @exception OpenCV_Error As for the Float32 overload.
   function Rotate
     (Transform : Float64_Affine3; Rotation : OpenCV.Core.Float64_Vec3.Vector)
      return Float64_Affine3;

   --  Further rotation given as a matrix. See the Float32 overload.
   --  @param Transform The transformation applied first.
   --  @param Rotation A proper rotation matrix within
   --  Float64_Rigid_Tolerance.
   --  @return The rotated transformation.
   --  @exception OpenCV_Error As for the Float32 overload.
   function Rotate_By_Matrix
     (Transform : Float64_Affine3;
      Rotation  : OpenCV.Core.Float64_Matx3x3.Matrix) return Float64_Affine3;

   --  Further rotation given as a quaternion. See the Float32 overload.
   --  @param Transform The transformation applied first.
   --  @param Rotation The rotation; it need not be unit length.
   --  @return The rotated transformation.
   --  @exception OpenCV_Error As for the Float32 overload.
   function Rotate_By_Quaternion
     (Transform : Float64_Affine3;
      Rotation  : OpenCV.Core.Quaternions.Float64_Quaternion)
      return Float64_Affine3;

   --  Further translation in the destination frame.
   --  @param Transform The transformation applied first.
   --  @param Offset The added translation.
   --  @return The translated transformation.
   --  @exception OpenCV_Error As for the Float32 overload.
   function Translate
     (Transform : Float64_Affine3; Offset : OpenCV.Core.Float64_Vec3.Vector)
      return Float64_Affine3;

   --  Whether Transform is rigid. See the Float32 overload.
   --  @param Transform The transformation.
   --  @param Tolerance Largest accepted element of abs (L * L^T - I).
   --  @return True for a proper rotation plus translation.
   --  @exception OpenCV_Error As for the Float32 overload.
   function Is_Rigid
     (Transform : Float64_Affine3;
      Tolerance : Float64_Value := Float64_Rigid_Tolerance) return Boolean;

private

   --  The full views hold the native homogeneous matrix. Invariant: every
   --  element is finite and row 3 is (0, 0, 0, 1).

   type Float32_Affine3 is record
      Matrix : OpenCV.Core.Float32_Matx4x4.Matrix :=
        ((1.0, 0.0, 0.0, 0.0),
         (0.0, 1.0, 0.0, 0.0),
         (0.0, 0.0, 1.0, 0.0),
         (0.0, 0.0, 0.0, 1.0));
   end record;

   type Float64_Affine3 is record
      Matrix : OpenCV.Core.Float64_Matx4x4.Matrix :=
        ((1.0, 0.0, 0.0, 0.0),
         (0.0, 1.0, 0.0, 0.0),
         (0.0, 0.0, 1.0, 0.0),
         (0.0, 0.0, 0.0, 1.0));
   end record;

   --  The predefined stream attributes would copy arbitrary data into the
   --  full view. The subprograms below keep their representation, and Read
   --  validates it before assigning Item. The predefined 'Input and 'Output
   --  call them.

   --  Implements Float32_Affine3'Read.
   --  @param Stream The source of 16 Float32_Value elements.
   --  @param Item The validated value; unchanged on failure.
   --  @exception Ada.IO_Exceptions.Data_Error Raised for a non-finite element
   --  or a row 3 other than (0, 0, 0, 1).
   --  @exception Ada.IO_Exceptions.End_Error Raised for truncated input.
   procedure Read
     (Stream : not null access Ada.Streams.Root_Stream_Type'Class;
      Item   : out Float32_Affine3);

   --  Implements Float32_Affine3'Write.
   --  @param Stream The destination.
   --  @param Item The value written as 16 elements, row by row.
   procedure Write
     (Stream : not null access Ada.Streams.Root_Stream_Type'Class;
      Item   : Float32_Affine3);

   --  Implements Float64_Affine3'Read.
   --  @param Stream The source of 16 Float64_Value elements.
   --  @param Item The validated value; unchanged on failure.
   --  @exception Ada.IO_Exceptions.Data_Error Raised for a non-finite element
   --  or a row 3 other than (0, 0, 0, 1).
   --  @exception Ada.IO_Exceptions.End_Error Raised for truncated input.
   procedure Read
     (Stream : not null access Ada.Streams.Root_Stream_Type'Class;
      Item   : out Float64_Affine3);

   --  Implements Float64_Affine3'Write.
   --  @param Stream The destination.
   --  @param Item The value written as 16 elements, row by row.
   procedure Write
     (Stream : not null access Ada.Streams.Root_Stream_Type'Class;
      Item   : Float64_Affine3);

   for Float32_Affine3'Read use Read;
   for Float32_Affine3'Write use Write;
   for Float64_Affine3'Read use Read;
   for Float64_Affine3'Write use Write;

end OpenCV.Core.Affine_Transforms;
