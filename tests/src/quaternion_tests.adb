with Ada.Numerics;
with Ada.Numerics.Long_Elementary_Functions;
with Ada.Unchecked_Conversion;
with AUnit.Assertions;        use AUnit.Assertions;
with AUnit.Test_Caller;
with Interfaces;
with Mat_Test_Support;        use Mat_Test_Support;
with OpenCV;                  use OpenCV;
with OpenCV.Core;
with OpenCV.Core.Float32_Matx3x3;
with OpenCV.Core.Float32_Vec3;
with OpenCV.Core.Float64_Matx3x3;
with OpenCV.Core.Float64_Vec3;
with OpenCV.Core.Quaternions; use OpenCV.Core.Quaternions;

package body Quaternion_Tests is

   --  Tests deliberately pass NaN and infinities to the public API to
   --  verify they are rejected as OpenCV_Error. The test crate compiles
   --  with -gnatVa, so validity checks must not intercept them first.
   pragma Suppress (Validity_Check);

   use type Interfaces.Unsigned_32;
   use type Interfaces.Unsigned_64;
   use type Interfaces.IEEE_Float_32;
   use type Interfaces.IEEE_Float_64;
   use type OpenCV.Core.Float32_Vec3.Vector;
   use type OpenCV.Core.Float64_Vec3.Vector;

   function Sqrt (X : Long_Float) return Long_Float
   renames Ada.Numerics.Long_Elementary_Functions.Sqrt;

   package Caller is new AUnit.Test_Caller (Mat_Test_Fixture);
   Result : aliased AUnit.Test_Suites.Test_Suite;

   subtype V32 is OpenCV.Core.Float32_Vec3.Vector;
   subtype V64 is OpenCV.Core.Float64_Vec3.Vector;
   subtype M32 is OpenCV.Core.Float32_Matx3x3.Matrix;
   subtype M64 is OpenCV.Core.Float64_Matx3x3.Matrix;

   Pi_32      : constant Float32_Value := Float32_Value (Ada.Numerics.Pi);
   Pi_64      : constant Float64_Value := Float64_Value (Ada.Numerics.Pi);
   Half_Pi_32 : constant Float32_Value := Pi_32 / 2.0;
   Half_Pi_64 : constant Float64_Value := Pi_64 / 2.0;

   Tolerance_32 : constant Long_Float := 1.0E-5;
   Tolerance_64 : constant Long_Float := 1.0E-12;

   X_32 : constant V32 := (1.0, 0.0, 0.0);
   Y_32 : constant V32 := (0.0, 1.0, 0.0);
   Z_32 : constant V32 := (0.0, 0.0, 1.0);
   X_64 : constant V64 := (1.0, 0.0, 0.0);
   Y_64 : constant V64 := (0.0, 1.0, 0.0);
   Z_64 : constant V64 := (0.0, 0.0, 1.0);

   function From_Bits_32 is new
     Ada.Unchecked_Conversion (Interfaces.Unsigned_32, Float32_Value);
   function From_Bits_64 is new
     Ada.Unchecked_Conversion (Interfaces.Unsigned_64, Float64_Value);

   NaN_32      : constant Float32_Value := From_Bits_32 (16#7FC0_0000#);
   Infinity_32 : constant Float32_Value := From_Bits_32 (16#7F80_0000#);
   NaN_64      : constant Float64_Value :=
     From_Bits_64 (16#7FF8_0000_0000_0000#);
   Infinity_64 : constant Float64_Value :=
     From_Bits_64 (16#7FF0_0000_0000_0000#);

   --  Comparison helpers ------------------------------------------------

   function Close
     (Left, Right : Float32_Value; Tolerance : Long_Float := Tolerance_32)
      return Boolean
   is (Approximately_Equal (Long_Float (Left), Long_Float (Right), Tolerance));

   function Close
     (Left, Right : Float64_Value; Tolerance : Long_Float := Tolerance_64)
      return Boolean
   is (Approximately_Equal (Long_Float (Left), Long_Float (Right), Tolerance));

   function Close
     (Left, Right : V32; Tolerance : Long_Float := Tolerance_32) return Boolean
   is (for all I in Left'Range => Close (Left (I), Right (I), Tolerance));

   function Close
     (Left, Right : V64; Tolerance : Long_Float := Tolerance_64) return Boolean
   is (for all I in Left'Range => Close (Left (I), Right (I), Tolerance));

   function Close
     (Left, Right : Float32_Quaternion; Tolerance : Long_Float := Tolerance_32)
      return Boolean
   is (Close (Left.W, Right.W, Tolerance)
       and then Close (Left.X, Right.X, Tolerance)
       and then Close (Left.Y, Right.Y, Tolerance)
       and then Close (Left.Z, Right.Z, Tolerance));

   function Close
     (Left, Right : Float64_Quaternion; Tolerance : Long_Float := Tolerance_64)
      return Boolean
   is (Close (Left.W, Right.W, Tolerance)
       and then Close (Left.X, Right.X, Tolerance)
       and then Close (Left.Y, Right.Y, Tolerance)
       and then Close (Left.Z, Right.Z, Tolerance));

   function Close
     (Left, Right : M32; Tolerance : Long_Float := Tolerance_32) return Boolean
   is (for all R in Left'Range (1) =>
         (for all C in Left'Range (2) =>
            Close (Left (R, C), Right (R, C), Tolerance)));

   function Close
     (Left, Right : M64; Tolerance : Long_Float := Tolerance_64) return Boolean
   is (for all R in Left'Range (1) =>
         (for all C in Left'Range (2) =>
            Close (Left (R, C), Right (R, C), Tolerance)));

   function Length (Value : V64) return Long_Float
   is (Sqrt
         (Long_Float (Value (0))
          **2
          + Long_Float (Value (1))**2
          + Long_Float (Value (2))**2));

   --  Determinant and orthogonality error of a rotation matrix, computed
   --  independently of the binding in Long_Float.
   type Real_Matrix is array (0 .. 2, 0 .. 2) of Long_Float;

   function Real (Value : M32) return Real_Matrix is
      Result : Real_Matrix;
   begin
      for R in Result'Range (1) loop
         for C in Result'Range (2) loop
            Result (R, C) := Long_Float (Value (R, C));
         end loop;
      end loop;
      return Result;
   end Real;

   function Real (Value : M64) return Real_Matrix is
      Result : Real_Matrix;
   begin
      for R in Result'Range (1) loop
         for C in Result'Range (2) loop
            Result (R, C) := Long_Float (Value (R, C));
         end loop;
      end loop;
      return Result;
   end Real;

   function Determinant (R : Real_Matrix) return Long_Float
   is (R (0, 0)
       * (R (1, 1) * R (2, 2) - R (1, 2) * R (2, 1))
       - R (0, 1) * (R (1, 0) * R (2, 2) - R (1, 2) * R (2, 0))
       + R (0, 2) * (R (1, 0) * R (2, 1) - R (1, 1) * R (2, 0)));

   --  Largest element of |R * R^T - I|.
   function Orthogonality_Error (R : Real_Matrix) return Long_Float is
      Worst : Long_Float := 0.0;
   begin
      for I in 0 .. 2 loop
         for J in 0 .. 2 loop
            declare
               Sum : Long_Float := 0.0;
            begin
               for K in 0 .. 2 loop
                  Sum := Sum + R (I, K) * R (J, K);
               end loop;
               Worst :=
                 Long_Float'Max
                   (Worst, abs (Sum - (if I = J then 1.0 else 0.0)));
            end;
         end loop;
      end loop;
      return Worst;
   end Orthogonality_Error;

   --  Tests ---------------------------------------------------------------

   --  Purpose: guard the capability query itself. Is_Available must be
   --  callable on every release and must agree with the linked OpenCV: the
   --  shim reports native quaternions exactly when built against 4.5.1 or
   --  newer. Comparing with Native_Version_String catches a shim built
   --  against different headers than the runtime it links.
   procedure Capability_Query (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
      Version : constant String := OpenCV.Core.Native_Version_String;
      Pre_451 : constant Boolean :=
        Version'Length >= 3
        and then Version (Version'First .. Version'First + 1) = "4."
        and then (Version'Length < 4 or else Version (Version'First + 3) = '.')
        and then (Version (Version'First + 2) < '5'
                  or else (Version (Version'First + 2) = '5'
                           and then Version'Length >= 5
                           and then Version (Version'First + 4) = '0'));
   begin
      Assert
        (Is_Available = not Pre_451,
         "Is_Available must match the linked OpenCV " & Version);
   end Capability_Query;

   --  Purpose: on releases without cv::Quat (OpenCV 4.1), every operation
   --  must fail with the binding's ordinary OpenCV_Error rather than crash,
   --  return garbage, or silently use a substitute implementation. On
   --  releases with quaternions this test has nothing to verify.
   procedure Unavailable_Behavior (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
      Q32 : constant Float32_Quaternion := Float32_Identity;
      Q64 : constant Float64_Quaternion := Float64_Identity;

      procedure Add_32 is
         Ignored : constant Float32_Quaternion := Q32 + Q32;
      begin
         null;
      end Add_32;
      procedure Multiply_64 is
         Ignored : constant Float64_Quaternion := Q64 * Q64;
      begin
         null;
      end Multiply_64;
      procedure Norm_32 is
         Ignored : constant Float32_Value := Norm (Q32);
      begin
         null;
      end Norm_32;
      procedure Axis_64 is
         Ignored : constant Float64_Quaternion := From_Axis_Angle (Z_64, 1.0);
      begin
         null;
      end Axis_64;
      procedure Matrix_64 is
         Ignored : constant M64 := To_Rotation_Matrix (Q64);
      begin
         null;
      end Matrix_64;
      procedure Rotate_32 is
         Ignored : constant V32 := Rotate (Q32, X_32);
      begin
         null;
      end Rotate_32;
      procedure Slerp_32 is
         Ignored : constant Float32_Quaternion := Slerp (Q32, Q32, 0.5);
      begin
         null;
      end Slerp_32;
      procedure Vector_64 is
         Ignored : constant V64 := To_Rotation_Vector (Q64);
      begin
         null;
      end Vector_64;
   begin
      if Is_Available then
         return;
      end if;
      Assert_Raises_OpenCV_Error (Add_32'Access, "unavailable Float32 +");
      Assert_Raises_OpenCV_Error (Multiply_64'Access, "unavailable Float64 *");
      Assert_Raises_OpenCV_Error (Norm_32'Access, "unavailable Norm");
      Assert_Raises_OpenCV_Error
        (Axis_64'Access, "unavailable From_Axis_Angle");
      Assert_Raises_OpenCV_Error
        (Matrix_64'Access, "unavailable To_Rotation_Matrix");
      Assert_Raises_OpenCV_Error (Rotate_32'Access, "unavailable Rotate");
      Assert_Raises_OpenCV_Error (Slerp_32'Access, "unavailable Slerp");
      Assert_Raises_OpenCV_Error
        (Vector_64'Access, "unavailable To_Rotation_Vector");
   end Unavailable_Behavior;

   --  Purpose: the identity must behave as the multiplicative unit and as
   --  the "no rotation" orientation; the norm, dot product and component
   --  arithmetic must match hand values; normalization must produce a
   --  unit-norm quaternion pointing the same way. Both precisions.
   procedure Identity_And_Normalization (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
      P32   : constant Float32_Quaternion := (1.0, 2.0, 3.0, 4.0);
      P64   : constant Float64_Quaternion := (1.0, 2.0, 3.0, 4.0);
      Scale : constant Long_Float := Sqrt (30.0);
   begin
      if not Is_Available then
         return;
      end if;
      Assert (Close (Float32_Identity * P32, P32), "Float32 1 * p = p");
      Assert (Close (P32 * Float32_Identity, P32), "Float32 p * 1 = p");
      Assert (Close (Float64_Identity * P64, P64), "Float64 1 * p = p");
      Assert (Close (P64 * Float64_Identity, P64), "Float64 p * 1 = p");
      Assert
        (Close (Rotate (Float32_Identity, (3.0, -2.0, 5.0)), (3.0, -2.0, 5.0)),
         "Float32 identity leaves vectors unchanged");
      Assert
        (Close (Rotate (Float64_Identity, (3.0, -2.0, 5.0)), (3.0, -2.0, 5.0)),
         "Float64 identity leaves vectors unchanged");
      Assert
        (Close (Norm (P32), Float32_Value (Scale)), "Float32 norm sqrt 30");
      Assert
        (Close (Norm (P64), Float64_Value (Scale)), "Float64 norm sqrt 30");
      Assert (Close (Norm (Normalize (P32)), 1.0), "Float32 unit norm");
      Assert (Close (Norm (Normalize (P64)), 1.0), "Float64 unit norm");
      Assert
        (Close
           (Normalize (P64),
            (Float64_Value (1.0 / Scale),
             Float64_Value (2.0 / Scale),
             Float64_Value (3.0 / Scale),
             Float64_Value (4.0 / Scale))),
         "Float64 normalize keeps direction");
      Assert (Close (Dot (P64, P64), 30.0), "Float64 dot of self = norm^2");
      Assert (Close (Dot (P32, P32), 30.0, 1.0E-4), "Float32 dot of self");
      Assert
        (Close (P64 + P64 - P64, P64)
         and then Close (-P64 + P64, (others => 0.0)),
         "Float64 addition, subtraction and negation");
      Assert
        (Close (P32 + P32, (2.0, 4.0, 6.0, 8.0))
         and then Close (P32 - P32, (others => 0.0))
         and then Close (-P32, (-1.0, -2.0, -3.0, -4.0)),
         "Float32 addition, subtraction and negation");
   end Identity_And_Normalization;

   --  Purpose: pin the active, right-handed rotation convention with the
   --  textbook 90-degree cases about each axis: X -> Y about Z, Y -> Z
   --  about X, Z -> X about Y. A passive (frame) or left-handed convention
   --  would rotate the other way and fail every case.
   procedure Axis_Rotations_90 (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
      Root_Half : constant Float64_Value := Float64_Value (Sqrt (0.5));
   begin
      if not Is_Available then
         return;
      end if;
      Assert
        (Close (Rotate (From_Axis_Angle (Z_32, Half_Pi_32), X_32), Y_32),
         "Float32 Z rotation carries X to Y");
      Assert
        (Close (Rotate (From_Axis_Angle (X_32, Half_Pi_32), Y_32), Z_32),
         "Float32 X rotation carries Y to Z");
      Assert
        (Close (Rotate (From_Axis_Angle (Y_32, Half_Pi_32), Z_32), X_32),
         "Float32 Y rotation carries Z to X");
      Assert
        (Close (Rotate (From_Axis_Angle (Z_64, Half_Pi_64), X_64), Y_64),
         "Float64 Z rotation carries X to Y");
      Assert
        (Close (Rotate (From_Axis_Angle (X_64, Half_Pi_64), Y_64), Z_64),
         "Float64 X rotation carries Y to Z");
      Assert
        (Close (Rotate (From_Axis_Angle (Y_64, Half_Pi_64), Z_64), X_64),
         "Float64 Y rotation carries Z to X");
      --  90 degrees about Z is (cos 45, 0, 0, sin 45); a non-unit axis is
      --  normalized by OpenCV.
      Assert
        (Close
           (From_Axis_Angle ((0.0, 0.0, 5.0), Half_Pi_64),
            (Root_Half, 0.0, 0.0, Root_Half)),
         "Float64 axis-angle components for 90 degrees about Z");
   end Axis_Rotations_90;

   --  Purpose: Hamilton multiplication order and composition. The basis
   --  units must satisfy i * j = k and j * i = -k, so multiplication does
   --  not commute. Compose (First, Second) must apply First then Second;
   --  this is the documented worked example: Z-then-X carries the X axis to
   --  Z, whereas X-then-Z carries it to Y.
   procedure Noncommuting_Composition (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
      I64 : constant Float64_Quaternion := (0.0, 1.0, 0.0, 0.0);
      J64 : constant Float64_Quaternion := (0.0, 0.0, 1.0, 0.0);
      I32 : constant Float32_Quaternion := (0.0, 1.0, 0.0, 0.0);
      J32 : constant Float32_Quaternion := (0.0, 0.0, 1.0, 0.0);
   begin
      if not Is_Available then
         return;
      end if;
      Assert (Close (I64 * J64, (0.0, 0.0, 0.0, 1.0)), "Float64 i * j = k");
      Assert (Close (J64 * I64, (0.0, 0.0, 0.0, -1.0)), "Float64 j * i = -k");
      Assert (Close (I32 * J32, (0.0, 0.0, 0.0, 1.0)), "Float32 i * j = k");
      Assert (Close (J32 * I32, (0.0, 0.0, 0.0, -1.0)), "Float32 j * i = -k");
      declare
         About_Z  : constant Float64_Quaternion :=
           From_Axis_Angle (Z_64, Half_Pi_64);
         About_X  : constant Float64_Quaternion :=
           From_Axis_Angle (X_64, Half_Pi_64);
         Z_Then_X : constant Float64_Quaternion := Compose (About_Z, About_X);
         X_Then_Z : constant Float64_Quaternion := Compose (About_X, About_Z);
         Sample   : constant V64 := (0.3, -0.7, 0.2);
      begin
         Assert
           (Close (Z_Then_X, About_X * About_Z),
            "Compose (First, Second) = Second * First");
         Assert
           (Close (Rotate (Z_Then_X, X_64), Z_64),
            "Float64 Z-then-X carries X to Z");
         Assert
           (Close (Rotate (X_Then_Z, X_64), Y_64),
            "Float64 X-then-Z carries X to Y");
         Assert
           (Close
              (Rotate (Z_Then_X, Sample),
               Rotate (About_X, Rotate (About_Z, Sample))),
            "Float64 composed rotation equals sequential rotation");
         Assert
           (not Same_Rotation (Z_Then_X, X_Then_Z),
            "the two composition orders are different rotations");
      end;
      declare
         About_Z : constant Float32_Quaternion :=
           From_Axis_Angle (Z_32, Half_Pi_32);
         About_X : constant Float32_Quaternion :=
           From_Axis_Angle (X_32, Half_Pi_32);
      begin
         Assert
           (Close (Rotate (Compose (About_Z, About_X), X_32), Z_32),
            "Float32 Z-then-X carries X to Z");
         Assert
           (Close (Rotate (Compose (About_X, About_Z), X_32), Y_32),
            "Float32 X-then-Z carries X to Y");
      end;
   end Noncommuting_Composition;

   --  Purpose: conjugate and inverse. For any nonzero q, q * Inverse (q) is
   --  the identity; for a unit quaternion the conjugate equals the inverse
   --  and undoes the rotation.
   procedure Inverse_And_Conjugate (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
      P64 : constant Float64_Quaternion := (1.0, 2.0, -3.0, 4.0);
      P32 : constant Float32_Quaternion := (1.0, 2.0, -3.0, 4.0);
      V   : constant V64 := (0.4, -1.1, 2.5);
   begin
      if not Is_Available then
         return;
      end if;
      declare
         U64 : constant Float64_Quaternion :=
           From_Axis_Angle ((1.0, 2.0, 3.0), 0.7);
         U32 : constant Float32_Quaternion :=
           From_Axis_Angle ((1.0, 2.0, 3.0), 0.7);
      begin
         Assert
           (Conjugate (P64) = (1.0, -2.0, 3.0, -4.0), "Float64 conjugate");
         Assert
           (Conjugate (P32) = (1.0, -2.0, 3.0, -4.0), "Float32 conjugate");
         Assert
           (Close (P64 * Inverse (P64), Float64_Identity),
            "Float64 q * q^-1 = 1");
         Assert
           (Close (Inverse (P64) * P64, Float64_Identity),
            "Float64 q^-1 * q = 1");
         Assert
           (Close (P32 * Inverse (P32), Float32_Identity),
            "Float32 q * q^-1 = 1");
         Assert
           (Close (Inverse (U64), Conjugate (U64)),
            "Float64 unit inverse = conjugate");
         Assert
           (Close (Inverse (U32), Conjugate (U32)),
            "Float32 unit inverse = conjugate");
         Assert
           (Close (Rotate (Conjugate (U64), Rotate (U64, V)), V),
            "Float64 conjugate undoes the rotation");
      end;
   end Inverse_And_Conjugate;

   --  Purpose: quaternion <-> rotation-matrix conversion. The matrix for
   --  90 degrees about Z must be the column-vector form [[0,-1,0],[1,0,0],
   --  [0,0,1]]; multiplying it by a vector must agree with Rotate; and the
   --  matrix must round-trip back to the same rotation. From_Rotation_Matrix
   --  must return the W >= 0 representative, including for the identity
   --  matrix, where native OpenCV returns (-1, 0, 0, 0).
   procedure Matrix_Conversions (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
      Expected_64 : constant M64 :=
        ((0.0, -1.0, 0.0), (1.0, 0.0, 0.0), (0.0, 0.0, 1.0));
      Expected_32 : constant M32 :=
        ((0.0, -1.0, 0.0), (1.0, 0.0, 0.0), (0.0, 0.0, 1.0));
      Identity_64 : constant M64 :=
        ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0));
      Identity_32 : constant M32 :=
        ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0));
      V           : constant V64 := (0.25, -1.5, 2.0);
   begin
      if not Is_Available then
         return;
      end if;
      declare
         Q64 : constant Float64_Quaternion :=
           From_Axis_Angle ((0.2, -0.5, 0.8), 2.1);
         R64 : constant M64 := To_Rotation_Matrix (Q64);
         RV  : V64;
      begin
         Assert
           (Close
              (To_Rotation_Matrix (From_Axis_Angle (Z_64, Half_Pi_64)),
               Expected_64),
            "Float64 90 deg about Z matrix (column-vector convention)");
         Assert
           (Close
              (To_Rotation_Matrix (From_Axis_Angle (Z_32, Half_Pi_32)),
               Expected_32),
            "Float32 90 deg about Z matrix (column-vector convention)");
         for Row in 0 .. 2 loop
            RV (Row) :=
              R64 (Row, 0)
              * V (0)
              + R64 (Row, 1) * V (1)
              + R64 (Row, 2) * V (2);
         end loop;
         Assert (Close (RV, Rotate (Q64, V)), "R * v equals Rotate (q, v)");
         Assert
           (Same_Rotation (From_Rotation_Matrix (R64), Q64),
            "Float64 matrix round trip is the same rotation");
         Assert
           (From_Rotation_Matrix (R64).W >= 0.0,
            "Float64 From_Rotation_Matrix returns W >= 0");
         Assert
           (Close (From_Rotation_Matrix (Identity_64), Float64_Identity),
            "Float64 identity matrix gives +identity, not -identity");
         Assert
           (Close (From_Rotation_Matrix (Identity_32), Float32_Identity),
            "Float32 identity matrix gives +identity, not -identity");
         Assert
           (Close
              (From_Rotation_Matrix (Expected_32),
               From_Axis_Angle (Z_32, Half_Pi_32)),
            "Float32 matrix to quaternion for 90 deg about Z");
      end;
   end Matrix_Conversions;

   --  Purpose: every matrix produced by To_Rotation_Matrix must be a proper
   --  rotation: orthonormal (R * R^T = I) with determinant +1, including
   --  for non-unit input quaternions (which OpenCV normalizes first) and
   --  for 180-degree rotations. Checked independently in Long_Float.
   procedure Matrix_Orthogonality (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
      type Q64_Array is array (Positive range <>) of Float64_Quaternion;
      Samples : constant Q64_Array :=
        ((1.0, 2.0, 3.0, 4.0),
         (0.0, 1.0, 0.0, 0.0),
         (0.3, -0.2, 0.9, -0.1),
         (-5.0, 0.1, 0.1, 0.1),
         (0.0, 0.0, 0.0, 2.0));
   begin
      if not Is_Available then
         return;
      end if;
      for Q of Samples loop
         declare
            R64 : constant Real_Matrix := Real (To_Rotation_Matrix (Q));
            R32 : constant Real_Matrix :=
              Real
                (To_Rotation_Matrix
                   (Float32_Quaternion'
                      (Float32_Value (Q.W),
                       Float32_Value (Q.X),
                       Float32_Value (Q.Y),
                       Float32_Value (Q.Z))));
         begin
            Assert (Orthogonality_Error (R64) < 1.0E-12, "Float64 R R^T = I");
            Assert (abs (Determinant (R64) - 1.0) < 1.0E-12, "Float64 det 1");
            Assert (Orthogonality_Error (R32) < 1.0E-5, "Float32 R R^T = I");
            Assert (abs (Determinant (R32) - 1.0) < 1.0E-5, "Float32 det 1");
         end;
      end loop;
   end Matrix_Orthogonality;

   --  Purpose: rotation-vector conversions. A rotation vector of length
   --  pi/2 along Y must give the same quaternion as axis-angle; converting
   --  back must reproduce the vector; and the documented angle range
   --  0 .. pi must hold, so a 270-degree rotation reports the equivalent
   --  90-degree rotation about the opposite axis.
   procedure Rotation_Vector_Conversions (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
      RV64 : constant V64 := (0.3, -0.4, 1.2);
      RV32 : constant V32 := (0.3, -0.4, 1.2);
   begin
      if not Is_Available then
         return;
      end if;
      Assert
        (Close
           (From_Rotation_Vector ((0.0, Half_Pi_64, 0.0)),
            From_Axis_Angle (Y_64, Half_Pi_64)),
         "Float64 rotation vector equals axis-angle");
      Assert
        (Close
           (From_Rotation_Vector ((0.0, Half_Pi_32, 0.0)),
            From_Axis_Angle (Y_32, Half_Pi_32)),
         "Float32 rotation vector equals axis-angle");
      Assert
        (Close (To_Rotation_Vector (From_Rotation_Vector (RV64)), RV64),
         "Float64 rotation vector round trip");
      Assert
        (Close (To_Rotation_Vector (From_Rotation_Vector (RV32)), RV32),
         "Float32 rotation vector round trip");
      Assert
        (Close
           (To_Rotation_Vector (From_Axis_Angle (Z_64, 3.0 * Half_Pi_64)),
            (0.0, 0.0, -Half_Pi_64)),
         "Float64 270 deg about Z reports 90 deg about -Z");
      Assert
        (Close
           (Rotate (From_Rotation_Vector (RV64), X_64),
            Rotate
              (From_Axis_Angle (RV64, Float64_Value (Length (RV64))), X_64)),
         "rotation vector = axis times angle");
   end Rotation_Vector_Conversions;

   --  Purpose: q and -q are the same orientation. Exact component equality
   --  must distinguish them, while Same_Rotation, Rotate, To_Rotation_Matrix
   --  and To_Rotation_Vector must treat them identically.
   procedure Negated_Quaternion_Equivalence (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
      V : constant V64 := (1.0, -2.0, 0.5);
   begin
      if not Is_Available then
         return;
      end if;
      declare
         Q64 : constant Float64_Quaternion :=
           From_Axis_Angle ((1.0, 1.0, 0.0), 1.1);
         N64 : constant Float64_Quaternion := -Q64;
         Q32 : constant Float32_Quaternion :=
           From_Axis_Angle ((1.0, 1.0, 0.0), 1.1);
         N32 : constant Float32_Quaternion := -Q32;
      begin
         Assert (Q64 /= N64, "Float64 component equality: q /= -q");
         Assert (Q32 /= N32, "Float32 component equality: q /= -q");
         Assert (Same_Rotation (Q64, N64), "Float64 q and -q same rotation");
         Assert (Same_Rotation (Q32, N32), "Float32 q and -q same rotation");
         Assert
           (Close (Rotate (Q64, V), Rotate (N64, V)),
            "Float64 q and -q rotate vectors identically");
         Assert
           (Close (To_Rotation_Matrix (Q64), To_Rotation_Matrix (N64)),
            "Float64 q and -q have the same matrix");
         Assert
           (Close (To_Rotation_Matrix (Q32), To_Rotation_Matrix (N32)),
            "Float32 q and -q have the same matrix");
         Assert
           (Close (To_Rotation_Vector (Q64), To_Rotation_Vector (N64)),
            "Float64 q and -q have the same rotation vector");
         Assert
           (Close (To_Rotation_Vector (Q32), To_Rotation_Vector (N32)),
            "Float32 q and -q have the same rotation vector");
         Assert
           (not Same_Rotation (Q64, From_Axis_Angle ((1.0, 1.0, 0.0), 1.2)),
            "Same_Rotation rejects a different angle");
      end;
   end Negated_Quaternion_Equivalence;

   --  Purpose: the exact identity, and its negation, must convert to the
   --  zero rotation vector. Native toRotVec() returns NaN here (division by
   --  sin 0), so this pins the compatibility correction; the zero vector
   --  must likewise give back the exact identity.
   procedure Exact_Identity_Rotation_Vector (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
   begin
      if not Is_Available then
         return;
      end if;
      Assert
        (To_Rotation_Vector (Float64_Identity) = (0.0, 0.0, 0.0),
         "Float64 identity gives the zero rotation vector");
      Assert
        (To_Rotation_Vector (Float32_Identity) = (0.0, 0.0, 0.0),
         "Float32 identity gives the zero rotation vector");
      Assert
        (To_Rotation_Vector (Float64_Quaternion'(-1.0, 0.0, 0.0, 0.0))
         = (0.0, 0.0, 0.0),
         "Float64 negated identity gives the zero rotation vector");
      Assert
        (To_Rotation_Vector (Float32_Quaternion'(-1.0, 0.0, 0.0, 0.0))
         = (0.0, 0.0, 0.0),
         "Float32 negated identity gives the zero rotation vector");
      Assert
        (To_Rotation_Vector (Float64_Quaternion'(3.0, 0.0, 0.0, 0.0))
         = (0.0, 0.0, 0.0),
         "Float64 non-unit identity gives the zero rotation vector");
      Assert
        (From_Rotation_Vector (V64'(0.0, 0.0, 0.0)) = Float64_Identity,
         "Float64 zero rotation vector gives the identity");
      Assert
        (From_Rotation_Vector (V32'(0.0, 0.0, 0.0)) = Float32_Identity,
         "Float32 zero rotation vector gives the identity");
   end Exact_Identity_Rotation_Vector;

   --  Purpose: small but nonzero rotations must keep their magnitude and
   --  direction rather than being rounded to zero or turned into NaN.
   --  Angles from 1.0E-3 down to 1.0E-10 rad cover native toRotVec()'s
   --  NaN region (float precision fails below about 3.0E-4 rad) and
   --  createFromRvec()'s rounding to identity below 1.0E-6 rad.
   procedure Near_Identity_Rotations (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
      type Angle_Array is array (Positive range <>) of Long_Float;
      Angles : constant Angle_Array :=
        (1.0E-3, 1.0E-4, 1.0E-5, 1.0E-6, 5.0E-7, 1.0E-7, 1.0E-8, 1.0E-10);
   begin
      if not Is_Available then
         return;
      end if;
      for Angle of Angles loop
         declare
            RV64 : constant V64 := (0.0, 0.0, Float64_Value (Angle));
            Q64  : constant Float64_Quaternion := From_Rotation_Vector (RV64);
            RV32 : constant V32 := (Float32_Value (Angle), 0.0, 0.0);
            Q32  : constant Float32_Quaternion := From_Rotation_Vector (RV32);
            Back : constant V64 := To_Rotation_Vector (Q64);
            B32  : constant V32 := To_Rotation_Vector (Q32);
         begin
            Assert
              (Q64 /= Float64_Identity,
               "Float64 small rotation vector is not rounded to identity");
            Assert
              (Close (Q64.Z, Float64_Value (Angle / 2.0), Angle * 1.0E-6),
               "Float64 small rotation half-angle component");
            Assert
              (Close (Back (2), Float64_Value (Angle), Angle * 1.0E-6)
               and then Back (0) = 0.0
               and then Back (1) = 0.0,
               "Float64 small rotation vector round trip");
            Assert
              (Q32 /= Float32_Identity,
               "Float32 small rotation vector is not rounded to identity");
            Assert
              (Close (B32 (0), Float32_Value (Angle), Angle * 1.0E-3)
               and then B32 (1) = 0.0
               and then B32 (2) = 0.0,
               "Float32 small rotation vector round trip");
         end;
      end loop;
      --  A float quaternion whose W rounds to exactly 1.0 still carries a
      --  representable rotation in its vector part.
      Assert
        (Close
           (To_Rotation_Vector (Float32_Quaternion'(1.0, 0.0, 1.0E-6, 0.0)),
            (0.0, 2.0E-6, 0.0),
            1.0E-9),
         "Float32 W = 1.0 with small vector part keeps its rotation");
   end Near_Identity_Rotations;

   --  Purpose: Slerp and Nlerp endpoints and intermediate orientations.
   --  T = 0 must give the normalized Start and T = 1 the normalized Finish.
   --  Halfway between the identity and 90 degrees about Z, Slerp must give
   --  exactly 45 degrees about Z (constant angular velocity), and at T =
   --  0.25 it must give 22.5 degrees. Nlerp halfway coincides with Slerp
   --  by symmetry and must also be a unit quaternion.
   procedure Interpolation_Endpoints (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
   begin
      if not Is_Available then
         return;
      end if;
      declare
         Finish : constant Float64_Quaternion :=
           From_Axis_Angle (Z_64, Half_Pi_64);
         Start  : constant Float64_Quaternion := (2.0, 0.0, 0.0, 0.0);
      begin
         Assert
           (Close (Slerp (Start, Finish, 0.0), Float64_Identity),
            "Float64 Slerp T = 0 is the normalized start");
         Assert
           (Close (Slerp (Start, Finish, 1.0), Finish),
            "Float64 Slerp T = 1 is the finish");
         Assert
           (Close
              (Slerp (Start, Finish, 0.5),
               From_Axis_Angle (Z_64, Pi_64 / 4.0)),
            "Float64 Slerp halfway is 45 degrees");
         Assert
           (Close
              (Slerp (Start, Finish, 0.25),
               From_Axis_Angle (Z_64, Pi_64 / 8.0)),
            "Float64 Slerp quarter is 22.5 degrees");
         Assert
           (Close (Nlerp (Start, Finish, 0.0), Float64_Identity)
            and then Close (Nlerp (Start, Finish, 1.0), Finish),
            "Float64 Nlerp endpoints");
         Assert
           (Close
              (Nlerp (Start, Finish, 0.5),
               From_Axis_Angle (Z_64, Pi_64 / 4.0)),
            "Float64 Nlerp halfway is 45 degrees by symmetry");
         Assert
           (Close (Norm (Nlerp (Start, Finish, 0.3)), 1.0),
            "Float64 Nlerp returns a unit quaternion");
      end;
      declare
         Finish : constant Float32_Quaternion :=
           From_Axis_Angle (Z_32, Half_Pi_32);
      begin
         Assert
           (Close (Slerp (Float32_Identity, Finish, 0.0), Float32_Identity),
            "Float32 Slerp T = 0 is the start");
         Assert
           (Close (Slerp (Float32_Identity, Finish, 1.0), Finish),
            "Float32 Slerp T = 1 is the finish");
         Assert
           (Close
              (Slerp (Float32_Identity, Finish, 0.5),
               From_Axis_Angle (Z_32, Pi_32 / 4.0)),
            "Float32 Slerp halfway is 45 degrees");
         Assert
           (Close
              (Nlerp (Float32_Identity, Finish, 0.5),
               From_Axis_Angle (Z_32, Pi_32 / 4.0)),
            "Float32 Nlerp halfway is 45 degrees");
      end;
   end Interpolation_Endpoints;

   --  Purpose: shortest-path interpolation and sign convention. When the
   --  endpoints have a negative dot product, the result must follow the
   --  short arc, keep Start's sign at T = 0, and reach the Finish rotation
   --  (as -Finish) at T = 1. Native OpenCV instead negated Start and, on
   --  OpenCV 4.5-4.7, used a different threshold, so this guards the
   --  compatibility correction on every release.
   procedure Shortest_Path_Interpolation (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
   begin
      if not Is_Available then
         return;
      end if;
      declare
         Start  : constant Float64_Quaternion := Float64_Identity;
         --  90 degrees about Z written with its negative representative.
         Finish : constant Float64_Quaternion :=
           -From_Axis_Angle (Z_64, Half_Pi_64);
         S32    : constant Float32_Quaternion := Float32_Identity;
         F32    : constant Float32_Quaternion :=
           -From_Axis_Angle (Z_32, Half_Pi_32);
      begin
         Assert (Dot (Start, Finish) < 0.0, "precondition: negative dot");
         Assert
           (Slerp (Start, Finish, 0.0) = Start
            or else Close (Slerp (Start, Finish, 0.0), Start),
            "Float64 Slerp keeps the start sign at T = 0");
         Assert
           (Close (Slerp (Start, Finish, 1.0), -Finish),
            "Float64 Slerp reaches the aligned finish at T = 1");
         Assert
           (Same_Rotation
              (Slerp (Start, Finish, 0.5), From_Axis_Angle (Z_64, Pi_64 / 4.0))
            and then Slerp (Start, Finish, 0.5).W > 0.0,
            "Float64 Slerp halfway follows the short 45-degree arc");
         Assert
           (Close (Nlerp (Start, Finish, 0.0), Start)
            and then Same_Rotation
                       (Nlerp (Start, Finish, 0.5),
                        From_Axis_Angle (Z_64, Pi_64 / 4.0)),
            "Float64 Nlerp keeps start sign and short arc");
         Assert
           (Close (Slerp (S32, F32, 0.0), S32)
            and then Same_Rotation
                       (Slerp (S32, F32, 0.5),
                        From_Axis_Angle (Z_32, Pi_32 / 4.0)),
            "Float32 Slerp keeps start sign and short arc");
         Assert
           (Close (Nlerp (S32, F32, 0.0), S32)
            and then Close (Nlerp (S32, F32, 1.0), -F32),
            "Float32 Nlerp keeps start sign and endpoint");
      end;
   end Shortest_Path_Interpolation;

   --  Purpose: antipodal and nearly antipodal endpoints. q and -q are the
   --  same orientation, so interpolating between them must stay at that
   --  orientation for every T instead of producing NaN (OpenCV 4.5-4.7) or
   --  swinging through a 360-degree path. Nearly antipodal endpoints are a
   --  small rotation apart and must interpolate smoothly along that small
   --  rotation.
   procedure Antipodal_Interpolation (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
      type Parameter_Array is array (Positive range <>) of Float64_Value;
      Parameters : constant Parameter_Array := (0.0, 0.25, 0.5, 0.75, 1.0);
   begin
      if not Is_Available then
         return;
      end if;
      declare
         Q    : constant Float64_Quaternion :=
           From_Axis_Angle ((1.0, -2.0, 0.5), 0.9);
         Q32  : constant Float32_Quaternion :=
           From_Axis_Angle ((1.0, -2.0, 0.5), 0.9);
         --  -Q rotated a further 1.0E-3 rad about Z: nearly antipodal.
         Near : constant Float64_Quaternion :=
           -Compose (Q, From_Axis_Angle (Z_64, 1.0E-3));
      begin
         for T of Parameters loop
            Assert
              (Close (Slerp (Q, -Q, T), Q),
               "Float64 antipodal Slerp stays at the start orientation");
            Assert
              (Close (Nlerp (Q, -Q, T), Q),
               "Float64 antipodal Nlerp stays at the start orientation");
            Assert
              (Close (Slerp (Q32, -Q32, Float32_Value (T)), Q32),
               "Float32 antipodal Slerp stays at the start orientation");
            Assert
              (Same_Rotation
                 (Slerp (Q, Near, T),
                  Compose (Q, From_Axis_Angle (Z_64, T * 1.0E-3)),
                  1.0E-12),
               "Float64 nearly antipodal Slerp follows the small rotation");
            Assert
              (Slerp (Q, Near, T).W * Q.W > 0.0,
               "Float64 nearly antipodal Slerp keeps the start sign");
         end loop;
      end;
   end Antipodal_Interpolation;

   --  Purpose: undefined operations on zero-magnitude input must raise
   --  OpenCV_Error (translated from native cv::Exception), never return
   --  NaN or a division-by-zero result: normalizing, inverting, converting
   --  or rotating by the zero quaternion, interpolating from it, and
   --  building an axis-angle rotation about the zero axis.
   procedure Zero_Magnitude_Rejected (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
      Zero_64 : constant Float64_Quaternion := (others => 0.0);
      Zero_32 : constant Float32_Quaternion := (others => 0.0);

      procedure Normalize_64 is
         Ignored : constant Float64_Quaternion := Normalize (Zero_64);
      begin
         null;
      end Normalize_64;
      procedure Normalize_32 is
         Ignored : constant Float32_Quaternion := Normalize (Zero_32);
      begin
         null;
      end Normalize_32;
      procedure Inverse_64 is
         Ignored : constant Float64_Quaternion := Inverse (Zero_64);
      begin
         null;
      end Inverse_64;
      procedure Inverse_32 is
         Ignored : constant Float32_Quaternion := Inverse (Zero_32);
      begin
         null;
      end Inverse_32;
      procedure Matrix_64 is
         Ignored : constant M64 := To_Rotation_Matrix (Zero_64);
      begin
         null;
      end Matrix_64;
      procedure Vector_32 is
         Ignored : constant V32 := To_Rotation_Vector (Zero_32);
      begin
         null;
      end Vector_32;
      procedure Rotate_64 is
         Ignored : constant V64 := Rotate (Zero_64, X_64);
      begin
         null;
      end Rotate_64;
      procedure Slerp_32 is
         Ignored : constant Float32_Quaternion :=
           Slerp (Zero_32, Float32_Identity, 0.5);
      begin
         null;
      end Slerp_32;
      procedure Nlerp_64 is
         Ignored : constant Float64_Quaternion :=
           Nlerp (Float64_Identity, Zero_64, 0.5);
      begin
         null;
      end Nlerp_64;
      procedure Axis_64 is
         Ignored : constant Float64_Quaternion :=
           From_Axis_Angle ((0.0, 0.0, 0.0), 1.0);
      begin
         null;
      end Axis_64;
      procedure Axis_32 is
         Ignored : constant Float32_Quaternion :=
           From_Axis_Angle ((0.0, 1.0E-9, 0.0), 1.0);
      begin
         null;
      end Axis_32;
      procedure Same_64 is
         Ignored : constant Boolean := Same_Rotation (Zero_64, Zero_64);
      begin
         null;
      end Same_64;
   begin
      if not Is_Available then
         return;
      end if;
      Assert_Raises_OpenCV_Error (Normalize_64'Access, "Float64 Normalize 0");
      Assert_Raises_OpenCV_Error (Normalize_32'Access, "Float32 Normalize 0");
      Assert_Raises_OpenCV_Error (Inverse_64'Access, "Float64 Inverse 0");
      Assert_Raises_OpenCV_Error (Inverse_32'Access, "Float32 Inverse 0");
      Assert_Raises_OpenCV_Error (Matrix_64'Access, "Float64 matrix of 0");
      Assert_Raises_OpenCV_Error (Vector_32'Access, "Float32 rvec of 0");
      Assert_Raises_OpenCV_Error (Rotate_64'Access, "Float64 rotate by 0");
      Assert_Raises_OpenCV_Error (Slerp_32'Access, "Float32 Slerp from 0");
      Assert_Raises_OpenCV_Error (Nlerp_64'Access, "Float64 Nlerp to 0");
      Assert_Raises_OpenCV_Error (Axis_64'Access, "Float64 zero axis");
      Assert_Raises_OpenCV_Error (Axis_32'Access, "Float32 tiny axis");
      Assert_Raises_OpenCV_Error (Same_64'Access, "Same_Rotation of 0");
      --  Zero is an ordinary value for component arithmetic.
      Assert (Norm (Zero_64) = 0.0, "Float64 Norm (0) = 0");
      Assert (Zero_32 + Zero_32 = Zero_32, "Float32 0 + 0 = 0");
   end Zero_Magnitude_Rejected;

   --  Purpose: invalid public input is rejected by Ada validation with
   --  OpenCV_Error before reaching native code: NaN or infinite components,
   --  angles and parameters; T outside 0 .. 1; an out-of-range
   --  Same_Rotation tolerance; and matrices that are not proper rotations
   --  (scaled, reflected, or sheared), which native createFromRotMat()
   --  would otherwise silently accept. Overflowing native results are
   --  rejected after the call.
   procedure Invalid_Inputs_Rejected (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
      Big_32 : constant Float32_Value := Float32_Value'Last / 2.0;

      procedure NaN_Component_64 is
         Ignored : constant Float64_Quaternion :=
           Float64_Identity + (NaN_64, 0.0, 0.0, 0.0);
      begin
         null;
      end NaN_Component_64;
      procedure Infinite_Component_32 is
         Ignored : constant Float32_Value :=
           Norm (Float32_Quaternion'(1.0, Infinity_32, 0.0, 0.0));
      begin
         null;
      end Infinite_Component_32;
      procedure NaN_Angle_32 is
         Ignored : constant Float32_Quaternion :=
           From_Axis_Angle (Z_32, NaN_32);
      begin
         null;
      end NaN_Angle_32;
      procedure Infinite_Vector_64 is
         Ignored : constant Float64_Quaternion :=
           From_Rotation_Vector ((Infinity_64, 0.0, 0.0));
      begin
         null;
      end Infinite_Vector_64;
      procedure NaN_Rotated_Vector_64 is
         Ignored : constant V64 :=
           Rotate (Float64_Identity, (0.0, NaN_64, 0.0));
      begin
         null;
      end NaN_Rotated_Vector_64;
      procedure T_Above_64 is
         Ignored : constant Float64_Quaternion :=
           Slerp (Float64_Identity, Float64_Identity, 1.5);
      begin
         null;
      end T_Above_64;
      procedure T_Below_32 is
         Ignored : constant Float32_Quaternion :=
           Nlerp (Float32_Identity, Float32_Identity, -0.1);
      begin
         null;
      end T_Below_32;
      procedure T_NaN_64 is
         Ignored : constant Float64_Quaternion :=
           Slerp (Float64_Identity, Float64_Identity, NaN_64);
      begin
         null;
      end T_NaN_64;
      procedure Negative_Tolerance_64 is
         Ignored : constant Boolean :=
           Same_Rotation (Float64_Identity, Float64_Identity, -1.0);
      begin
         null;
      end Negative_Tolerance_64;
      procedure Scaled_Matrix_64 is
         Ignored : constant Float64_Quaternion :=
           From_Rotation_Matrix
             (M64'((2.0, 0.0, 0.0), (0.0, 2.0, 0.0), (0.0, 0.0, 2.0)));
      begin
         null;
      end Scaled_Matrix_64;
      procedure Reflection_Matrix_32 is
         Ignored : constant Float32_Quaternion :=
           From_Rotation_Matrix
             (M32'((-1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0)));
      begin
         null;
      end Reflection_Matrix_32;
      procedure Sheared_Matrix_64 is
         Ignored : constant Float64_Quaternion :=
           From_Rotation_Matrix
             (M64'((1.0, 0.1, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0)));
      begin
         null;
      end Sheared_Matrix_64;
      procedure NaN_Matrix_64 is
         Ignored : constant Float64_Quaternion :=
           From_Rotation_Matrix
             (M64'((NaN_64, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0)));
      begin
         null;
      end NaN_Matrix_64;
      procedure Overflow_32 is
         Ignored : constant Float32_Quaternion :=
           Float32_Quaternion'(Big_32, Big_32, 0.0, 0.0)
           * Float32_Quaternion'(Big_32, Big_32, 0.0, 0.0);
      begin
         null;
      end Overflow_32;
   begin
      if not Is_Available then
         return;
      end if;
      Assert_Raises_OpenCV_Error (NaN_Component_64'Access, "NaN component");
      Assert_Raises_OpenCV_Error
        (Infinite_Component_32'Access, "infinite component");
      Assert_Raises_OpenCV_Error (NaN_Angle_32'Access, "NaN angle");
      Assert_Raises_OpenCV_Error
        (Infinite_Vector_64'Access, "infinite rotation vector");
      Assert_Raises_OpenCV_Error
        (NaN_Rotated_Vector_64'Access, "NaN vector to rotate");
      Assert_Raises_OpenCV_Error (T_Above_64'Access, "Slerp T > 1");
      Assert_Raises_OpenCV_Error (T_Below_32'Access, "Nlerp T < 0");
      Assert_Raises_OpenCV_Error (T_NaN_64'Access, "Slerp T NaN");
      Assert_Raises_OpenCV_Error
        (Negative_Tolerance_64'Access, "negative Same_Rotation tolerance");
      Assert_Raises_OpenCV_Error (Scaled_Matrix_64'Access, "scaled matrix");
      Assert_Raises_OpenCV_Error
        (Reflection_Matrix_32'Access, "reflection matrix (det -1)");
      Assert_Raises_OpenCV_Error (Sheared_Matrix_64'Access, "sheared matrix");
      Assert_Raises_OpenCV_Error (NaN_Matrix_64'Access, "NaN matrix");
      Assert_Raises_OpenCV_Error (Overflow_32'Access, "overflowing product");
   end Invalid_Inputs_Rejected;

   function Suite return AUnit.Test_Suites.Access_Test_Suite is
   begin
      Result.Add_Test
        (Caller.Create
           ("Quaternion capability query matches linked OpenCV",
            Capability_Query'Access));
      Result.Add_Test
        (Caller.Create
           ("Quaternion operations raise OpenCV_Error when unavailable",
            Unavailable_Behavior'Access));
      Result.Add_Test
        (Caller.Create
           ("Quaternion identity, arithmetic and normalization",
            Identity_And_Normalization'Access));
      Result.Add_Test
        (Caller.Create
           ("Quaternion 90-degree rotations about X, Y and Z",
            Axis_Rotations_90'Access));
      Result.Add_Test
        (Caller.Create
           ("Quaternion Hamilton order and noncommuting composition",
            Noncommuting_Composition'Access));
      Result.Add_Test
        (Caller.Create
           ("Quaternion inverse and conjugate", Inverse_And_Conjugate'Access));
      Result.Add_Test
        (Caller.Create
           ("Quaternion rotation-matrix conversions",
            Matrix_Conversions'Access));
      Result.Add_Test
        (Caller.Create
           ("Quaternion matrices are orthonormal with determinant 1",
            Matrix_Orthogonality'Access));
      Result.Add_Test
        (Caller.Create
           ("Quaternion rotation-vector conversions",
            Rotation_Vector_Conversions'Access));
      Result.Add_Test
        (Caller.Create
           ("Quaternion q and -q are the same rotation",
            Negated_Quaternion_Equivalence'Access));
      Result.Add_Test
        (Caller.Create
           ("Quaternion exact identity rotation vector is zero",
            Exact_Identity_Rotation_Vector'Access));
      Result.Add_Test
        (Caller.Create
           ("Quaternion near-identity rotations keep their magnitude",
            Near_Identity_Rotations'Access));
      Result.Add_Test
        (Caller.Create
           ("Quaternion Slerp/Nlerp endpoints and intermediates",
            Interpolation_Endpoints'Access));
      Result.Add_Test
        (Caller.Create
           ("Quaternion shortest-path interpolation keeps start sign",
            Shortest_Path_Interpolation'Access));
      Result.Add_Test
        (Caller.Create
           ("Quaternion antipodal and nearly antipodal interpolation",
            Antipodal_Interpolation'Access));
      Result.Add_Test
        (Caller.Create
           ("Quaternion zero magnitude raises OpenCV_Error",
            Zero_Magnitude_Rejected'Access));
      Result.Add_Test
        (Caller.Create
           ("Quaternion invalid inputs raise OpenCV_Error",
            Invalid_Inputs_Rejected'Access));
      return Result'Access;
   end Suite;

end Quaternion_Tests;
