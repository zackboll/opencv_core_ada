--  Minimal reproduction of the two "Generic rotation" errors seen with
--  -gnatp. It uses only quaternion R2 units, so it builds on b232fc7.
--  The operands are those of Generic_Rotation_Contract_Tests.
with Ada.Exceptions; use Ada.Exceptions;
with Ada.Text_IO;    use Ada.Text_IO;
with Interfaces;
with OpenCV;         use OpenCV;
with OpenCV.Core.Fixed_Matrices;
with OpenCV.Core.Generic_Matrix_Vector_Products;
with OpenCV.Core.Generic_Quaternions;
with OpenCV.Core.Vectors;

procedure Range_Suppressed_Repro is
   pragma Suppress (Validity_Check);
   use type Interfaces.IEEE_Float_32;

   type Bounded is digits 6 range -10.0 .. 10.0;
   package BM is new OpenCV.Core.Fixed_Matrices (Bounded, 3, 3);
   package BV is new OpenCV.Core.Vectors (Bounded, 3);
   package BP is new
     OpenCV.Core.Generic_Matrix_Vector_Products (Bounded, BM, BV);

   package M32 is new OpenCV.Core.Fixed_Matrices (Float32_Value, 3, 3);
   package V32 is new OpenCV.Core.Vectors (Float32_Value, 3);
   package Q32 is new
     OpenCV.Core.Generic_Quaternions (Float32_Value, M32, V32);

   subtype Unsigned_Angle is Float32_Value range 0.0 .. 10.0;
   package Triples is new OpenCV.Core.Vectors (Unsigned_Angle, 3);
   package Unsigned_Turns is new Q32.Angles (Unsigned_Angle, Triples, 1.0);
begin
   begin
      declare
         Twice  : constant BM.Matrix := (others => (others => 2.0));
         Result : constant BV.Vector := BP.Multiply (Twice, (others => 5.0));
      begin
         Put_Line ("product: returned" & Result (0)'Image);
      end;
   exception
      when Error : others =>
         Put_Line
           ("product: " & Exception_Name (Error) & ": "
            & Exception_Message (Error));
   end;

   begin
      declare
         Result : constant Triples.Vector :=
           Unsigned_Turns.To_Rotation_Vector
             ((0.707_106_8, 0.0, 0.0, -0.707_106_8));
      begin
         Put_Line ("angle: returned" & Result (2)'Image);
      end;
   exception
      when Error : others =>
         Put_Line
           ("angle: " & Exception_Name (Error) & ": "
            & Exception_Message (Error));
   end;
end Range_Suppressed_Repro;
