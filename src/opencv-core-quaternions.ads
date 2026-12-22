with OpenCV.Core.Float32_Matx3x3;
with OpenCV.Core.Float32_Vec3;
with OpenCV.Core.Float64_Matx3x3;
with OpenCV.Core.Float64_Vec3;

--  Native OpenCV quaternions (cv::Quatf and cv::Quatd) as Ada values.
--
--  Float32_Quaternion and Float64_Quaternion are ordinary records with no
--  native handle, heap allocation or finalization. Every arithmetic and
--  rotation operation is evaluated by native cv::Quat in the C++ shim; this
--  package adds Ada argument validation and exception translation.
--
--  Conventions:
--
--  * Components. A quaternion is W + X i + Y j + Z k. W is the scalar part;
--    (X, Y, Z) is the vector part.
--  * Multiplication. "*" is the Hamilton product (i * i = j * j = k * k =
--    i * j * k = -1), so i * j = k and j * i = -k. It is not commutative.
--  * Rotation. A unit quaternion Q represents an active, right-handed
--    rotation of vectors expressed in one fixed frame: Rotate (Q, V) is the
--    vector part of Q * (0, V) * Conjugate (Q). A positive angle rotates
--    counterclockwise when viewed from the tip of the axis.
--  * Matrices act on column vectors: To_Rotation_Matrix (Q) * V equals
--    Rotate (Q, V). Matrix elements are indexed (Row, Column) from zero.
--  * Composition. Rotating by First and then by Second is the single
--    rotation Second * First, also available as Compose (First, Second).
--  * Angles are in radians. A rotation vector is the unit axis scaled by
--    the rotation angle.
--  * Equivalence. Q and -Q represent the same orientation. Predefined "="
--    compares components exactly and therefore reports Q /= -Q. Use
--    Same_Rotation to test orientation equivalence.
--
--  Worked rotation-composition example: rotate the X axis 90 degrees about
--  Z and then 90 degrees about X. The first rotation carries (1, 0, 0) to
--  (0, 1, 0); the second carries (0, 1, 0) to (0, 0, 1).
--
--     declare
--        use OpenCV.Core.Quaternions;
--        Half_Pi : constant Float64_Value := Ada.Numerics.Pi / 2.0;
--        About_Z : constant Float64_Quaternion :=
--          From_Axis_Angle ((0.0, 0.0, 1.0), Half_Pi);
--        About_X : constant Float64_Quaternion :=
--          From_Axis_Angle ((1.0, 0.0, 0.0), Half_Pi);
--        Both    : constant Float64_Quaternion :=
--          Compose (First => About_Z, Second => About_X);
--        --  Both = About_X * About_Z (Hamilton order: right factor first).
--        Moved   : constant OpenCV.Core.Float64_Vec3.Vector :=
--          Rotate (Both, (1.0, 0.0, 0.0));
--        --  Moved is (0.0, 0.0, 1.0) within rounding. The opposite order,
--        --  Compose (About_X, About_Z), gives (0.0, 1.0, 0.0) instead.
--     begin
--        null;
--     end;
--
--  Availability. Native cv::Quat first shipped in OpenCV 4.5.1. Is_Available
--  is callable on every supported release. When it returns False (for
--  example on OpenCV 4.1), every other operation raises OpenCV_Error, the
--  binding's normal failure convention; no substitute implementation is
--  used.
--
--  Validation. Every input component, angle, interpolation parameter and
--  tolerance must be finite, and every native result is checked to be
--  finite; violations raise OpenCV_Error. Inputs native OpenCV cannot
--  interpret, such as a quaternion or axis whose norm is below 1.0E-6, also
--  raise OpenCV_Error.
--
--  Numerical range. Norm, Normalize, Inverse, Same_Rotation, From_Axis_Angle,
--  From_Rotation_Vector, To_Rotation_Vector, To_Rotation_Matrix, Rotate,
--  Slerp and Nlerp accept finite quaternion, axis and rotation-vector
--  components of any magnitude: an internal sum of squares that would
--  overflow or underflow does not change the result. A result too large for
--  its precision raises OpenCV_Error, and one too small rounds to a
--  subnormal value or zero. The documented 1.0E-6 rejection limits still
--  apply. "+", "-", "*", Compose, Dot and the product of the rotation matrix
--  with the vector in Rotate are evaluated directly in the component
--  precision: an overflowing intermediate term raises OpenCV_Error even when
--  the exact result would be representable, and tiny terms can underflow.
--  For Rotate this needs a vector longer than the largest finite value.
package OpenCV.Core.Quaternions is

   --  Single-precision quaternion W + X i + Y j + Z k (native cv::Quatf).
   --  The default value is the zero quaternion, which is not a rotation.
   --  @field W Scalar component.
   --  @field X Coefficient of i.
   --  @field Y Coefficient of j.
   --  @field Z Coefficient of k.
   type Float32_Quaternion is record
      W, X, Y, Z : Float32_Value := 0.0;
   end record;

   --  Double-precision quaternion W + X i + Y j + Z k (native cv::Quatd).
   --  The default value is the zero quaternion, which is not a rotation.
   --  @field W Scalar component.
   --  @field X Coefficient of i.
   --  @field Y Coefficient of j.
   --  @field Z Coefficient of k.
   type Float64_Quaternion is record
      W, X, Y, Z : Float64_Value := 0.0;
   end record;

   --  The single-precision identity quaternion 1 + 0i + 0j + 0k.
   Float32_Identity : constant Float32_Quaternion := (1.0, 0.0, 0.0, 0.0);

   --  The double-precision identity quaternion 1 + 0i + 0j + 0k.
   Float64_Identity : constant Float64_Quaternion := (1.0, 0.0, 0.0, 0.0);

   --  Largest deviation from orthonormality, per element of R * R^T - I,
   --  accepted by the Float32 From_Rotation_Matrix.
   Float32_Rotation_Matrix_Tolerance : constant := 1.0E-4;

   --  Largest deviation from orthonormality, per element of R * R^T - I,
   --  accepted by the Float64 From_Rotation_Matrix.
   Float64_Rotation_Matrix_Tolerance : constant := 1.0E-8;

   --  Reports whether the binding was built against an OpenCV release that
   --  provides native quaternions (4.5.1 or newer). Never raises.
   --  @return True when the other operations of this package are available.
   function Is_Available return Boolean;

   --  Single-precision operations.

   --  Component-wise sum.
   --  @param Left The first operand.
   --  @param Right The second operand.
   --  @return Left + Right.
   --  @exception OpenCV_Error Raised when quaternions are unavailable, an
   --  input is not finite, or the result overflows.
   function "+" (Left, Right : Float32_Quaternion) return Float32_Quaternion;

   --  Component-wise difference.
   --  @param Left The minuend.
   --  @param Right The subtrahend.
   --  @return Left - Right.
   --  @exception OpenCV_Error Raised when quaternions are unavailable, an
   --  input is not finite, or the result overflows.
   function "-" (Left, Right : Float32_Quaternion) return Float32_Quaternion;

   --  Negation. The result represents the same rotation as Right.
   --  @param Right The quaternion to negate.
   --  @return (-W, -X, -Y, -Z).
   --  @exception OpenCV_Error Raised when quaternions are unavailable or an
   --  input is not finite.
   function "-" (Right : Float32_Quaternion) return Float32_Quaternion;

   --  Hamilton product Left * Right. As rotations, Right is applied first.
   --  @param Left The left factor.
   --  @param Right The right factor.
   --  @return The Hamilton product.
   --  @exception OpenCV_Error Raised when quaternions are unavailable, an
   --  input is not finite, or the result overflows.
   function "*" (Left, Right : Float32_Quaternion) return Float32_Quaternion;

   --  Rotation composition: the single rotation equivalent to rotating by
   --  First and then by Second.
   --  @param First The rotation applied first.
   --  @param Second The rotation applied second.
   --  @return Second * First.
   --  @exception OpenCV_Error Raised when quaternions are unavailable, an
   --  input is not finite, or the result overflows.
   function Compose
     (First, Second : Float32_Quaternion) return Float32_Quaternion;

   --  Conjugate. For a unit quaternion it is the inverse rotation.
   --  @param Value The quaternion.
   --  @return (W, -X, -Y, -Z).
   --  @exception OpenCV_Error Raised when quaternions are unavailable or an
   --  input is not finite.
   function Conjugate (Value : Float32_Quaternion) return Float32_Quaternion;

   --  Multiplicative inverse Conjugate (Value) / Norm (Value) ** 2, so that
   --  Value * Inverse (Value) is the identity.
   --  @param Value The quaternion.
   --  @return The inverse.
   --  @exception OpenCV_Error Raised when quaternions are unavailable, an
   --  input is not finite, or the squared norm is below 1.0E-6.
   function Inverse (Value : Float32_Quaternion) return Float32_Quaternion;

   --  Euclidean norm sqrt (W**2 + X**2 + Y**2 + Z**2).
   --  @param Value The quaternion.
   --  @return The norm.
   --  @exception OpenCV_Error Raised when quaternions are unavailable, an
   --  input is not finite, or the result overflows.
   function Norm (Value : Float32_Quaternion) return Float32_Value;

   --  Unit quaternion with the same direction as Value.
   --  @param Value The quaternion.
   --  @return Value / Norm (Value).
   --  @exception OpenCV_Error Raised when quaternions are unavailable, an
   --  input is not finite, or the norm is below 1.0E-6.
   function Normalize (Value : Float32_Quaternion) return Float32_Quaternion;

   --  Four-dimensional dot product of the components.
   --  @param Left The first operand.
   --  @param Right The second operand.
   --  @return W1*W2 + X1*X2 + Y1*Y2 + Z1*Z2.
   --  @exception OpenCV_Error Raised when quaternions are unavailable, an
   --  input is not finite, or the result overflows.
   function Dot (Left, Right : Float32_Quaternion) return Float32_Value;

   --  Unit quaternion rotating by Angle radians about Axis.
   --  @param Axis The rotation axis; it need not be unit length.
   --  @param Angle The rotation angle in radians.
   --  @return (cos (Angle / 2), sin (Angle / 2) * Axis / |Axis|).
   --  @exception OpenCV_Error Raised when quaternions are unavailable, an
   --  input is not finite, or the axis norm is below 1.0E-6.
   function From_Axis_Angle
     (Axis : OpenCV.Core.Float32_Vec3.Vector; Angle : Float32_Value)
      return Float32_Quaternion;

   --  Unit quaternion for a rotation vector (unit axis times angle in
   --  radians). The zero vector yields the identity. Small nonzero vectors
   --  keep their first-order rotation and are not rounded to the identity.
   --  @param Rotation The rotation vector.
   --  @return The corresponding unit quaternion.
   --  @exception OpenCV_Error Raised when quaternions are unavailable, an
   --  input is not finite, or the rotation angle overflows.
   function From_Rotation_Vector
     (Rotation : OpenCV.Core.Float32_Vec3.Vector) return Float32_Quaternion;

   --  Rotation vector (unit axis times angle in radians) of the normalized
   --  Value. Value and -Value give the same result, whose angle lies in
   --  0 .. pi. The identity and its negation yield exactly the zero vector;
   --  small nonzero rotations keep their first-order magnitude.
   --  @param Value The quaternion; it need not be unit length.
   --  @return The rotation vector.
   --  @exception OpenCV_Error Raised when quaternions are unavailable, an
   --  input is not finite, or the norm is below 1.0E-6.
   function To_Rotation_Vector
     (Value : Float32_Quaternion) return OpenCV.Core.Float32_Vec3.Vector;

   --  Unit quaternion for a proper rotation matrix acting on column vectors.
   --  The result is the representative with W >= 0.
   --  @param Matrix A rotation matrix: every element of
   --  Matrix * Transpose (Matrix) - I within
   --  Float32_Rotation_Matrix_Tolerance, and a positive determinant.
   --  @return The corresponding unit quaternion.
   --  @exception OpenCV_Error Raised when quaternions are unavailable, an
   --  element is not finite, or Matrix is not a rotation matrix.
   function From_Rotation_Matrix
     (Matrix : OpenCV.Core.Float32_Matx3x3.Matrix) return Float32_Quaternion;

   --  Rotation matrix of the normalized Value, acting on column vectors.
   --  Value and -Value give the same matrix.
   --  @param Value The quaternion; it need not be unit length.
   --  @return The orthonormal 3 x 3 matrix with determinant +1.
   --  @exception OpenCV_Error Raised when quaternions are unavailable, an
   --  input is not finite, or the norm is below 1.0E-6.
   function To_Rotation_Matrix
     (Value : Float32_Quaternion) return OpenCV.Core.Float32_Matx3x3.Matrix;

   --  Rotates Vector by the normalized Value (active rotation). Equal to
   --  To_Rotation_Matrix (Value) applied to the column vector Vector.
   --  @param Value The rotation; it need not be unit length.
   --  @param Vector The vector to rotate.
   --  @return The rotated vector.
   --  @exception OpenCV_Error Raised when quaternions are unavailable, an
   --  input is not finite, or the norm of Value is below 1.0E-6.
   function Rotate
     (Value : Float32_Quaternion; Vector : OpenCV.Core.Float32_Vec3.Vector)
      return OpenCV.Core.Float32_Vec3.Vector;

   --  Spherical linear interpolation along the shorter arc between the
   --  normalized endpoints, at constant angular velocity. When
   --  Dot (Start, Finish) < 0, Finish is replaced by the equivalent -Finish,
   --  so the result keeps the sign convention of Start: T = 0.0 gives
   --  Normalize (Start), and T = 1.0 gives Normalize (Finish) or its
   --  negation, which is the same rotation. Antipodal endpoints are the same
   --  rotation, and every T yields that rotation.
   --  @param Start The starting orientation.
   --  @param Finish The final orientation.
   --  @param T Interpolation parameter in 0.0 .. 1.0.
   --  @return A unit quaternion.
   --  @exception OpenCV_Error Raised when quaternions are unavailable, an
   --  input is not finite, T is outside 0.0 .. 1.0, or an endpoint norm is
   --  below 1.0E-6.
   function Slerp
     (Start, Finish : Float32_Quaternion; T : Float32_Value)
      return Float32_Quaternion;

   --  Normalized linear interpolation along the shorter arc. Endpoint and
   --  sign conventions match Slerp; the angular velocity is not constant.
   --  @param Start The starting orientation.
   --  @param Finish The final orientation.
   --  @param T Interpolation parameter in 0.0 .. 1.0.
   --  @return A unit quaternion.
   --  @exception OpenCV_Error Raised when quaternions are unavailable, an
   --  input is not finite, T is outside 0.0 .. 1.0, or an endpoint norm is
   --  below 1.0E-6.
   function Nlerp
     (Start, Finish : Float32_Quaternion; T : Float32_Value)
      return Float32_Quaternion;

   --  Rotation equivalence: True when the normalized quaternions satisfy
   --  |Dot| >= 1.0 - Tolerance, so Q and -Q are the same rotation. Use the
   --  predefined "=" for exact component equality instead.
   --  @param Left The first rotation.
   --  @param Right The second rotation.
   --  @param Tolerance Allowance on 1.0 - |Dot|, in 0.0 .. 1.0.
   --  @return True when Left and Right represent the same orientation.
   --  @exception OpenCV_Error Raised when quaternions are unavailable, an
   --  input is not finite, Tolerance is outside 0.0 .. 1.0, or a norm is
   --  below 1.0E-6.
   function Same_Rotation
     (Left, Right : Float32_Quaternion; Tolerance : Float32_Value := 1.0E-5)
      return Boolean;

   --  Double-precision operations. Each has the same contract as the
   --  corresponding single-precision operation above.

   --  Component-wise sum. See the Float32 overload.
   --  @param Left The first operand.
   --  @param Right The second operand.
   --  @return Left + Right.
   --  @exception OpenCV_Error As for the Float32 overload.
   function "+" (Left, Right : Float64_Quaternion) return Float64_Quaternion;

   --  Component-wise difference. See the Float32 overload.
   --  @param Left The minuend.
   --  @param Right The subtrahend.
   --  @return Left - Right.
   --  @exception OpenCV_Error As for the Float32 overload.
   function "-" (Left, Right : Float64_Quaternion) return Float64_Quaternion;

   --  Negation; the same rotation as Right. See the Float32 overload.
   --  @param Right The quaternion to negate.
   --  @return (-W, -X, -Y, -Z).
   --  @exception OpenCV_Error As for the Float32 overload.
   function "-" (Right : Float64_Quaternion) return Float64_Quaternion;

   --  Hamilton product; Right is applied first. See the Float32 overload.
   --  @param Left The left factor.
   --  @param Right The right factor.
   --  @return The Hamilton product.
   --  @exception OpenCV_Error As for the Float32 overload.
   function "*" (Left, Right : Float64_Quaternion) return Float64_Quaternion;

   --  Rotate by First, then by Second. See the Float32 overload.
   --  @param First The rotation applied first.
   --  @param Second The rotation applied second.
   --  @return Second * First.
   --  @exception OpenCV_Error As for the Float32 overload.
   function Compose
     (First, Second : Float64_Quaternion) return Float64_Quaternion;

   --  Conjugate. See the Float32 overload.
   --  @param Value The quaternion.
   --  @return (W, -X, -Y, -Z).
   --  @exception OpenCV_Error As for the Float32 overload.
   function Conjugate (Value : Float64_Quaternion) return Float64_Quaternion;

   --  Multiplicative inverse. See the Float32 overload.
   --  @param Value The quaternion.
   --  @return The inverse.
   --  @exception OpenCV_Error As for the Float32 overload.
   function Inverse (Value : Float64_Quaternion) return Float64_Quaternion;

   --  Euclidean norm. See the Float32 overload.
   --  @param Value The quaternion.
   --  @return The norm.
   --  @exception OpenCV_Error As for the Float32 overload.
   function Norm (Value : Float64_Quaternion) return Float64_Value;

   --  Unit quaternion. See the Float32 overload.
   --  @param Value The quaternion.
   --  @return Value / Norm (Value).
   --  @exception OpenCV_Error As for the Float32 overload.
   function Normalize (Value : Float64_Quaternion) return Float64_Quaternion;

   --  Four-dimensional dot product. See the Float32 overload.
   --  @param Left The first operand.
   --  @param Right The second operand.
   --  @return The dot product of the components.
   --  @exception OpenCV_Error As for the Float32 overload.
   function Dot (Left, Right : Float64_Quaternion) return Float64_Value;

   --  Axis-angle construction. See the Float32 overload.
   --  @param Axis The rotation axis; it need not be unit length.
   --  @param Angle The rotation angle in radians.
   --  @return The unit quaternion.
   --  @exception OpenCV_Error As for the Float32 overload.
   function From_Axis_Angle
     (Axis : OpenCV.Core.Float64_Vec3.Vector; Angle : Float64_Value)
      return Float64_Quaternion;

   --  Rotation-vector construction. See the Float32 overload.
   --  @param Rotation The rotation vector.
   --  @return The unit quaternion.
   --  @exception OpenCV_Error As for the Float32 overload.
   function From_Rotation_Vector
     (Rotation : OpenCV.Core.Float64_Vec3.Vector) return Float64_Quaternion;

   --  Rotation-vector conversion. See the Float32 overload.
   --  @param Value The quaternion.
   --  @return The rotation vector, with angle in 0 .. pi.
   --  @exception OpenCV_Error As for the Float32 overload.
   function To_Rotation_Vector
     (Value : Float64_Quaternion) return OpenCV.Core.Float64_Vec3.Vector;

   --  Rotation-matrix construction, using
   --  Float64_Rotation_Matrix_Tolerance. See the Float32 overload.
   --  @param Matrix A rotation matrix acting on column vectors.
   --  @return The unit quaternion with W >= 0.
   --  @exception OpenCV_Error As for the Float32 overload.
   function From_Rotation_Matrix
     (Matrix : OpenCV.Core.Float64_Matx3x3.Matrix) return Float64_Quaternion;

   --  Rotation-matrix conversion. See the Float32 overload.
   --  @param Value The quaternion.
   --  @return The rotation matrix acting on column vectors.
   --  @exception OpenCV_Error As for the Float32 overload.
   function To_Rotation_Matrix
     (Value : Float64_Quaternion) return OpenCV.Core.Float64_Matx3x3.Matrix;

   --  Vector rotation. See the Float32 overload.
   --  @param Value The rotation.
   --  @param Vector The vector to rotate.
   --  @return The rotated vector.
   --  @exception OpenCV_Error As for the Float32 overload.
   function Rotate
     (Value : Float64_Quaternion; Vector : OpenCV.Core.Float64_Vec3.Vector)
      return OpenCV.Core.Float64_Vec3.Vector;

   --  Shortest-arc spherical interpolation. See the Float32 overload.
   --  @param Start The starting orientation.
   --  @param Finish The final orientation.
   --  @param T Interpolation parameter in 0.0 .. 1.0.
   --  @return A unit quaternion with the sign convention of Start.
   --  @exception OpenCV_Error As for the Float32 overload.
   function Slerp
     (Start, Finish : Float64_Quaternion; T : Float64_Value)
      return Float64_Quaternion;

   --  Shortest-arc normalized linear interpolation. See the Float32
   --  overload.
   --  @param Start The starting orientation.
   --  @param Finish The final orientation.
   --  @param T Interpolation parameter in 0.0 .. 1.0.
   --  @return A unit quaternion with the sign convention of Start.
   --  @exception OpenCV_Error As for the Float32 overload.
   function Nlerp
     (Start, Finish : Float64_Quaternion; T : Float64_Value)
      return Float64_Quaternion;

   --  Rotation equivalence. See the Float32 overload.
   --  @param Left The first rotation.
   --  @param Right The second rotation.
   --  @param Tolerance Allowance on 1.0 - |Dot|, in 0.0 .. 1.0.
   --  @return True when Left and Right represent the same orientation.
   --  @exception OpenCV_Error As for the Float32 overload.
   function Same_Rotation
     (Left, Right : Float64_Quaternion; Tolerance : Float64_Value := 1.0E-12)
      return Boolean;

end OpenCV.Core.Quaternions;
