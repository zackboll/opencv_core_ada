with Ada.Unchecked_Conversion;
with AUnit.Assertions;    use AUnit.Assertions;
with AUnit.Test_Caller;
with Interfaces;
with Mat_Test_Support;    use Mat_Test_Support;
with OpenCV;              use OpenCV;
with OpenCV.Core.Fixed_Matrices;
with OpenCV.Core.Float32_Matx3x3;
with OpenCV.Core.Float32_Vec3;
with OpenCV.Core.Float64_Matx3x3;
with OpenCV.Core.Float64_Vec3;
with OpenCV.Core.Generic_Matrix_Vector_Products;
with OpenCV.Core.Generic_Quaternions;
with OpenCV.Core.Quaternions;
with OpenCV.Core.Vectors;
with Rotation_Test_Units; use Rotation_Test_Units;

package body Generic_Rotation_Contract_Tests is

   --  NaN and infinities are passed to the public API deliberately.
   pragma Suppress (Validity_Check);

   package Native renames OpenCV.Core.Quaternions;

   package Caller is new AUnit.Test_Caller (Mat_Test_Fixture);
   Result : aliased AUnit.Test_Suites.Test_Suite;

   --  The binding's own element types, so results compare bit for bit with
   --  the existing convenience API.
   package M32 is new OpenCV.Core.Fixed_Matrices (Float32_Value, 3, 3);
   package V32 is new OpenCV.Core.Vectors (Float32_Value, 3);
   package Q32 is new
     OpenCV.Core.Generic_Quaternions (Float32_Value, M32, V32);
   package A32 is new Q32.Angles (Float32_Value, V32, 1.0);
   package P32 is new
     OpenCV.Core.Generic_Matrix_Vector_Products (Float32_Value, M32, V32);

   package M64 is new OpenCV.Core.Fixed_Matrices (Float64_Value, 3, 3);
   package V64 is new OpenCV.Core.Vectors (Float64_Value, 3);
   package Q64 is new
     OpenCV.Core.Generic_Quaternions (Float64_Value, M64, V64);
   package A64 is new Q64.Angles (Float64_Value, V64, 1.0);
   package P64 is new
     OpenCV.Core.Generic_Matrix_Vector_Products (Float64_Value, M64, V64);

   use type Interfaces.IEEE_Float_32;
   use type Interfaces.IEEE_Float_64;
   use type Q32.Fraction;
   use type Q32.Tolerance_Value;
   use type Q64.Tolerance_Value;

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

   --  Operands are built to be rejected or to reach a subnormal value.
   pragma Warnings (Off, "gradual underflow*");
   pragma Warnings (Off, "*assigned but never read");

   function N (Q : Q32.Quaternion) return Native.Float32_Quaternion
   is ((Q.W, Q.X, Q.Y, Q.Z));
   function N (Q : Q64.Quaternion) return Native.Float64_Quaternion
   is ((Q.W, Q.X, Q.Y, Q.Z));

   --  Purpose: every generic quaternion operation gives exactly the result of
   --  the existing Float32 and Float64 API, which evaluates cv::Quat. Only
   --  Rotate multiplies in Ada instead of C++, so it gets a rounding
   --  allowance.
   procedure Native_Parity (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
      use type Native.Float32_Quaternion;
      use type Native.Float64_Quaternion;
   begin
      if not Native.Is_Available then
         return;
      end if;
      declare
         A   : constant Q32.Quaternion := (0.9, -0.2, 0.3, 0.1);
         B   : constant Q32.Quaternion := (0.1, 0.7, -0.4, 0.5);
         V   : constant V32.Vector := (1.5, -2.0, 0.25);
         NV  : constant OpenCV.Core.Float32_Vec3.Vector := (1.5, -2.0, 0.25);
         R   : constant M32.Matrix := Q32.To_Rotation_Matrix (A);
         NR  : constant OpenCV.Core.Float32_Matx3x3.Matrix :=
           Native.To_Rotation_Matrix (N (A));
         T   : constant V32.Vector := Q32.Rotate (A, V);
         NT  : constant OpenCV.Core.Float32_Vec3.Vector :=
           Native.Rotate (N (A), NV);
         RV  : constant V32.Vector := A32.To_Rotation_Vector (A);
         NRV : constant OpenCV.Core.Float32_Vec3.Vector :=
           Native.To_Rotation_Vector (N (A));
      begin
         Assert (N (Q32."+" (A, B)) = Native."+" (N (A), N (B)), "f32 +");
         Assert (N (Q32."-" (A, B)) = Native."-" (N (A), N (B)), "f32 -");
         Assert (N (Q32."-" (A)) = Native."-" (N (A)), "f32 negate");
         Assert (N (Q32."*" (A, B)) = Native."*" (N (A), N (B)), "f32 *");
         Assert
           (N (Q32.Compose (A, B)) = Native.Compose (N (A), N (B)),
            "f32 Compose");
         Assert
           (N (Q32.Conjugate (A)) = Native.Conjugate (N (A)), "f32 conjugate");
         Assert (N (Q32.Inverse (A)) = Native.Inverse (N (A)), "f32 inverse");
         Assert
           (N (Q32.Normalize (A)) = Native.Normalize (N (A)), "f32 normalize");
         Assert (Q32.Norm (A) = Native.Norm (N (A)), "f32 norm");
         Assert (Q32.Dot (A, B) = Native.Dot (N (A), N (B)), "f32 dot");
         Assert
           (N (Q32.Slerp (A, B, 0.3)) = Native.Slerp (N (A), N (B), 0.3),
            "f32 slerp");
         Assert
           (N (Q32.Nlerp (A, B, 0.3)) = Native.Nlerp (N (A), N (B), 0.3),
            "f32 nlerp");
         Assert
           (N (Q32.From_Rotation_Matrix (R))
            = Native.From_Rotation_Matrix (NR),
            "f32 from matrix");
         Assert
           (N (A32.From_Axis_Angle (V, (Value => 0.7)))
            = Native.From_Axis_Angle (NV, 0.7),
            "f32 axis angle");
         Assert
           (N (A32.From_Rotation_Vector (V))
            = Native.From_Rotation_Vector (NV),
            "f32 from rotation vector");
         for Row in M32.Row_Index loop
            for Column in M32.Column_Index loop
               Assert (R (Row, Column) = NR (Row, Column), "f32 to matrix");
            end loop;
         end loop;
         for I in V32.Component_Index loop
            Assert (RV (I) = NRV (I), "f32 to rotation vector");
            Assert (abs (T (I) - NT (I)) <= 2.0E-6, "f32 rotate");
         end loop;
      end;
      declare
         A   : constant Q64.Quaternion := (0.9, -0.2, 0.3, 0.1);
         B   : constant Q64.Quaternion := (0.1, 0.7, -0.4, 0.5);
         V   : constant V64.Vector := (1.5, -2.0, 0.25);
         NV  : constant OpenCV.Core.Float64_Vec3.Vector := (1.5, -2.0, 0.25);
         R   : constant M64.Matrix := Q64.To_Rotation_Matrix (A);
         NR  : constant OpenCV.Core.Float64_Matx3x3.Matrix :=
           Native.To_Rotation_Matrix (N (A));
         T   : constant V64.Vector := Q64.Rotate (A, V);
         NT  : constant OpenCV.Core.Float64_Vec3.Vector :=
           Native.Rotate (N (A), NV);
         RV  : constant V64.Vector := A64.To_Rotation_Vector (A);
         NRV : constant OpenCV.Core.Float64_Vec3.Vector :=
           Native.To_Rotation_Vector (N (A));
      begin
         Assert (N (Q64."+" (A, B)) = Native."+" (N (A), N (B)), "f64 +");
         Assert (N (Q64."-" (A, B)) = Native."-" (N (A), N (B)), "f64 -");
         Assert (N (Q64."-" (A)) = Native."-" (N (A)), "f64 negate");
         Assert (N (Q64."*" (A, B)) = Native."*" (N (A), N (B)), "f64 *");
         Assert
           (N (Q64.Compose (A, B)) = Native.Compose (N (A), N (B)),
            "f64 Compose");
         Assert
           (N (Q64.Conjugate (A)) = Native.Conjugate (N (A)), "f64 conjugate");
         Assert (N (Q64.Inverse (A)) = Native.Inverse (N (A)), "f64 inverse");
         Assert
           (N (Q64.Normalize (A)) = Native.Normalize (N (A)), "f64 normalize");
         Assert (Q64.Norm (A) = Native.Norm (N (A)), "f64 norm");
         Assert (Q64.Dot (A, B) = Native.Dot (N (A), N (B)), "f64 dot");
         Assert
           (N (Q64.Slerp (A, B, 0.3)) = Native.Slerp (N (A), N (B), 0.3),
            "f64 slerp");
         Assert
           (N (Q64.Nlerp (A, B, 0.3)) = Native.Nlerp (N (A), N (B), 0.3),
            "f64 nlerp");
         Assert
           (N (Q64.From_Rotation_Matrix (R))
            = Native.From_Rotation_Matrix (NR),
            "f64 from matrix");
         Assert
           (N (A64.From_Axis_Angle (V, (Value => 0.7)))
            = Native.From_Axis_Angle (NV, 0.7),
            "f64 axis angle");
         Assert
           (N (A64.From_Rotation_Vector (V))
            = Native.From_Rotation_Vector (NV),
            "f64 from rotation vector");
         for Row in M64.Row_Index loop
            for Column in M64.Column_Index loop
               Assert (R (Row, Column) = NR (Row, Column), "f64 to matrix");
            end loop;
         end loop;
         for I in V64.Component_Index loop
            Assert (RV (I) = NRV (I), "f64 to rotation vector");
            Assert (abs (T (I) - NT (I)) <= 4.0E-15, "f64 rotate");
         end loop;
      end;
   end Native_Parity;

   --  Purpose: the CORE-QUAT-001-R1 range corrections hold through the
   --  generic API. Components whose squares overflow or underflow, the
   --  largest finite values and subnormals behave as in the existing API.
   procedure Extreme_Magnitudes (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);

      procedure Check_32 (H : Float32_Value) is
         Q  : constant Q32.Quaternion := (H, 0.0, 0.0, H);
         U  : constant Q32.Quaternion := Q32.Normalize (Q);
         V  : constant V32.Vector := Q32.Rotate (Q, (1.0, 0.0, 0.0));
         NU : constant Native.Float32_Quaternion := Native.Normalize (N (Q));
      begin
         Assert
           (U.W = NU.W
            and then U.X = NU.X
            and then U.Y = NU.Y
            and then U.Z = NU.Z,
            "f32 extreme normalize" & H'Image);
         Assert (abs (V (1) - 1.0) <= 1.0E-6, "f32 extreme rotate" & H'Image);
      end Check_32;

      procedure Check_64 (H : Float64_Value) is
         Q  : constant Q64.Quaternion := (H, 0.0, 0.0, H);
         U  : constant Q64.Quaternion := Q64.Normalize (Q);
         V  : constant V64.Vector := Q64.Rotate (Q, (1.0, 0.0, 0.0));
         NU : constant Native.Float64_Quaternion := Native.Normalize (N (Q));
      begin
         Assert
           (U.W = NU.W
            and then U.X = NU.X
            and then U.Y = NU.Y
            and then U.Z = NU.Z,
            "f64 extreme normalize" & H'Image);
         Assert (abs (V (1) - 1.0) <= 1.0E-12, "f64 extreme rotate" & H'Image);
      end Check_64;

      procedure Sum_Overflows is
         Big     : constant Q32.Quaternion := (others => Float32_Value'Last);
         Ignored : constant Q32.Quaternion := Q32."+" (Big, Big);
      begin
         null;
      end Sum_Overflows;

      procedure Norm_Unrepresentable is
         Big     : constant Q64.Quaternion := (others => Float64_Value'Last);
         Ignored : constant Float64_Value := Q64.Norm (Big);
      begin
         null;
      end Norm_Unrepresentable;
   begin
      if not Native.Is_Available then
         return;
      end if;
      --  Squares overflow; squares underflow; largest finite components.
      Check_32 (1.0E30);
      Check_32 (Float32_Value'Last);
      Check_64 (1.0E200);
      Check_64 (Float64_Value'Last);
      Assert_Raises_OpenCV_Error (Sum_Overflows'Access, "sum overflow");
      Assert_Raises_OpenCV_Error
        (Norm_Unrepresentable'Access, "norm overflow");
      Assert
        (Q32.Norm ((1.0E-30, 0.0, 0.0, 0.0))
         = Native.Norm ((1.0E-30, 0.0, 0.0, 0.0)),
         "f32 underflowing norm");
      Assert
        (Q64.Norm ((1.0E-310, 0.0, 0.0, 0.0))
         = Native.Norm ((1.0E-310, 0.0, 0.0, 0.0)),
         "f64 subnormal norm");
      Assert (Q64.Norm ((1.0E-310, 0.0, 0.0, 0.0)) > 0.0, "subnormal kept");
   end Extreme_Magnitudes;

   --  Purpose: invalid input raises OpenCV_Error, never Constraint_Error, and
   --  the interpolation and tolerance ranges are those of the existing API.
   procedure Invalid_Inputs (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);

      --  Not static, so the zero reaches the run-time check.
      Zero : constant Float32_Value := From_Bits_32 (0);

      package Zero_Radian is new Q32.Angles (Float32_Value, V32, Zero);
      package Negative_Radian is new Q64.Angles (Float64_Value, V64, -1.0);

      I32 : constant Q32.Quaternion := Q32.Identity;
      I64 : constant Q64.Quaternion := Q64.Identity;

      Index : Natural := 0;

      procedure Attempt is
         Q : Q32.Quaternion;
         D : Q64.Quaternion;
         B : Boolean;
         M : M32.Matrix;
      begin
         case Index is
            when 1      =>
               Q := Q32."*" ((NaN_32, 0.0, 0.0, 0.0), I32);

            when 2      =>
               D := Q64.Normalize ((Infinity_64, 0.0, 0.0, 0.0));

            when 3      =>
               Q := Q32.Slerp (I32, I32, -0.001);

            when 4      =>
               Q := Q32.Nlerp (I32, I32, 1.001);

            when 5      =>
               D := Q64.Slerp (I64, I64, Q64.Fraction (NaN_64));

            when 6      =>
               B := Q32.Same_Rotation (I32, I32, -0.1);

            when 7      =>
               B := Q64.Same_Rotation (I64, I64, 1.5);

            when 8      =>
               Q :=
                 A32.From_Axis_Angle ((0.0, 0.0, 1.0), (Value => Infinity_32));

            when 9      =>
               D := A64.From_Axis_Angle ((NaN_64, 0.0, 1.0), (Value => 1.0));

            when 10     =>
               D := A64.From_Rotation_Vector ((0.0, NaN_64, 0.0));

            when 11     =>
               Q :=
                 Zero_Radian.From_Axis_Angle ((0.0, 0.0, 1.0), (Value => 1.0));

            when 12     =>
               D := Negative_Radian.From_Rotation_Vector ((0.0, 0.0, 1.0));

            when 13     =>
               Q := Q32.Normalize ((others => 0.0));

            when 14     =>
               Q :=
                 Q32.From_Rotation_Matrix
                   (((2.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0)));

            when 15     =>
               M := Q32.To_Rotation_Matrix ((others => 0.0));

            when others =>
               raise Program_Error;
         end case;
      end Attempt;
   begin
      if not Native.Is_Available then
         return;
      end if;
      for Case_Number in 1 .. 15 loop
         Index := Case_Number;
         Assert_Raises_OpenCV_Error
           (Attempt'Access, "invalid input" & Case_Number'Image);
      end loop;
      --  Range end points are accepted.
      Assert (Q32.Same_Rotation (Q32.Slerp (I32, I32, 0.0), I32), "T = 0");
      Assert (Q64.Same_Rotation (Q64.Nlerp (I64, I64, 1.0), I64), "T = 1");
      Assert
        (Q32.Same_Rotation (I32, (0.0, 1.0, 0.0, 0.0), 1.0), "tolerance 1");
      Assert (Q64.Same_Rotation (I64, I64, 0.0), "tolerance 0");
      pragma Warnings (Off, "condition is always True");
      Assert
        (Q32.Default_Tolerance = 1.0E-5
         and then Q64.Default_Tolerance = 1.0E-12,
         "default tolerances");
      pragma Warnings (On, "condition is always True");
      Assert (Q32.Quaternion'(others => <>).W = 0.0, "default is zero");
   end Invalid_Inputs;

   --  Purpose: the pure Ada products separate general multiplication from
   --  rigid rotation and keep the finite-value contract. Runs on every
   --  release, including those without native quaternions.
   procedure Product_Contracts (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);

      type Bounded is digits 6 range -10.0 .. 10.0;
      package BM is new OpenCV.Core.Fixed_Matrices (Bounded, 3, 3);
      package BV is new OpenCV.Core.Vectors (Bounded, 3);
      package BP is new
        OpenCV.Core.Generic_Matrix_Vector_Products (Bounded, BM, BV);

      Unit         : constant M32.Matrix :=
        ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0));
      Scale        : constant M32.Matrix :=
        ((2.0, 0.0, 0.0), (0.0, 3.0, 0.0), (0.0, 0.0, 4.0));
      Shear        : constant M32.Matrix :=
        ((1.0, 1.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0));
      Mirror       : constant M32.Matrix :=
        ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, -1.0));
      Not_A_Number : constant M32.Matrix :=
        ((NaN_32, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0));
      Ones         : constant V32.Vector := (1.0, 1.0, 1.0);
      Index        : Natural := 0;

      procedure Attempt is
         V : V32.Vector;
         D : V64.Vector;
      begin
         case Index is
            when 1      =>
               V := P32.Rotate (Scale, Ones);

            when 2      =>
               V := P32.Rotate (Shear, Ones);

            when 3      =>
               V := P32.Rotate (Mirror, Ones);

            when 4      =>
               V := P32.Rotate (Not_A_Number, Ones);

            when 5      =>
               V := P32.Multiply (Not_A_Number, Ones);

            when 6      =>
               V := P32.Multiply (Unit, (Infinity_32, 0.0, 0.0));

            when 7      =>
               V := P32.Rotate (Unit, (0.0, NaN_32, 0.0));

            when 8      =>
               V := P32.Multiply (Scale, (Float32_Value'Last, 0.0, 0.0));

            when 9      =>
               D :=
                 P64.Multiply
                   (((1.0, 1.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0)),
                    (Float64_Value'Last, Float64_Value'Last, 0.0));

            when others =>
               raise Program_Error;
         end case;
      end Attempt;

      procedure Leaves_Range is
         Twice   : constant BM.Matrix := (others => (others => 2.0));
         Ignored : constant BV.Vector := BP.Multiply (Twice, (others => 5.0));
      begin
         null;
      end Leaves_Range;

      Scaled : constant V32.Vector := P32.Multiply (Scale, Ones);
      Tiny   : constant V64.Vector :=
        P64.Rotate
          (((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0)),
           (1.0E-310, 0.0, 0.0));
   begin
      Assert
        (Scaled (0) = 2.0 and then Scaled (1) = 3.0 and then Scaled (2) = 4.0,
         "general matrices multiply");
      Assert (Tiny (0) = 1.0E-310, "subnormal preserved");
      for Case_Number in 1 .. 9 loop
         Index := Case_Number;
         Assert_Raises_OpenCV_Error
           (Attempt'Access, "product contract" & Case_Number'Image);
      end loop;
      begin
         Leaves_Range;
         Assert (False, "range constraint not applied");
      exception
         when Constraint_Error =>
            null;
      end;
   end Product_Contracts;

   --  Purpose: angles need not be radians. With One_Radian = 180 / pi a
   --  quarter turn is written and read back as 90 degrees.
   procedure Angle_Units_Are_Converted (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
      package DM is new OpenCV.Core.Fixed_Matrices (Plain_Single, 3, 3);
      package DV is new OpenCV.Core.Vectors (Plain_Single, 3);
      package Triples is new
        OpenCV.Core.Vectors (Rotation_Test_Units.Degrees, 3);
      package Attitude is new
        OpenCV.Core.Generic_Quaternions (Plain_Single, DM, DV);
      package Turns is new
        Attitude.Angles (Rotation_Test_Units.Degrees, Triples, 57.295_78);
   begin
      if not Native.Is_Available then
         return;
      end if;
      declare
         Q : constant Attitude.Quaternion :=
           Turns.From_Axis_Angle ((0.0, 0.0, 1.0), (Value => 90.0));
         V : constant DV.Vector := Attitude.Rotate (Q, (1.0, 0.0, 0.0));
         R : constant Triples.Vector := Turns.To_Rotation_Vector (Q);
      begin
         Assert (abs (Float (V (1)) - 1.0) <= 1.0E-6, "quarter turn");
         Assert (abs (Float (R (2)) - 90.0) <= 1.0E-3, "degrees returned");
         Assert
           (Attitude.Same_Rotation (Turns.From_Rotation_Vector (R), Q),
            "degree rotation vector");
      end;
   end Angle_Units_Are_Converted;

   --  Purpose: scaling back to the caller's angle unit is checked. A range
   --  constraint of the angle subtype raises Constraint_Error, and a scaled
   --  component that overflows raises OpenCV_Error.
   procedure Angle_Result_Limits (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
      subtype Unsigned_Angle is Float32_Value range 0.0 .. 10.0;
      package Triples is new OpenCV.Core.Vectors (Unsigned_Angle, 3);
      package Unsigned_Turns is new Q32.Angles (Unsigned_Angle, Triples, 1.0);
      package Huge_Unit is new
        Q32.Angles (Float32_Value, V32, Float32_Value'Last);

      --  A quarter turn about -Z has a negative rotation vector component.
      Clockwise : constant Q32.Quaternion :=
        (0.707_106_8, 0.0, 0.0, -0.707_106_8);
      Half_Turn : constant Q32.Quaternion := (0.0, 0.0, 0.0, 1.0);

      procedure Overflow is
         Ignored : constant V32.Vector :=
           Huge_Unit.To_Rotation_Vector (Half_Turn);
      begin
         null;
      end Overflow;
   begin
      if not Native.Is_Available then
         return;
      end if;
      begin
         declare
            Ignored : constant Triples.Vector :=
              Unsigned_Turns.To_Rotation_Vector (Clockwise);
         begin
            Assert (False, "range constraint not applied");
         end;
      exception
         when Constraint_Error =>
            null;
      end;
      Assert_Raises_OpenCV_Error (Overflow'Access, "scaled overflow");
   end Angle_Result_Limits;

   --  Purpose: without native quaternions (OpenCV 4.1) every operation of the
   --  generic packages fails with OpenCV_Error. The pure products still work,
   --  as Product_Contracts shows.
   procedure Unavailable_Behavior (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
      Index : Natural := 0;

      procedure Attempt is
         I : constant Q32.Quaternion := Q32.Identity;
         Q : Q32.Quaternion;
         F : Float32_Value;
         M : M32.Matrix;
         V : V32.Vector;
         D : Q64.Quaternion;
      begin
         case Index is
            when 1      =>
               Q := Q32."+" (I, I);

            when 2      =>
               Q := Q32."*" (I, I);

            when 3      =>
               F := Q32.Norm (I);

            when 4      =>
               M := Q32.To_Rotation_Matrix (I);

            when 5      =>
               V := Q32.Rotate (I, (1.0, 0.0, 0.0));

            when 6      =>
               Q := Q32.Slerp (I, I, 0.5);

            when 7      =>
               D := A64.From_Axis_Angle ((0.0, 0.0, 1.0), (Value => 1.0));

            when 8      =>
               V := A32.To_Rotation_Vector (I);

            when others =>
               raise Program_Error;
         end case;
      end Attempt;
   begin
      Assert (Q32.Is_Available = Native.Is_Available, "availability agrees");
      if Q32.Is_Available then
         return;
      end if;
      for Case_Number in 1 .. 8 loop
         Index := Case_Number;
         Assert_Raises_OpenCV_Error
           (Attempt'Access, "unavailable" & Case_Number'Image);
      end loop;
   end Unavailable_Behavior;

   function Suite return AUnit.Test_Suites.Access_Test_Suite is
      procedure Add (Name : String; Method : Caller.Test_Method) is
      begin
         Result.Add_Test (Caller.Create ("Generic rotation: " & Name, Method));
      end Add;
   begin
      Add ("native parity", Native_Parity'Access);
      Add ("extreme magnitudes", Extreme_Magnitudes'Access);
      Add ("invalid inputs", Invalid_Inputs'Access);
      Add ("product contracts", Product_Contracts'Access);
      Add ("angle units", Angle_Units_Are_Converted'Access);
      Add ("angle result limits", Angle_Result_Limits'Access);
      Add ("unavailable behavior", Unavailable_Behavior'Access);
      return Result'Access;
   end Suite;
end Generic_Rotation_Contract_Tests;
