with Ada.Numerics;
with AUnit.Assertions;    use AUnit.Assertions;
with AUnit.Test_Caller;
with Generic_Affine_Checks;
with Interfaces;
with Mat_Test_Support;    use Mat_Test_Support;
with OpenCV;              use OpenCV;
with OpenCV.Core.Affine_Transforms;
with OpenCV.Core.Fixed_Matrices;
with OpenCV.Core.Float32_Matx3x3;
with OpenCV.Core.Float32_Vec3;
with OpenCV.Core.Float64_Matx3x3;
with OpenCV.Core.Float64_Vec3;
with OpenCV.Core.Generic_Affine_Transforms;
with OpenCV.Core.Generic_Matrix_Vector_Products;
with OpenCV.Core.Generic_Quaternions;
with OpenCV.Core.Vectors;
with Rotation_Test_Units; use Rotation_Test_Units;

package body Generic_Affine_Tests is

   package Native renames OpenCV.Core.Affine_Transforms;

   package Caller is new AUnit.Test_Caller (Mat_Test_Fixture);
   Result : aliased AUnit.Test_Suites.Test_Suite;

   function Point_32
     (Value : Native.Float32_Affine3; Point : OpenCV.Core.Float32_Vec3.Vector)
      return OpenCV.Core.Float32_Vec3.Vector
   renames Native.Transform_Point;

   function Inverse_32
     (Value : Native.Float32_Affine3) return Native.Float32_Affine3 is
   begin
      return Native.Inverse (Value);
   end Inverse_32;

   function Inverse_64
     (Value : Native.Float64_Affine3) return Native.Float64_Affine3 is
   begin
      return Native.Inverse (Value);
   end Inverse_64;

   package Single_Checks is new
     Generic_Affine_Checks
       (Label              => "f32",
        Real               => Float32_Value,
        Bits               => Interfaces.Unsigned_32,
        M3                 => OpenCV.Core.Float32_Matx3x3,
        V3                 => OpenCV.Core.Float32_Vec3,
        Quiet_NaN          => 16#7FC0_0000#,
        Signalling_NaN     => 16#7F80_0001#,
        Infinity           => 16#7F80_0000#,
        Negative_Infinity  => 16#FF80_0000#,
        Native_Affine      => Native.Float32_Affine3,
        Native_From_Linear => Native.From_Linear,
        Native_Multiply    => Native."*",
        Native_Inverse     => Inverse_32,
        Native_Point       => Point_32,
        Native_Direction   => Native.Transform_Vector,
        Native_Linear      => Native.Linear_Part,
        Native_Translation => Native.Translation);

   package Double_Checks is new
     Generic_Affine_Checks
       (Label              => "f64",
        Real               => Float64_Value,
        Bits               => Interfaces.Unsigned_64,
        M3                 => OpenCV.Core.Float64_Matx3x3,
        V3                 => OpenCV.Core.Float64_Vec3,
        Quiet_NaN          => 16#7FF8_0000_0000_0000#,
        Signalling_NaN     => 16#7FF0_0000_0000_0001#,
        Infinity           => 16#7FF0_0000_0000_0000#,
        Negative_Infinity  => 16#FFF0_0000_0000_0000#,
        Native_Affine      => Native.Float64_Affine3,
        Native_From_Linear => Native.From_Linear,
        Native_Multiply    => Native."*",
        Native_Inverse     => Inverse_64,
        Native_Point       => Native.Transform_Point,
        Native_Direction   => Native.Transform_Vector,
        Native_Linear      => Native.Linear_Part,
        Native_Translation => Native.Translation);

   --  Purpose: with an application-defined dimension system, positions are
   --  translated, free vectors are only rotated or mapped, every result has
   --  the caller's type, and matrix and quaternion construction agree.
   procedure Custom_Dimensions (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
      package DCM is new OpenCV.Core.Fixed_Matrices (Single, 3, 3);
      package M4 is new OpenCV.Core.Fixed_Matrices (Single, 4, 4);
      package Axes is new OpenCV.Core.Vectors (Single, 3);
      package Positions is new OpenCV.Core.Vectors (Single_Length, 3);
      package Velocities is new OpenCV.Core.Vectors (Single_Speed, 3);
      package Accelerations is new
        OpenCV.Core.Vectors (Single_Acceleration, 3);
      package Rates is new OpenCV.Core.Vectors (Single_Angular_Velocity, 3);
      package Triples is new OpenCV.Core.Vectors (Single_Angle, 3);

      package Attitude is new
        OpenCV.Core.Generic_Quaternions (Single, DCM, Axes);
      package Turns is new
        Attitude.Angles (Single_Angle, Triples, Single_Radian);
      package PP is new
        OpenCV.Core.Generic_Matrix_Vector_Products (Single, DCM, Positions);
      package VP is new
        OpenCV.Core.Generic_Matrix_Vector_Products (Single, DCM, Velocities);
      package AP is new
        OpenCV.Core.Generic_Matrix_Vector_Products
          (Single,
           DCM,
           Accelerations);
      package RP is new
        OpenCV.Core.Generic_Matrix_Vector_Products (Single, DCM, Rates);
      package Poses is new
        OpenCV.Core.Generic_Affine_Transforms
          (Single,
           DCM,
           Axes,
           Attitude,
           Positions,
           PP);
      package Pose_D is new Poses.Free_Vectors (Positions, PP);
      package Pose_V is new Poses.Free_Vectors (Velocities, VP);
      package Pose_A is new Poses.Free_Vectors (Accelerations, AP);
      package Pose_W is new Poses.Free_Vectors (Rates, RP);
      package Metres is new Poses.Homogeneous (M4, (others => Single_Meter));
      package Halves is new
        Poses.Homogeneous (M4, (others => 0.5 * Single_Meter));

      use type Poses.Transform;

      About_Z : constant DCM.Matrix :=
        ((0.0, -1.0, 0.0), (1.0, 0.0, 0.0), (0.0, 0.0, 1.0));
      Origin  : constant Positions.Vector :=
        (10.0 * Single_Meter, 20.0 * Single_Meter, 30.0 * Single_Meter);
      Pose    : constant Poses.Transform :=
        Poses.From_Rotation_Matrix (About_Z, Origin);

      Position     : constant Positions.Vector :=
        Poses.Transform_Point
          (Pose, (1.0 * Single_Meter, 2.0 * Single_Meter, 3.0 * Single_Meter));
      Displacement : constant Positions.Vector :=
        Pose_D.Transform_Vector
          (Pose, (1.0 * Single_Meter, 2.0 * Single_Meter, 3.0 * Single_Meter));
      Velocity     : constant Velocities.Vector :=
        Pose_V.Transform_Vector
          (Pose,
           (1.0 * Single_Meter_Rate,
            2.0 * Single_Meter_Rate,
            3.0 * Single_Meter_Rate));
      Acceleration : constant Accelerations.Vector :=
        Pose_A.Transform_Vector
          (Pose,
           (1.0 * Single_Meter_Acc,
            2.0 * Single_Meter_Acc,
            3.0 * Single_Meter_Acc));
      Rate         : constant Rates.Vector :=
        Pose_W.Transform_Vector
          (Pose,
           (1.0 * Single_Turn_Rate,
            2.0 * Single_Turn_Rate,
            3.0 * Single_Turn_Rate));
      Direction    : constant Axes.Vector :=
        Poses.Transform_Vector (Pose, (1.0, 2.0, 3.0));
      Halved       : constant M4.Matrix := Halves.To_Matrix (Pose);

      procedure Expect (A, B, C : Single; X, Y, Z : Single; What : String) is
      begin
         Assert (A = X and then B = Y and then C = Z, What);
      end Expect;
   begin
      Expect
        (Single (Position (0) / Single_Meter),
         Single (Position (1) / Single_Meter),
         Single (Position (2) / Single_Meter),
         8.0,
         21.0,
         33.0,
         "position is rotated and translated");
      Expect
        (Single (Displacement (0) / Single_Meter),
         Single (Displacement (1) / Single_Meter),
         Single (Displacement (2) / Single_Meter),
         -2.0,
         1.0,
         3.0,
         "displacement is only rotated");
      Expect
        (Single (Velocity (0) / Single_Meter_Rate),
         Single (Velocity (1) / Single_Meter_Rate),
         Single (Velocity (2) / Single_Meter_Rate),
         -2.0,
         1.0,
         3.0,
         "velocity is only rotated");
      Expect
        (Single (Acceleration (0) / Single_Meter_Acc),
         Single (Acceleration (1) / Single_Meter_Acc),
         Single (Acceleration (2) / Single_Meter_Acc),
         -2.0,
         1.0,
         3.0,
         "acceleration is only rotated");
      Expect
        (Single (Rate (0) / Single_Turn_Rate),
         Single (Rate (1) / Single_Turn_Rate),
         Single (Rate (2) / Single_Turn_Rate),
         -2.0,
         1.0,
         3.0,
         "angular velocity is only rotated");
      Expect
        (Direction (0),
         Direction (1),
         Direction (2),
         -2.0,
         1.0,
         3.0,
         "direction is only rotated");
      Assert
        (Halved (0, 3) = 20.0
         and then Halved (1, 3) = 40.0
         and then Halved (2, 3) = 60.0
         and then Halved (0, 1) = -1.0,
         "half metre unit scales only the translation");
      Assert (Metres.From_Matrix (Metres.To_Matrix (Pose)) = Pose, "metres");
      Assert (Halves.From_Matrix (Halved) = Pose, "half metres");
      if Attitude.Is_Available then
         declare
            Quarter : constant Single_Angle :=
              Single (Ada.Numerics.Pi / 2.0) * Single_Radian;
            By_Quat : constant Poses.Transform :=
              Poses.From_Quaternion
                (Turns.From_Axis_Angle ((0.0, 0.0, 1.0), (Value => Quarter)),
                 Origin);
            R       : constant DCM.Matrix := Poses.Linear_Part (By_Quat);
         begin
            for Row in DCM.Row_Index loop
               for Column in DCM.Column_Index loop
                  Assert
                    (abs (R (Row, Column) - About_Z (Row, Column)) <= 1.0E-6,
                     "quaternion and matrix construction agree");
               end loop;
            end loop;
         end;
      end if;
   end Custom_Dimensions;

   --  Purpose: GNAT's MKS system at binary64 and ordinary derived types work
   --  too, including a general map with a dimensioned translation.
   procedure MKS_And_Derived_Types (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
      use Mks_Double;
      package DCM is new OpenCV.Core.Fixed_Matrices (Mks_Type, 3, 3);
      package Axes is new OpenCV.Core.Vectors (Mks_Type, 3);
      package Positions is new OpenCV.Core.Vectors (Length, 3);
      package Velocities is new OpenCV.Core.Vectors (Speed, 3);
      package Attitude is new
        OpenCV.Core.Generic_Quaternions (Mks_Type, DCM, Axes);
      package PP is new
        OpenCV.Core.Generic_Matrix_Vector_Products (Mks_Type, DCM, Positions);
      package VP is new
        OpenCV.Core.Generic_Matrix_Vector_Products (Mks_Type, DCM, Velocities);
      package Maps is new
        OpenCV.Core.Generic_Affine_Transforms
          (Mks_Type,
           DCM,
           Axes,
           Attitude,
           Positions,
           PP);
      package Map_V is new Maps.Free_Vectors (Velocities, VP);

      --  An application without a dimension system keeps quantities apart
      --  by instantiating separate vector packages.
      package P_DCM is new OpenCV.Core.Fixed_Matrices (Plain_Double, 3, 3);
      package P_Axes is new OpenCV.Core.Vectors (Plain_Double, 3);
      package P_Positions is new OpenCV.Core.Vectors (Plain_Double, 3);
      package P_Attitude is new
        OpenCV.Core.Generic_Quaternions (Plain_Double, P_DCM, P_Axes);
      package P_Products is new
        OpenCV.Core.Generic_Matrix_Vector_Products
          (Plain_Double,
           P_DCM,
           P_Positions);
      package P_Maps is new
        OpenCV.Core.Generic_Affine_Transforms
          (Plain_Double,
           P_DCM,
           P_Axes,
           P_Attitude,
           P_Positions,
           P_Products);

      Calibration : constant Maps.Transform :=
        Maps.From_Linear
          (((2.0, 0.5, 0.0), (0.0, 4.0, 0.0), (0.0, 0.0, 0.5)),
           (1.0 * m, -2.0 * m, 3.0 * m));
      Mapped      : constant Positions.Vector :=
        Maps.Transform_Point (Calibration, (1.0 * m, 2.0 * m, 4.0 * m));
      Back        : constant Positions.Vector :=
        Maps.Transform_Point (Maps.Inverse (Calibration), Mapped);
      Rate        : constant Velocities.Vector :=
        Map_V.Transform_Vector
          (Calibration, (1.0 * m / s, 1.0 * m / s, 2.0 * m / s));

      Plain : constant P_Maps.Transform :=
        P_Maps.From_Linear
          (((0.0, -1.0, 0.0), (1.0, 0.0, 0.0), (0.0, 0.0, 1.0)),
           (5.0, 6.0, 7.0));
      Image : constant P_Positions.Vector :=
        P_Maps.Transform_Point (Plain, (1.0, 0.0, 0.0));
   begin
      Assert
        (Mapped (0) = 4.0 * m
         and then Mapped (1) = 6.0 * m
         and then Mapped (2) = 5.0 * m,
         "MKS point");
      Assert
        (abs (Long_Float (Back (0) / m) - 1.0) <= 1.0E-12
         and then abs (Long_Float (Back (1) / m) - 2.0) <= 1.0E-12
         and then abs (Long_Float (Back (2) / m) - 4.0) <= 1.0E-12,
         "MKS inverse round trip");
      Assert
        (Rate (0) = 2.5 * m / s
         and then Rate (1) = 4.0 * m / s
         and then Rate (2) = 1.0 * m / s,
         "MKS velocity");
      Assert (not Maps.Is_Rigid (Calibration), "general map");
      Assert
        (Image (0) = 5.0 and then Image (1) = 7.0 and then Image (2) = 7.0,
         "derived types");
   end MKS_And_Derived_Types;

   function Suite return AUnit.Test_Suites.Access_Test_Suite is
      procedure Add (Name : String; Method : Caller.Test_Method) is
      begin
         Result.Add_Test (Caller.Create ("Generic affine: " & Name, Method));
      end Add;
   begin
      Add ("custom dimensions", Custom_Dimensions'Access);
      Add ("MKS and derived types", MKS_And_Derived_Types'Access);
      Add ("f32 existing parity", Single_Checks.Existing_API_Parity'Access);
      Add ("f64 existing parity", Double_Checks.Existing_API_Parity'Access);
      Add ("f32 compositions", Single_Checks.Compositions_And_Inverses'Access);
      Add ("f64 compositions", Double_Checks.Compositions_And_Inverses'Access);
      Add ("f32 quaternions", Single_Checks.Quaternion_Interoperation'Access);
      Add ("f64 quaternions", Double_Checks.Quaternion_Interoperation'Access);
      Add ("f32 extremes", Single_Checks.Extreme_Magnitudes'Access);
      Add ("f64 extremes", Double_Checks.Extreme_Magnitudes'Access);
      Add ("f32 invalid inputs", Single_Checks.Invalid_Inputs'Access);
      Add ("f64 invalid inputs", Double_Checks.Invalid_Inputs'Access);
      Add ("f32 homogeneous", Single_Checks.Homogeneous_Conversion'Access);
      Add ("f64 homogeneous", Double_Checks.Homogeneous_Conversion'Access);
      Add ("f32 stream round trips", Single_Checks.Stream_Round_Trips'Access);
      Add ("f64 stream round trips", Double_Checks.Stream_Round_Trips'Access);
      Add ("f32 stream rejections", Single_Checks.Stream_Rejections'Access);
      Add ("f64 stream rejections", Double_Checks.Stream_Rejections'Access);
      return Result'Access;
   end Suite;

end Generic_Affine_Tests;
