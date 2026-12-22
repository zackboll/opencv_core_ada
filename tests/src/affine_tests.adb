with Ada.Unchecked_Conversion;
with AUnit.Test_Caller;
with Affine_Tests.Checks;
with Interfaces;
with Mat_Test_Support;              use Mat_Test_Support;
with OpenCV;                        use OpenCV;
with OpenCV.Core;
with OpenCV.Core.Affine_Transforms; use OpenCV.Core.Affine_Transforms;
with OpenCV.Core.Float32_Matx3x3;
with OpenCV.Core.Float32_Matx4x4;
with OpenCV.Core.Float32_Vec3;
with OpenCV.Core.Float64_Matx3x3;
with OpenCV.Core.Float64_Matx4x4;
with OpenCV.Core.Float64_Vec3;
with OpenCV.Core.Quaternions;       use OpenCV.Core.Quaternions;

package body Affine_Tests is

   package Caller is new AUnit.Test_Caller (Mat_Test_Fixture);
   Result : aliased AUnit.Test_Suites.Test_Suite;

   function From_Bits_32 is new
     Ada.Unchecked_Conversion (Interfaces.Unsigned_32, Float32_Value);
   function From_Bits_64 is new
     Ada.Unchecked_Conversion (Interfaces.Unsigned_64, Float64_Value);

   --  The public Same_Rotation has a defaulted tolerance, so it does not
   --  match the two-parameter generic formal directly.
   function Equivalent (Left, Right : Float32_Quaternion) return Boolean
   is (Same_Rotation (Left, Right));
   function Equivalent (Left, Right : Float64_Quaternion) return Boolean
   is (Same_Rotation (Left, Right));

   package Single is new
     Affine_Tests.Checks
       (Real                 => Float32_Value,
        Affine               => Float32_Affine3,
        Quaternion           => Float32_Quaternion,
        V                    => OpenCV.Core.Float32_Vec3,
        M3                   => OpenCV.Core.Float32_Matx3x3,
        M4                   => OpenCV.Core.Float32_Matx4x4,
        Tolerance            => 1.0E-5,
        Singular_Tolerance   => Float32_Singular_Tolerance,
        Rigid_Tolerance      => Float32_Rigid_Tolerance,
        NaN                  => From_Bits_32 (16#7FC0_0000#),
        Infinity             => From_Bits_32 (16#7F80_0000#),
        Big                  => 3.0E+38,
        Huge_Quaternion      => (1.0E+30, 0.0, 0.0, 1.0E+30),
        Excessive_Quaternion => (3.0E+38, 3.0E+38, 3.0E+38, 3.0E+38),
        Same_Rotation        => Equivalent,
        Quaternion_Rotate    => Rotate);

   package Double is new
     Affine_Tests.Checks
       (Real                 => Float64_Value,
        Affine               => Float64_Affine3,
        Quaternion           => Float64_Quaternion,
        V                    => OpenCV.Core.Float64_Vec3,
        M3                   => OpenCV.Core.Float64_Matx3x3,
        M4                   => OpenCV.Core.Float64_Matx4x4,
        Tolerance            => 1.0E-10,
        Singular_Tolerance   => Float64_Singular_Tolerance,
        Rigid_Tolerance      => Float64_Rigid_Tolerance,
        NaN                  => From_Bits_64 (16#7FF8_0000_0000_0000#),
        Infinity             => From_Bits_64 (16#7FF0_0000_0000_0000#),
        Big                  => 1.0E+308,
        Huge_Quaternion      => (1.0E+200, 0.0, 0.0, 1.0E+200),
        Excessive_Quaternion => (1.0E+308, 1.0E+308, 1.0E+308, 1.0E+308),
        Same_Rotation        => Equivalent,
        Quaternion_Rotate    => Rotate);

   --  Each registered case runs the Float32 and then the Float64 checks.

   procedure Identity_And_Defaults (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
   begin
      Single.Identity_And_Defaults;
      Double.Identity_And_Defaults;
   end Identity_And_Defaults;

   procedure Matrix_Layout (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
   begin
      Single.Matrix_Layout_And_Extraction;
      Double.Matrix_Layout_And_Extraction;
   end Matrix_Layout;

   procedure Pure_Translation (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
   begin
      Single.Pure_Translation;
      Double.Pure_Translation;
   end Pure_Translation;

   procedure Pure_Rotation (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
   begin
      Single.Pure_Rotation;
      Double.Pure_Rotation;
   end Pure_Rotation;

   procedure Combined (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
   begin
      Single.Combined_And_Operations;
      Double.Combined_And_Operations;
   end Combined;

   procedure Composition_Order (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
   begin
      Single.Composition_Order;
      Double.Composition_Order;
   end Composition_Order;

   procedure Inverse_Round_Trips (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
   begin
      Single.Inverse_Round_Trips;
      Double.Inverse_Round_Trips;
   end Inverse_Round_Trips;

   procedure Scaling_And_Shear (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
   begin
      Single.Scaling_And_Shear;
      Double.Scaling_And_Shear;
   end Scaling_And_Shear;

   procedure Singular_Transforms (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
   begin
      Single.Singular_Transforms;
      Double.Singular_Transforms;
   end Singular_Transforms;

   procedure Near_Singular (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
   begin
      Single.Near_Singular;
      Double.Near_Singular;
   end Near_Singular;

   procedure Quaternion_Consistency (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
   begin
      Single.Quaternion_Consistency (Is_Available);
      Double.Quaternion_Consistency (Is_Available);
   end Quaternion_Consistency;

   procedure Non_Finite (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
   begin
      Single.Non_Finite_And_Invalid;
      Double.Non_Finite_And_Invalid;
   end Non_Finite;

   function Suite return AUnit.Test_Suites.Access_Test_Suite is
   begin
      Result.Add_Test
        (Caller.Create
           ("Affine identity and default values",
            Identity_And_Defaults'Access));
      Result.Add_Test
        (Caller.Create
           ("Affine matrix layout and extraction", Matrix_Layout'Access));
      Result.Add_Test
        (Caller.Create ("Affine pure translation", Pure_Translation'Access));
      Result.Add_Test
        (Caller.Create ("Affine pure rotation", Pure_Rotation'Access));
      Result.Add_Test
        (Caller.Create
           ("Affine combined transforms and operations", Combined'Access));
      Result.Add_Test
        (Caller.Create
           ("Affine noncommuting composition order",
            Composition_Order'Access));
      Result.Add_Test
        (Caller.Create
           ("Affine inverse round trips", Inverse_Round_Trips'Access));
      Result.Add_Test
        (Caller.Create
           ("Affine nonuniform scale, shear and reflection",
            Scaling_And_Shear'Access));
      Result.Add_Test
        (Caller.Create
           ("Affine singular transforms", Singular_Transforms'Access));
      Result.Add_Test
        (Caller.Create
           ("Affine near-singular numerical behavior", Near_Singular'Access));
      Result.Add_Test
        (Caller.Create
           ("Affine quaternion consistency or unavailability",
            Quaternion_Consistency'Access));
      Result.Add_Test
        (Caller.Create
           ("Affine non-finite and invalid inputs", Non_Finite'Access));
      return Result'Access;
   end Suite;

end Affine_Tests;
