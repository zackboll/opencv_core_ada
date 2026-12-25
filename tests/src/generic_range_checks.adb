with Ada.Unchecked_Conversion;
with AUnit.Assertions; use AUnit.Assertions;
with OpenCV.Core.Generic_Matrix_Vector_Products;

package body Generic_Range_Checks is

   --  Invalid representations are passed to the public API deliberately.
   pragma Suppress (Validity_Check);

   subtype Small is Real range -10.0 .. 10.0;
   subtype Wide is Real range -Wide_Bound .. Wide_Bound;

   package SM is new OpenCV.Core.Fixed_Matrices (Small, 3, 3);
   package SV is new OpenCV.Core.Vectors (Small, 3);
   package WM is new OpenCV.Core.Fixed_Matrices (Wide, 3, 3);
   package WV is new OpenCV.Core.Vectors (Wide, 3);

   package Checked is
      package SP is new
        OpenCV.Core.Generic_Matrix_Vector_Products (Small, SM, SV);
      package WP is new
        OpenCV.Core.Generic_Matrix_Vector_Products (Wide, WM, WV);
   end Checked;

   package Unchecked is
      pragma Suppress (All_Checks);
      package SP is new
        OpenCV.Core.Generic_Matrix_Vector_Products (Small, SM, SV);
      package WP is new
        OpenCV.Core.Generic_Matrix_Vector_Products (Wide, WM, WV);
   end Unchecked;

   procedure Expect_Constraint_Error
     (Attempt : not null access procedure; Message : String)
   is
      Raised : Boolean := False;
   begin
      begin
         Attempt.all;
      exception
         when Constraint_Error =>
            Raised := True;
      end;
      Assert (Raised, Message);
   end Expect_Constraint_Error;

   function Diagonal (A, B, C : Small) return SM.Matrix is
   begin
      return ((A, 0.0, 0.0), (0.0, B, 0.0), (0.0, 0.0, C));
   end Diagonal;

   function Wide_Diagonal (A, B : Wide) return WM.Matrix is
   begin
      return ((A, 0.0, 0.0), (0.0, B, 0.0), (0.0, 0.0, 1.0));
   end Wide_Diagonal;

   procedure Product_Ranges (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);

      generic
         Mode : String;
         with
           function Multiply
             (Left : SM.Matrix; Right : SV.Vector) return SV.Vector;
         with
           function Rotate
             (Rotation : SM.Matrix; Vector : SV.Vector) return SV.Vector;
      procedure Verify;

      procedure Verify is
         C      : constant Small := 0.707_106_781_186_547_5;
         Eighth : constant SM.Matrix :=
           ((C, -C, 0.0), (C, C, 0.0), (0.0, 0.0, 1.0));
         Mixed  : constant SM.Matrix :=
           ((5.0, -5.0, 1.0), (1.0, 0.0, 0.0), (0.0, 0.0, 1.0));
         Result : SV.Vector;

         procedure Above is
         begin
            Result := Multiply (Diagonal (2.0, 1.0, 1.0), (6.0, 0.0, 0.0));
         end Above;

         procedure Below is
         begin
            Result := Multiply (Diagonal (1.0, 1.0, 2.0), (0.0, 0.0, -6.0));
         end Below;

         procedure Turned_Out is
         begin
            Result := Rotate (Eighth, (10.0, 10.0, 0.0));
         end Turned_Out;

         procedure Not_A_Rotation is
         begin
            Result := Rotate (Diagonal (2.0, 1.0, 1.0), (1.0, 0.0, 0.0));
         end Not_A_Rotation;
      begin
         --  A row's intermediate terms may leave the range; its result not.
         Result := Multiply (Mixed, (5.0, 5.0, 1.0));
         Assert
           (Result (0) = 1.0
            and then Result (1) = 5.0
            and then Result (2) = 1.0,
            Mode & " in-range product");
         Result := Multiply (Diagonal (2.0, 2.0, 2.0), (5.0, -5.0, 0.0));
         Assert
           (Result (0) = 10.0 and then Result (1) = -10.0,
            Mode & " results at the bounds");
         Result := Rotate (Eighth, (10.0, 0.0, 0.0));
         Assert
           (abs (Result (1) - 7.071_067_8) <= 1.0E-5,
            Mode & " in-range rotation");
         Expect_Constraint_Error (Above'Access, Mode & " above the range");
         Expect_Constraint_Error (Below'Access, Mode & " below the range");
         Expect_Constraint_Error
           (Turned_Out'Access, Mode & " rotation out of range");
         Assert_Raises_OpenCV_Error
           (Not_A_Rotation'Access, Mode & " not a rotation");
      end Verify;

      procedure With_Checks is new
        Verify ("checked", Checked.SP.Multiply, Checked.SP.Rotate);
      procedure Without_Checks is new
        Verify ("suppressed", Unchecked.SP.Multiply, Unchecked.SP.Rotate);
   begin
      With_Checks;
      Without_Checks;
   end Product_Ranges;

   --  A finite result outside the range is Constraint_Error; a result that is
   --  not finite is OpenCV_Error, whether or not the subtype is constrained.
   procedure Product_Wide_Ranges (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);

      generic
         Mode : String;
         with
           function Multiply
             (Left : WM.Matrix; Right : WV.Vector) return WV.Vector;
      procedure Verify;

      procedure Verify is
         Result : WV.Vector;

         procedure Finite_Outside is
         begin
            Result :=
              Multiply (Wide_Diagonal (1.5, 1.0), (Wide_Bound, 0.0, 0.0));
         end Finite_Outside;

         procedure First_Overflows is
         begin
            Result :=
              Multiply (Wide_Diagonal (4.0, 1.0), (Wide_Bound, 0.0, 0.0));
         end First_Overflows;

         procedure Second_Overflows is
         begin
            Result :=
              Multiply (Wide_Diagonal (1.0, 4.0), (0.0, -Wide_Bound, 0.0));
         end Second_Overflows;
      begin
         Result := Multiply (Wide_Diagonal (1.0, 1.0), (Wide_Bound, 0.0, 0.0));
         Assert (Result (0) = Wide_Bound, Mode & " result at the wide bound");
         Expect_Constraint_Error
           (Finite_Outside'Access, Mode & " finite outside");
         Assert_Raises_OpenCV_Error
           (First_Overflows'Access, Mode & " overflow");
         Assert_Raises_OpenCV_Error
           (Second_Overflows'Access, Mode & " negative overflow");
      end Verify;

      procedure With_Checks is new Verify ("checked", Checked.WP.Multiply);
      procedure Without_Checks is new
        Verify ("suppressed", Unchecked.WP.Multiply);
   begin
      With_Checks;
      Without_Checks;
   end Product_Wide_Ranges;

   --  An operand that is not a value of its subtype is rejected as input.
   procedure Product_Operands (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);

      function Forge is new Ada.Unchecked_Conversion (Real, Small);

      generic
         Mode : String;
         with
           function Multiply
             (Left : SM.Matrix; Right : SV.Vector) return SV.Vector;
         with
           function Rotate
             (Rotation : SM.Matrix; Vector : SV.Vector) return SV.Vector;
      procedure Verify;

      procedure Verify is
         Unit : constant SM.Matrix := Diagonal (1.0, 1.0, 1.0);

         procedure Attempt (Matrix : SM.Matrix; Vector : SV.Vector) is
            Ignored : constant SV.Vector := Multiply (Matrix, Vector);
         begin
            Assert (False, Mode & " returned" & Ignored (0)'Image);
         end Attempt;

         procedure Vector_Outside is
         begin
            Attempt (Unit, (Forge (20.0), 0.0, 0.0));
         end Vector_Outside;

         procedure Matrix_Outside is
         begin
            Attempt (Diagonal (Forge (20.0), 1.0, 1.0), (0.0, 1.0, 0.0));
         end Matrix_Outside;

         procedure Vector_Not_A_Number is
         begin
            Attempt (Unit, (0.0, Forge (Not_A_Number), 0.0));
         end Vector_Not_A_Number;

         procedure Rotated_Outside is
            Ignored : constant SV.Vector :=
              Rotate (Unit, (0.0, 0.0, Forge (-20.0)));
         begin
            Assert (False, Mode & " returned" & Ignored (0)'Image);
         end Rotated_Outside;
      begin
         Assert_Raises_OpenCV_Error
           (Vector_Outside'Access, Mode & " vector operand outside");
         Assert_Raises_OpenCV_Error
           (Matrix_Outside'Access, Mode & " matrix operand outside");
         Assert_Raises_OpenCV_Error
           (Vector_Not_A_Number'Access, Mode & " NaN operand");
         Assert_Raises_OpenCV_Error
           (Rotated_Outside'Access, Mode & " rotated operand outside");
      end Verify;

      procedure With_Checks is new
        Verify ("checked", Checked.SP.Multiply, Checked.SP.Rotate);
      procedure Without_Checks is new
        Verify ("suppressed", Unchecked.SP.Multiply, Unchecked.SP.Rotate);
   begin
      With_Checks;
      Without_Checks;
   end Product_Operands;

   subtype Turn is Real range 0.0 .. 10.0;
   subtype Short_Turn is Real range 0.0 .. 1.0;
   subtype Bounded_Turn is Real range 0.0 .. Wide_Bound;
   subtype Positive_Turn is Real range 0.0 .. Real'Last;

   package Turn_Vectors is new OpenCV.Core.Vectors (Turn, 3);
   package Short_Vectors is new OpenCV.Core.Vectors (Short_Turn, 3);
   package Bounded_Vectors is new OpenCV.Core.Vectors (Bounded_Turn, 3);
   package Positive_Vectors is new OpenCV.Core.Vectors (Positive_Turn, 3);

   package Checked_Angles is
      package Turns is new Checked_Q.Angles (Turn, Turn_Vectors, 1.0);
      package Short is new Checked_Q.Angles (Short_Turn, Short_Vectors, 1.0);
      package Large is new
        Checked_Q.Angles (Bounded_Turn, Bounded_Vectors, Wide_Bound);
      package Endless is new
        Checked_Q.Angles (Positive_Turn, Positive_Vectors, Real'Last);
   end Checked_Angles;

   package Unchecked_Angles is
      pragma Suppress (All_Checks);
      package Turns is new Unchecked_Q.Angles (Turn, Turn_Vectors, 1.0);
      package Short is new Unchecked_Q.Angles (Short_Turn, Short_Vectors, 1.0);
      package Large is new
        Unchecked_Q.Angles (Bounded_Turn, Bounded_Vectors, Wide_Bound);
      package Endless is new
        Unchecked_Q.Angles (Positive_Turn, Positive_Vectors, Real'Last);
   end Unchecked_Angles;

   procedure Rotation_Vector_Ranges (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);

      --  Rotation vectors (0, 0, pi/2), (0, 0, -pi/2) and (0, 0, pi).
      C : constant Real := 0.707_106_781_186_547_5;

      generic
         Mode : String;
         with package Q is new OpenCV.Core.Generic_Quaternions (Real, M3, V3);
         with function Turns (Value : Q.Quaternion) return Turn_Vectors.Vector;
         with
           function Short (Value : Q.Quaternion) return Short_Vectors.Vector;
         with
           function Large (Value : Q.Quaternion) return Bounded_Vectors.Vector;
         with
           function Endless
             (Value : Q.Quaternion) return Positive_Vectors.Vector;
      procedure Verify;

      procedure Verify is
         Left   : constant Q.Quaternion := (C, 0.0, 0.0, C);
         Right  : constant Q.Quaternion := (C, 0.0, 0.0, -C);
         Half   : constant Q.Quaternion := (0.0, 0.0, 0.0, 1.0);
         Result : Turn_Vectors.Vector;

         procedure Below is
         begin
            Result := Turns (Right);
         end Below;

         procedure Above is
            Ignored : constant Short_Vectors.Vector := Short (Left);
         begin
            Assert (False, Mode & " returned" & Ignored (2)'Image);
         end Above;

         procedure Scaled_Outside is
            Ignored : constant Bounded_Vectors.Vector := Large (Left);
         begin
            Assert (False, Mode & " returned" & Ignored (2)'Image);
         end Scaled_Outside;

         procedure Overflows is
            Ignored : constant Positive_Vectors.Vector := Endless (Half);
         begin
            Assert (False, Mode & " returned" & Ignored (2)'Image);
         end Overflows;
      begin
         Result := Turns (Left);
         Assert (abs (Result (2) - 1.570_796_3) <= 1.0E-6, Mode & " in range");
         Expect_Constraint_Error (Below'Access, Mode & " below");
         Expect_Constraint_Error (Above'Access, Mode & " above");
         Expect_Constraint_Error (Scaled_Outside'Access, Mode & " scaled");
         Assert_Raises_OpenCV_Error (Overflows'Access, Mode & " overflow");
      end Verify;

      procedure With_Checks is new
        Verify
          ("checked",
           Checked_Q,
           Checked_Angles.Turns.To_Rotation_Vector,
           Checked_Angles.Short.To_Rotation_Vector,
           Checked_Angles.Large.To_Rotation_Vector,
           Checked_Angles.Endless.To_Rotation_Vector);
      procedure Without_Checks is new
        Verify
          ("suppressed",
           Unchecked_Q,
           Unchecked_Angles.Turns.To_Rotation_Vector,
           Unchecked_Angles.Short.To_Rotation_Vector,
           Unchecked_Angles.Large.To_Rotation_Vector,
           Unchecked_Angles.Endless.To_Rotation_Vector);
   begin
      if not Checked_Q.Is_Available then
         return;
      end if;
      With_Checks;
      Without_Checks;
   end Rotation_Vector_Ranges;

   --  Native results that are not finite, native failures and non-finite
   --  inputs are all OpenCV_Error.
   procedure Normalize_And_Invert (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);

      generic
         Mode : String;
         with package Q is new OpenCV.Core.Generic_Quaternions (Real, M3, V3);
      procedure Verify;

      procedure Verify is
         use type Q.Quaternion;
         Result : Q.Quaternion;

         procedure Inverse_Overflows is
         begin
            Result := Q.Inverse ((Tiny, 0.0, 0.0, 0.0));
         end Inverse_Overflows;

         procedure Inverse_Of_Zero is
         begin
            Result := Q.Inverse ((0.0, 0.0, 0.0, 0.0));
         end Inverse_Of_Zero;

         procedure Normalize_Zero is
         begin
            Result := Q.Normalize ((0.0, 0.0, 0.0, 0.0));
         end Normalize_Zero;

         procedure Normalize_Not_A_Number is
         begin
            Result := Q.Normalize ((Not_A_Number, 0.0, 0.0, 0.0));
         end Normalize_Not_A_Number;
      begin
         Result := Q.Normalize ((0.0, 0.0, 0.0, 2.0));
         Assert (Result = (0.0, 0.0, 0.0, 1.0), Mode & " normalize");
         Result := Q.Inverse ((2.0, 0.0, 0.0, 0.0));
         Assert (Result = (0.5, 0.0, 0.0, 0.0), Mode & " inverse");
         Assert_Raises_OpenCV_Error
           (Inverse_Overflows'Access, Mode & " inverse overflow");
         Assert_Raises_OpenCV_Error
           (Inverse_Of_Zero'Access, Mode & " inverse of zero");
         Assert_Raises_OpenCV_Error
           (Normalize_Zero'Access, Mode & " normalize zero");
         Assert_Raises_OpenCV_Error
           (Normalize_Not_A_Number'Access, Mode & " normalize NaN");
      end Verify;

      procedure With_Checks is new Verify ("checked", Checked_Q);
      procedure Without_Checks is new Verify ("suppressed", Unchecked_Q);
   begin
      if not Checked_Q.Is_Available then
         return;
      end if;
      With_Checks;
      Without_Checks;
   end Normalize_And_Invert;

end Generic_Range_Checks;
