with Ada.Numerics;
with Ada.Numerics.Long_Elementary_Functions;
use Ada.Numerics.Long_Elementary_Functions;
with Ada.Unchecked_Conversion;
with AUnit.Assertions;                       use AUnit.Assertions;
with AUnit.Test_Caller;
with Interfaces;
with Mat_Test_Support;                       use Mat_Test_Support;
with OpenCV;                                 use OpenCV;
with OpenCV.Core.Float32_Matx3x3;
with OpenCV.Core.Float32_Vec3;
with OpenCV.Core.Float64_Matx3x3;
with OpenCV.Core.Float64_Vec3;
with OpenCV.Core.Quaternions;                use OpenCV.Core.Quaternions;

package body Quaternion_Range_Tests is

   --  NaN and infinities are passed to the public API deliberately.
   pragma Suppress (Validity_Check);

   package Caller is new AUnit.Test_Caller (Mat_Test_Fixture);
   Result : aliased AUnit.Test_Suites.Test_Suite;

   --  Both precisions are driven through one Long_Float view, so that every
   --  property is stated once. Expected values are computed by hand.
   type Precision is (Single, Double);
   type Quad is record
      W, X, Y, Z : Long_Float := 0.0;
   end record;
   type Triple is array (0 .. 2) of Long_Float;
   type Square is array (0 .. 2, 0 .. 2) of Long_Float;

   type Operation is
     (Norm_Op,
      Normalize_Op,
      Inverse_Op,
      Matrix_Op,
      Rotate_Op,
      Vector_Op,
      Slerp_Op,
      Nlerp_Op,
      Same_Op);

   Half_Root : constant Long_Float := Sqrt (0.5);
   Pi        : constant Long_Float := Ada.Numerics.Pi;

   function Narrow (Q : Quad) return Float32_Quaternion
   is (Float32_Value (Q.W),
       Float32_Value (Q.X),
       Float32_Value (Q.Y),
       Float32_Value (Q.Z));

   function Exact (Q : Quad) return Float64_Quaternion
   is (Float64_Value (Q.W),
       Float64_Value (Q.X),
       Float64_Value (Q.Y),
       Float64_Value (Q.Z));

   function Wide (Q : Float32_Quaternion) return Quad
   is (Long_Float (Q.W), Long_Float (Q.X), Long_Float (Q.Y), Long_Float (Q.Z));

   function Wide (Q : Float64_Quaternion) return Quad
   is (Long_Float (Q.W), Long_Float (Q.X), Long_Float (Q.Y), Long_Float (Q.Z));

   function Narrow (V : Triple) return OpenCV.Core.Float32_Vec3.Vector
   is (Float32_Value (V (0)), Float32_Value (V (1)), Float32_Value (V (2)));

   function Exact (V : Triple) return OpenCV.Core.Float64_Vec3.Vector
   is (Float64_Value (V (0)), Float64_Value (V (1)), Float64_Value (V (2)));

   function Wide (V : OpenCV.Core.Float32_Vec3.Vector) return Triple
   is (Long_Float (V (0)), Long_Float (V (1)), Long_Float (V (2)));

   function Wide (V : OpenCV.Core.Float64_Vec3.Vector) return Triple
   is (Long_Float (V (0)), Long_Float (V (1)), Long_Float (V (2)));

   function Norm_Of (P : Precision; Q : Quad) return Long_Float
   is (case P is
         when Single => Long_Float (Norm (Narrow (Q))),
         when Double => Long_Float (Norm (Exact (Q))));

   function Normalized (P : Precision; Q : Quad) return Quad
   is (case P is
         when Single => Wide (Normalize (Narrow (Q))),
         when Double => Wide (Normalize (Exact (Q))));

   function Inverted (P : Precision; Q : Quad) return Quad
   is (case P is
         when Single => Wide (Inverse (Narrow (Q))),
         when Double => Wide (Inverse (Exact (Q))));

   function Matrix_Of (P : Precision; Q : Quad) return Square is
      Value : Square;
   begin
      case P is
         when Single =>
            declare
               M : constant OpenCV.Core.Float32_Matx3x3.Matrix :=
                 To_Rotation_Matrix (Narrow (Q));
            begin
               for R in Value'Range (1) loop
                  for C in Value'Range (2) loop
                     Value (R, C) := Long_Float (M (R, C));
                  end loop;
               end loop;
            end;

         when Double =>
            declare
               M : constant OpenCV.Core.Float64_Matx3x3.Matrix :=
                 To_Rotation_Matrix (Exact (Q));
            begin
               for R in Value'Range (1) loop
                  for C in Value'Range (2) loop
                     Value (R, C) := Long_Float (M (R, C));
                  end loop;
               end loop;
            end;
      end case;
      return Value;
   end Matrix_Of;

   function Rotated (P : Precision; Q : Quad; V : Triple) return Triple
   is (case P is
         when Single => Wide (Rotate (Narrow (Q), Narrow (V))),
         when Double => Wide (Rotate (Exact (Q), Exact (V))));

   function Vector_Of (P : Precision; Q : Quad) return Triple
   is (case P is
         when Single => Wide (To_Rotation_Vector (Narrow (Q))),
         when Double => Wide (To_Rotation_Vector (Exact (Q))));

   function Slerped (P : Precision; A, B : Quad; T : Long_Float) return Quad
   is (case P is
         when Single =>
           Wide (Slerp (Narrow (A), Narrow (B), Float32_Value (T))),
         when Double =>
           Wide (Slerp (Exact (A), Exact (B), Float64_Value (T))));

   function Nlerped (P : Precision; A, B : Quad; T : Long_Float) return Quad
   is (case P is
         when Single =>
           Wide (Nlerp (Narrow (A), Narrow (B), Float32_Value (T))),
         when Double =>
           Wide (Nlerp (Exact (A), Exact (B), Float64_Value (T))));

   function Same (P : Precision; A, B : Quad) return Boolean
   is (case P is
         when Single => Same_Rotation (Narrow (A), Narrow (B)),
         when Double => Same_Rotation (Exact (A), Exact (B)));

   function Dotted (P : Precision; A, B : Quad) return Long_Float
   is (case P is
         when Single => Long_Float (Dot (Narrow (A), Narrow (B))),
         when Double => Long_Float (Dot (Exact (A), Exact (B))));

   function Axis_Angle
     (P : Precision; Axis : Triple; Angle : Long_Float) return Quad
   is (case P is
         when Single =>
           Wide (From_Axis_Angle (Narrow (Axis), Float32_Value (Angle))),
         when Double =>
           Wide (From_Axis_Angle (Exact (Axis), Float64_Value (Angle))));

   function Rotation_Vector (P : Precision; V : Triple) return Quad
   is (case P is
         when Single => Wide (From_Rotation_Vector (Narrow (V))),
         when Double => Wide (From_Rotation_Vector (Exact (V))));

   --  Magnitudes per precision. Huge squares overflow; Little squares
   --  underflow; Least is the smallest subnormal.

   function Huge (P : Precision) return Long_Float
   is (case P is
         when Single => 1.0E30,
         when Double => 1.0E200);

   function Little (P : Precision) return Long_Float
   is (case P is
         when Single => 1.0E-30,
         when Double => 1.0E-200);

   function Largest (P : Precision) return Long_Float
   is (case P is
         when Single => Long_Float (Float32_Value'Last),
         when Double => Long_Float'Last);

   function Least (P : Precision) return Long_Float
   is (Long_Float'Scaling
         (1.0,
          (case P is
             when Single => -149,
             when Double => -1074)));

   function Epsilon (P : Precision) return Long_Float
   is (case P is
         when Single => 1.0E-5,
         when Double => 1.0E-12);

   --  Comparisons. Near is absolute; Relative is scaled by Expected.

   function Near (P : Precision; A, B : Long_Float) return Boolean
   is (abs (A - B) <= Epsilon (P));

   function Relative
     (P : Precision; Value, Expected : Long_Float) return Boolean
   is (abs (Value / Expected - 1.0) <= 10.0 * Epsilon (P));

   function Near (P : Precision; A, B : Quad) return Boolean
   is (Near (P, A.W, B.W)
       and then Near (P, A.X, B.X)
       and then Near (P, A.Y, B.Y)
       and then Near (P, A.Z, B.Z));

   function Near (P : Precision; A, B : Triple) return Boolean
   is (for all I in A'Range => Near (P, A (I), B (I)));

   function Near (P : Precision; A, B : Square) return Boolean
   is (for all R in A'Range (1) =>
         (for all C in A'Range (2) => Near (P, A (R, C), B (R, C))));

   function Times (Matrix : Square; V : Triple) return Triple
   is (Matrix (0, 0) * V (0) + Matrix (0, 1) * V (1) + Matrix (0, 2) * V (2),
       Matrix (1, 0) * V (0) + Matrix (1, 1) * V (1) + Matrix (1, 2) * V (2),
       Matrix (2, 0) * V (0) + Matrix (2, 1) * V (1) + Matrix (2, 2) * V (2));

   procedure Check (P : Precision; Value : Boolean; Message : String) is
   begin
      Assert (Value, P'Image & ": " & Message);
   end Check;

   procedure Run (P : Precision; Op : Operation; Q : Quad) is
      Identity : constant Quad := (1.0, 0.0, 0.0, 0.0);
      Q_Result : Quad;
      V_Result : Triple;
      pragma Warnings (Off, Q_Result);
      pragma Warnings (Off, V_Result);
   begin
      case Op is
         when Norm_Op      =>
            Q_Result.W := Norm_Of (P, Q);

         when Normalize_Op =>
            Q_Result := Normalized (P, Q);

         when Inverse_Op   =>
            Q_Result := Inverted (P, Q);

         when Matrix_Op    =>
            V_Result := Times (Matrix_Of (P, Q), (1.0, 0.0, 0.0));

         when Rotate_Op    =>
            V_Result := Rotated (P, Q, (1.0, 0.0, 0.0));

         when Vector_Op    =>
            V_Result := Vector_Of (P, Q);

         when Slerp_Op     =>
            Q_Result := Slerped (P, Identity, Q, 0.5);

         when Nlerp_Op     =>
            Q_Result := Nlerped (P, Q, Identity, 0.5);

         when Same_Op      =>
            Q_Result.W := (if Same (P, Q, Identity) then 1.0 else 0.0);
      end case;
   end Run;

   procedure Check_Raises
     (P : Precision; Op : Operation; Q : Quad; Message : String)
   is
      procedure Attempt is
      begin
         Run (P, Op, Q);
      end Attempt;
   begin
      Assert_Raises_OpenCV_Error
        (Attempt'Access, P'Image & " " & Op'Image & ": " & Message);
   end Check_Raises;

   --  (H, 0, 0, H) is a 90 degree rotation about Z whatever H is.
   function Quarter_Z (Magnitude : Long_Float) return Quad
   is (Magnitude, 0.0, 0.0, Magnitude);

   Unit_Quarter_Z : constant Quad := (Half_Root, 0.0, 0.0, Half_Root);
   Quarter_Matrix : constant Square :=
     ((0.0, -1.0, 0.0), (1.0, 0.0, 0.0), (0.0, 0.0, 1.0));
   X_Axis         : constant Triple := (1.0, 0.0, 0.0);
   Y_Axis         : constant Triple := (0.0, 1.0, 0.0);

   --  Purpose: the first reported defect. Normalize returned (0, 0, 0, 0)
   --  when the squared norm overflowed.
   procedure Overflow_Normalize (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
   begin
      if not Is_Available then
         return;
      end if;
      for P in Precision loop
         Check
           (P,
            Near (P, Normalized (P, Quarter_Z (Huge (P))), Unit_Quarter_Z),
            "huge normalize");
         Check
           (P,
            Relative
              (P, Norm_Of (P, Quarter_Z (Huge (P))), Sqrt (2.0) * Huge (P)),
            "representable huge norm");
         Check
           (P,
            Same (P, Quarter_Z (Huge (P)), Unit_Quarter_Z),
            "huge Same_Rotation");
      end loop;
   end Overflow_Normalize;

   --  Purpose: the second reported defect. To_Rotation_Matrix returned the
   --  identity when the squared norm overflowed.
   procedure Overflow_Rotation_Matrix (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
   begin
      if not Is_Available then
         return;
      end if;
      for P in Precision loop
         Check
           (P,
            Near (P, Matrix_Of (P, Quarter_Z (Huge (P))), Quarter_Matrix),
            "huge rotation matrix");
      end loop;
   end Overflow_Rotation_Matrix;

   --  Purpose: the third reported defect. Rotate returned its input vector
   --  when the squared norm overflowed. Rotation-vector conversion, which
   --  shares the normalization, is checked too.
   procedure Overflow_Rotate (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
   begin
      if not Is_Available then
         return;
      end if;
      for P in Precision loop
         Check
           (P,
            Near (P, Rotated (P, Quarter_Z (Huge (P)), X_Axis), Y_Axis),
            "huge rotate");
         Check
           (P,
            Near
              (P,
               Vector_Of (P, Quarter_Z (Huge (P))),
               Triple'(0.0, 0.0, Pi / 2.0)),
            "huge rotation vector");
      end loop;
   end Overflow_Rotate;

   --  Purpose: inversion of a quaternion whose squared norm overflows is
   --  representable and must not collapse to zero.
   procedure Overflow_Inverse (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
   begin
      if not Is_Available then
         return;
      end if;
      for P in Precision loop
         declare
            Value : constant Quad := Inverted (P, Quarter_Z (Huge (P)));
            Part  : constant Long_Float := 0.5 / Huge (P);
         begin
            Check
              (P,
               Relative (P, Value.W, Part)
               and then Relative (P, Value.Z, -Part)
               and then Value.X = 0.0
               and then Value.Y = 0.0,
               "huge inverse");
         end;
      end loop;
   end Overflow_Inverse;

   --  Purpose: interpolation between an ordinary and a huge endpoint gives
   --  the 45 degree rotation, not an endpoint.
   procedure Overflow_Interpolation (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
      Identity : constant Quad := (1.0, 0.0, 0.0, 0.0);
      Expected : constant Quad := (Cos (Pi / 8.0), 0.0, 0.0, Sin (Pi / 8.0));
   begin
      if not Is_Available then
         return;
      end if;
      for P in Precision loop
         declare
            Big : constant Quad := Quarter_Z (Huge (P));
            Neg : constant Quad := (-Big.W, 0.0, 0.0, -Big.Z);
         begin
            Check
              (P,
               Near (P, Slerped (P, Identity, Big, 0.5), Expected),
               "slerp to a huge endpoint");
            Check
              (P,
               Near (P, Slerped (P, Big, Identity, 0.5), Expected),
               "slerp from a huge endpoint");
            Check
              (P,
               Near (P, Nlerped (P, Identity, Big, 0.5), Expected),
               "nlerp to a huge endpoint");
            Check
              (P,
               Near (P, Nlerped (P, Identity, Neg, 0.5), Expected),
               "nlerp takes the short arc to a huge negated endpoint");
         end;
      end loop;
   end Overflow_Interpolation;

   --  Purpose: with the largest finite components the norm itself is not
   --  representable and Norm raises, while direction-only operations and the
   --  subnormal inverse still succeed.
   procedure Largest_Finite (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
      Half : constant Quad := (0.5, 0.5, 0.5, 0.5);
   begin
      if not Is_Available then
         return;
      end if;
      for P in Precision loop
         declare
            M    : constant Long_Float := Largest (P);
            All4 : constant Quad := (M, M, M, M);
            Inv  : constant Quad := Inverted (P, All4);
         begin
            Check_Raises (P, Norm_Op, All4, "unrepresentable norm");
            Check (P, Near (P, Normalized (P, All4), Half), "max normalize");
            --  (1, 1, 1, 1) / 2 cycles x -> y -> z -> x.
            Check
              (P, Near (P, Rotated (P, All4, X_Axis), Y_Axis), "max rotate");
            Check
              (P,
               Near
                 (P,
                  Times (Matrix_Of (P, All4), Y_Axis),
                  Triple'(0.0, 0.0, 1.0)),
               "max matrix");
            Check
              (P,
               Inv.W > 0.0
               and then abs (Inv.W * M - 0.25) <= 1.0E-4
               and then Inv.X = -Inv.W
               and then Inv.Y = -Inv.W
               and then Inv.Z = -Inv.W,
               "max inverse is subnormal, not zero");
            Check
              (P,
               Norm_Of (P, (M, 0.0, 0.0, 0.0)) = M,
               "a representable largest norm is exact");
         end;
      end loop;
   end Largest_Finite;

   --  Purpose: the norm of tiny or subnormal components is computed, not
   --  flushed to zero, and operations below the documented limit still raise.
   procedure Underflow_And_Subnormals (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
   begin
      if not Is_Available then
         return;
      end if;
      for P in Precision loop
         declare
            T     : constant Long_Float := Little (P);
            D     : constant Long_Float := Least (P);
            Tiny  : constant Quad := (3.0 * T, 4.0 * T, 0.0, 0.0);
            Sub   : constant Quad := (0.0, 0.0, 768.0 * D, 1024.0 * D);
            Floor : constant Quad := (D, 0.0, 0.0, 0.0);
         begin
            Check (P, Relative (P, Norm_Of (P, Tiny), 5.0 * T), "tiny norm");
            Check (P, Norm_Of (P, Sub) = 1280.0 * D, "subnormal norm");
            Check (P, Norm_Of (P, Floor) = D, "smallest subnormal norm");
            for Op in Operation loop
               if Op /= Norm_Op then
                  Check_Raises (P, Op, Tiny, "tiny quaternion");
                  Check_Raises (P, Op, Sub, "subnormal quaternion");
                  Check_Raises (P, Op, Floor, "smallest subnormal");
               end if;
            end loop;
            --  The documented limits are unchanged: norm 1.0E-6 for
            --  Normalize and squared norm 1.0E-6 for Inverse.
            Check
              (P,
               Near (P, Normalized (P, (1.0E-5, 0.0, 0.0, 0.0)).W, 1.0),
               "norm above the limit");
            Check_Raises
              (P, Normalize_Op, (1.0E-7, 0.0, 0.0, 0.0), "below the limit");
            Check
              (P,
               Relative (P, Inverted (P, (2.0E-3, 0.0, 0.0, 0.0)).W, 500.0),
               "squared norm above the limit");
            Check_Raises
              (P, Inverse_Op, (5.0E-4, 0.0, 0.0, 0.0), "below the limit");
         end;
      end loop;
   end Underflow_And_Subnormals;

   --  Purpose: the zero quaternion still has norm zero and no direction.
   procedure Zero_Quaternion (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
      Zero : constant Quad := (others => 0.0);
   begin
      if not Is_Available then
         return;
      end if;
      for P in Precision loop
         Check (P, Norm_Of (P, Zero) = 0.0, "zero norm");
         for Op in Operation loop
            if Op /= Norm_Op then
               Check_Raises (P, Op, Zero, "zero quaternion");
            end if;
         end loop;
      end loop;
   end Zero_Quaternion;

   --  Purpose: components of very different magnitudes keep every
   --  representable part of the result.
   procedure Mixed_Magnitudes (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
   begin
      if not Is_Available then
         return;
      end if;
      for P in Precision loop
         declare
            H      : constant Long_Float := Huge (P);
            T      : constant Long_Float := Little (P);
            Large  : constant Quad := (H, 1.0, 0.0, 0.0);
            Small  : constant Quad := (1.0, 0.0, T, 0.0);
            Unit_L : constant Quad := Normalized (P, Large);
         begin
            Check (P, Relative (P, Norm_Of (P, Large), H), "mixed norm");
            Check
              (P,
               Near (P, Unit_L.W, 1.0)
               and then Relative (P, Unit_L.X, 1.0 / H),
               "small part of a huge quaternion survives normalization");
            Check
              (P,
               Relative (P, Inverted (P, Large).W, 1.0 / H),
               "mixed inverse");
            Check
              (P,
               Relative (P, Vector_Of (P, Small) (1), 2.0 * T),
               "tiny rotation survives conversion");
            --  Native dot forms each product separately, so reciprocal
            --  magnitudes are exact.
            Check
              (P,
               Near
                 (P,
                  Dotted (P, (H, 1.0 / H, 0.0, 0.0), (1.0 / H, H, 0.0, 0.0)),
                  2.0),
               "mixed dot");
         end;
      end loop;
   end Mixed_Magnitudes;

   --  Purpose: a power-of-two rescaling of a general quaternion changes no
   --  orientation result, and the matrix agrees with Rotate at every scale.
   procedure Scale_Consistency (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
      Base  : constant Quad := (1.0, 2.0, -3.0, 4.0);
      Other : constant Quad := (4.0, -1.0, 2.0, 1.0);
      V     : constant Triple := (0.25, -1.5, 2.0);
   begin
      if not Is_Available then
         return;
      end if;
      for P in Precision loop
         declare
            Big    : constant Integer :=
              (case P is
                 when Single => 120,
                 when Double => 1_000);
            Scales : constant array (1 .. 5) of Integer :=
              (-12, 0, 40, Big / 2 + 10, Big);
         begin
            for Exponent of Scales loop
               declare
                  function Scaled (Q : Quad) return Quad
                  is (Long_Float'Scaling (Q.W, Exponent),
                      Long_Float'Scaling (Q.X, Exponent),
                      Long_Float'Scaling (Q.Y, Exponent),
                      Long_Float'Scaling (Q.Z, Exponent));

                  Q     : constant Quad := Scaled (Base);
                  Label : constant String := " at 2 **" & Exponent'Image;
                  M     : constant Square := Matrix_Of (P, Q);
               begin
                  Check
                    (P, Near (P, M, Matrix_Of (P, Base)), "matrix" & Label);
                  Check
                    (P,
                     Near (P, Rotated (P, Q, V), Times (M, V)),
                     "matrix agrees with Rotate" & Label);
                  Check
                    (P,
                     Near (P, Normalized (P, Q), Normalized (P, Base)),
                     "normalize" & Label);
                  Check
                    (P,
                     Near (P, Vector_Of (P, Q), Vector_Of (P, Base)),
                     "rotation vector" & Label);
                  Check
                    (P,
                     Near
                       (P,
                        Slerped (P, Q, Other, 0.3),
                        Slerped (P, Base, Other, 0.3))
                     and then Near
                                (P,
                                 Nlerped (P, Other, Q, 0.7),
                                 Nlerped (P, Other, Base, 0.7)),
                     "interpolation" & Label);
                  Check
                    (P,
                     Relative
                       (P,
                        Norm_Of (P, Q),
                        Long_Float'Scaling (Sqrt (30.0), Exponent)),
                     "norm" & Label);
                  Check
                    (P,
                     Relative
                       (P,
                        Inverted (P, Q).Z,
                        Long_Float'Scaling (-4.0 / 30.0, -Exponent)),
                     "inverse" & Label);
               end;
            end loop;
         end;
      end loop;
   end Scale_Consistency;

   --  Purpose: axis and rotation-vector construction use only the direction
   --  (and angle), so their squared lengths may overflow or underflow.
   procedure Axis_And_Rotation_Vector (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
   begin
      if not Is_Available then
         return;
      end if;
      for P in Precision loop
         declare
            H     : constant Long_Float := Huge (P);
            T     : constant Long_Float := Little (P);
            M     : constant Long_Float := Largest (P);
            Third : constant Long_Float := Sqrt (1.0 / 3.0);
            Kept  : constant Quad := Rotation_Vector (P, (0.0, 0.0, T));
            Turns : constant Quad := Rotation_Vector (P, (0.0, 0.0, H));

            procedure Tiny_Axis is
               Ignored : constant Quad := Axis_Angle (P, (0.0, 0.0, T), 1.0);
            begin
               null;
            end Tiny_Axis;

            procedure Unrepresentable_Angle is
               Ignored : constant Quad := Rotation_Vector (P, (M, M, M));
            begin
               null;
            end Unrepresentable_Angle;
         begin
            Check
              (P,
               Near
                 (P, Axis_Angle (P, (0.0, 0.0, H), Pi / 2.0), Unit_Quarter_Z),
               "huge axis");
            Check
              (P,
               Near
                 (P,
                  Axis_Angle (P, (M, M, M), Pi),
                  Quad'(0.0, Third, Third, Third)),
               "largest axis");
            Check
              (P,
               Kept.W = 1.0 and then Relative (P, Kept.Z, 0.5 * T),
               "tiny rotation vector is not rounded to the identity");
            Check
              (P,
               Near (P, Turns.W * Turns.W + Turns.Z * Turns.Z, 1.0)
               and then Turns.X = 0.0
               and then Turns.Y = 0.0,
               "huge representable angle gives a unit quaternion");
            Assert_Raises_OpenCV_Error
              (Tiny_Axis'Access, P'Image & ": tiny axis");
            Assert_Raises_OpenCV_Error
              (Unrepresentable_Angle'Access,
               P'Image & ": unrepresentable angle");
         end;
      end loop;
   end Axis_And_Rotation_Vector;

   function Bits_32 is new
     Ada.Unchecked_Conversion (Interfaces.Unsigned_32, Float32_Value);

   --  Exponent all ones: a zero payload is infinity, nonzero is NaN. The
   --  other components are huge, so that rescaling is active as well.
   procedure Non_Finite_Components (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
      Patterns : constant array (1 .. 3) of Long_Float :=
        (Long_Float (Bits_32 (16#7FC0_0000#)),
         Long_Float (Bits_32 (16#7F80_0000#)),
         Long_Float (Bits_32 (16#FF80_0000#)));
   begin
      if not Is_Available then
         return;
      end if;
      for P in Precision loop
         for Value of Patterns loop
            for Position in 1 .. 4 loop
               declare
                  H : constant Long_Float := Huge (P);
                  Q : Quad := (H, H, H, H);
               begin
                  case Position is
                     when 1      =>
                        Q.W := Value;

                     when 2      =>
                        Q.X := Value;

                     when 3      =>
                        Q.Y := Value;

                     when others =>
                        Q.Z := Value;
                  end case;
                  for Op in Operation loop
                     Check_Raises (P, Op, Q, "non-finite component");
                  end loop;
               end;
            end loop;
         end loop;
      end loop;
   end Non_Finite_Components;

   --  Purpose: results that are genuinely unrepresentable raise instead of
   --  being published, and rescaling does not widen what is accepted as a
   --  rotation matrix.
   procedure Unrepresentable_Results (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
   begin
      if not Is_Available then
         return;
      end if;
      for P in Precision loop
         declare
            H : constant Long_Float := Huge (P);

            procedure Huge_Dot is
               Ignored : constant Long_Float :=
                 Dotted (P, Quarter_Z (H), Quarter_Z (H));
            begin
               null;
            end Huge_Dot;

            procedure Huge_Matrix is
            begin
               case P is
                  when Single =>
                     declare
                        Ignored : constant Float32_Quaternion :=
                          From_Rotation_Matrix
                            (OpenCV.Core.Float32_Matx3x3.Matrix'
                               ((Float32_Value (H), 0.0, 0.0),
                                (0.0, 1.0, 0.0),
                                (0.0, 0.0, 1.0)));
                     begin
                        null;
                     end;

                  when Double =>
                     declare
                        Big     : constant Float64_Value := Float64_Value (H);
                        Negated : constant Float64_Value := Float64_Value (-H);
                        Ignored : constant Float64_Quaternion :=
                          From_Rotation_Matrix
                            (OpenCV.Core.Float64_Matx3x3.Matrix'
                               ((Big, Big, 0.0),
                                (Big, Negated, 0.0),
                                (0.0, 0.0, 1.0)));
                     begin
                        null;
                     end;
               end case;
            end Huge_Matrix;
         begin
            Assert_Raises_OpenCV_Error
              (Huge_Dot'Access, P'Image & ": unrepresentable dot");
            Assert_Raises_OpenCV_Error
              (Huge_Matrix'Access, P'Image & ": huge non-rotation matrix");
         end;
      end loop;
   end Unrepresentable_Results;

   --  Purpose: range handling adds no substitute implementation. On releases
   --  without cv::Quat, extreme inputs raise like every other input.
   procedure Historical_Availability (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
   begin
      if Is_Available then
         return;
      end if;
      for P in Precision loop
         for Op in Operation loop
            Check_Raises (P, Op, Quarter_Z (Huge (P)), "unavailable, huge");
            Check_Raises (P, Op, Quarter_Z (Little (P)), "unavailable, tiny");
         end loop;
      end loop;
   end Historical_Availability;

   function Suite return AUnit.Test_Suites.Access_Test_Suite is
      procedure Add (Name : String; Method : Caller.Test_Method) is
      begin
         Result.Add_Test (Caller.Create ("Quaternion range " & Name, Method));
      end Add;
   begin
      Add ("overflow normalize", Overflow_Normalize'Access);
      Add ("overflow rotation matrix", Overflow_Rotation_Matrix'Access);
      Add ("overflow vector rotation", Overflow_Rotate'Access);
      Add ("overflow inverse", Overflow_Inverse'Access);
      Add ("overflow interpolation", Overflow_Interpolation'Access);
      Add ("largest finite components", Largest_Finite'Access);
      Add ("underflow and subnormals", Underflow_And_Subnormals'Access);
      Add ("zero quaternion", Zero_Quaternion'Access);
      Add ("mixed magnitudes", Mixed_Magnitudes'Access);
      Add ("scale consistency", Scale_Consistency'Access);
      Add ("axis and rotation vector", Axis_And_Rotation_Vector'Access);
      Add ("non-finite components", Non_Finite_Components'Access);
      Add ("unrepresentable results", Unrepresentable_Results'Access);
      Add ("historical availability", Historical_Availability'Access);
      return Result'Access;
   end Suite;

end Quaternion_Range_Tests;
