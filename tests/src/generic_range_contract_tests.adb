with Ada.Unchecked_Conversion;
with AUnit.Assertions;    use AUnit.Assertions;
with AUnit.Test_Caller;
with Generic_Range_Checks;
with Interfaces;
with Mat_Test_Support;    use Mat_Test_Support;
with OpenCV;              use OpenCV;
with OpenCV.Core.Fixed_Matrices;
with OpenCV.Core.Generic_Matrix_Vector_Products;
with OpenCV.Core.Generic_Quaternions;
with OpenCV.Core.Vectors;
with Rotation_Test_Units; use Rotation_Test_Units;

package body Generic_Range_Contract_Tests is

   --  NaN is passed to the public API deliberately.
   pragma Suppress (Validity_Check);

   package Caller is new AUnit.Test_Caller (Mat_Test_Fixture);
   Result : aliased AUnit.Test_Suites.Test_Suite;

   function From_Bits_32 is new
     Ada.Unchecked_Conversion (Interfaces.Unsigned_32, Float32_Value);
   function From_Bits_64 is new
     Ada.Unchecked_Conversion (Interfaces.Unsigned_64, Float64_Value);

   package M32 is new OpenCV.Core.Fixed_Matrices (Float32_Value, 3, 3);
   package V32 is new OpenCV.Core.Vectors (Float32_Value, 3);
   package Q32 is new
     OpenCV.Core.Generic_Quaternions (Float32_Value, M32, V32);

   package M64 is new OpenCV.Core.Fixed_Matrices (Float64_Value, 3, 3);
   package V64 is new OpenCV.Core.Vectors (Float64_Value, 3);
   package Q64 is new
     OpenCV.Core.Generic_Quaternions (Float64_Value, M64, V64);

   package DCM is new OpenCV.Core.Fixed_Matrices (Single, 3, 3);
   package Axes is new OpenCV.Core.Vectors (Single, 3);
   package Positions is new OpenCV.Core.Vectors (Single_Length, 3);
   subtype Unsigned_Turn is Single_Angle range 0.0 .. 10.0;
   package Triples is new OpenCV.Core.Vectors (Unsigned_Turn, 3);

   package Unchecked is
      pragma Suppress (All_Checks);
      package Q32 is new
        OpenCV.Core.Generic_Quaternions (Float32_Value, M32, V32);
      package Q64 is new
        OpenCV.Core.Generic_Quaternions (Float64_Value, M64, V64);
      package Attitude is new
        OpenCV.Core.Generic_Quaternions (Single, DCM, Axes);
      package Products is new
        OpenCV.Core.Generic_Matrix_Vector_Products (Single, DCM, Positions);
      package Turns is new
        Attitude.Angles (Unsigned_Turn, Triples, Single_Radian);
      package Turn_Positions is new Attitude.Rotations (Positions);
   end Unchecked;

   --  A subnormal Tiny is deliberate.
   pragma Warnings (Off, "gradual underflow*");

   package Checks_32 is new
     Generic_Range_Checks
       (Real         => Float32_Value,
        Wide_Bound   => 1.0E38,
        Tiny         => 1.0E-39,
        Not_A_Number => From_Bits_32 (16#7FC0_0000#),
        M3           => M32,
        V3           => V32,
        Checked_Q    => Q32,
        Unchecked_Q  => Unchecked.Q32);

   package Checks_64 is new
     Generic_Range_Checks
       (Real         => Float64_Value,
        Wide_Bound   => 1.0E308,
        Tiny         => 1.0E-310,
        Not_A_Number => From_Bits_64 (16#7FF8_0000_0000_0000#),
        M3           => M64,
        V3           => V64,
        Checked_Q    => Q64,
        Unchecked_Q  => Unchecked.Q64);

   pragma Warnings (On, "gradual underflow*");

   --  Dimensioned vectors and a constrained dimensioned angle subtype keep
   --  their types, and their contracts, without checks.
   procedure Dimensioned_Contracts (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);

      package Attitude renames Unchecked.Attitude;

      function From_Bits is new
        Ada.Unchecked_Conversion (Interfaces.Unsigned_32, Single);

      None      : constant Single_Length := 0.0 * Single_Meter;
      Unit      : constant DCM.Matrix :=
        ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0));
      Scale     : constant DCM.Matrix :=
        ((4.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0));
      C         : constant Single := 0.707_106_8;
      Left      : constant Attitude.Quaternion := (C, 0.0, 0.0, C);
      Right     : constant Attitude.Quaternion := (C, 0.0, 0.0, -C);
      Start     : constant Positions.Vector := (Single_Meter, None, None);
      Undefined : constant Single := From_Bits (16#7FC0_0000#);
      Moved     : Positions.Vector;
      Angles    : Triples.Vector;

      procedure Overflows is
      begin
         Moved :=
           Unchecked.Products.Multiply
             (Scale, (3.0E38 * Single_Meter, None, None));
      end Overflows;

      procedure Not_A_Number is
      begin
         Moved :=
           Unchecked.Products.Multiply
             (Unit, (Undefined * Single_Meter, None, None));
      end Not_A_Number;
   begin
      Moved := Unchecked.Products.Multiply (Scale, Start);
      Assert (Moved (0) = 4.0 * Single_Meter, "dimensioned product");
      Assert_Raises_OpenCV_Error (Overflows'Access, "dimensioned overflow");
      Assert_Raises_OpenCV_Error (Not_A_Number'Access, "dimensioned NaN");
      if not Attitude.Is_Available then
         return;
      end if;
      Moved := Unchecked.Turn_Positions.Rotate (Left, Start);
      Assert
        (abs (Moved (1) - Single_Meter) <= 1.0E-6 * Single_Meter,
         "dimensioned rotation");
      Angles := Unchecked.Turns.To_Rotation_Vector (Left);
      Assert
        (abs (Angles (2) - 1.570_796_3 * Single_Radian)
         <= 1.0E-6 * Single_Radian,
         "dimensioned angle in range");
      declare
         Raised : Boolean := False;
      begin
         begin
            Angles := Unchecked.Turns.To_Rotation_Vector (Right);
         exception
            when Constraint_Error =>
               Raised := True;
         end;
         Assert (Raised, "dimensioned angle range not applied");
      end;
   end Dimensioned_Contracts;

   function Suite return AUnit.Test_Suites.Access_Test_Suite is
      procedure Add (Name : String; Method : Caller.Test_Method) is
      begin
         Result.Add_Test (Caller.Create ("Generic range: " & Name, Method));
      end Add;
   begin
      Add ("f32 product ranges", Checks_32.Product_Ranges'Access);
      Add ("f64 product ranges", Checks_64.Product_Ranges'Access);
      Add ("f32 product wide ranges", Checks_32.Product_Wide_Ranges'Access);
      Add ("f64 product wide ranges", Checks_64.Product_Wide_Ranges'Access);
      Add ("f32 product operands", Checks_32.Product_Operands'Access);
      Add ("f64 product operands", Checks_64.Product_Operands'Access);
      Add
        ("f32 rotation vector ranges",
         Checks_32.Rotation_Vector_Ranges'Access);
      Add
        ("f64 rotation vector ranges",
         Checks_64.Rotation_Vector_Ranges'Access);
      Add ("f32 normalize and invert", Checks_32.Normalize_And_Invert'Access);
      Add ("f64 normalize and invert", Checks_64.Normalize_And_Invert'Access);
      Add ("dimensioned contracts", Dimensioned_Contracts'Access);
      return Result'Access;
   end Suite;

end Generic_Range_Contract_Tests;
