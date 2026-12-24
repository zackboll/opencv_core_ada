--  CORE-QUAT-001-R2 worked example: one attitude, expressed as a direction
--  cosine matrix and as a quaternion, applied to positions and velocities of
--  two dimension systems. It is built with -gnateF to show that overflow is
--  still reported as OpenCV_Error.
with Ada.Numerics;
with Ada.Text_IO;
with Example_Units;
with OpenCV;
with OpenCV.Core.Fixed_Matrices;
with OpenCV.Core.Generic_Matrix_Vector_Products;
with OpenCV.Core.Generic_Quaternions;
with OpenCV.Core.Vectors;
with System.Dim.Generic_Mks;

procedure Dimensional_Example is

   procedure Check (Condition : Boolean; What : String) is
   begin
      if not Condition then
         raise Program_Error with What;
      end if;
   end Check;

   --  A caller-defined system in which plane angle is a base dimension.
   procedure Custom_System is
      use Example_Units;

      package DCM is new OpenCV.Core.Fixed_Matrices (Real, 3, 3);
      package Axes is new OpenCV.Core.Vectors (Real, 3);
      package Positions is new OpenCV.Core.Vectors (Length, 3);
      package Triples is new OpenCV.Core.Vectors (Angle, 3);

      package Attitude is new
        OpenCV.Core.Generic_Quaternions (Real, DCM, Axes);
      package Turns is new Attitude.Angles (Angle, Triples, Radian);
      package Turn_Positions is new Attitude.Rotations (Positions);
      package Position_Products is new
        OpenCV.Core.Generic_Matrix_Vector_Products (Real, DCM, Positions);
      use Position_Products;

      Quarter : constant Angle := Real (Ada.Numerics.Pi / 2.0) * Radian;
      Start   : constant Positions.Vector :=
        (2.0 * Meter, 0.0 * Meter, 0.0 * Meter);
   begin
      if not Attitude.Is_Available then
         return;
      end if;
      declare
         Q : constant Attitude.Quaternion :=
           Turns.From_Axis_Angle ((0.0, 0.0, 1.0), (Value => Quarter));
         R : constant DCM.Matrix := Attitude.To_Rotation_Matrix (Q);
         --  Both results have the caller's Positions.Vector type.
         A : constant Positions.Vector := R * Start;
         B : constant Positions.Vector := Turn_Positions.Rotate (Q, Start);
      begin
         for I in Positions.Component_Index loop
            Check (A (I) = B (I), "matrix and quaternion differ");
         end loop;
         Check (abs (Float (A (1)) - 2.0) <= 1.0E-6, "custom position");
         Check
           (Attitude.Same_Rotation (Attitude.From_Rotation_Matrix (R), Q),
            "matrix round trip");
      end;
   end Custom_System;

   --  GNAT's MKS system at the precision of cv::Quatd. An angle is
   --  dimensionless here, so the angle record is what rejects a length.
   procedure Mks_System is
      package MKS is new System.Dim.Generic_Mks (Long_Float);
      use MKS;

      package DCM is new OpenCV.Core.Fixed_Matrices (Mks_Type, 3, 3);
      package Axes is new OpenCV.Core.Vectors (Mks_Type, 3);
      package Velocities is new OpenCV.Core.Vectors (Speed, 3);

      package Attitude is new
        OpenCV.Core.Generic_Quaternions (Mks_Type, DCM, Axes);
      package Turns is new Attitude.Angles (Angle, Axes, rad);
      package Turn_Velocities is new Attitude.Rotations (Velocities);
      use type Attitude.Quaternion;

      Start : constant Velocities.Vector :=
        (3.0 * m / s, 0.0 * m / s, 0.0 * m / s);
      Turn  : constant Angle := Mks_Type (Ada.Numerics.Pi / 2.0) * rad;
   begin
      if not Attitude.Is_Available then
         return;
      end if;
      declare
         Half_Way : constant Attitude.Quaternion :=
           Attitude.Slerp
             (Attitude.Identity,
              Turns.From_Axis_Angle ((0.0, 0.0, 1.0), (Value => Turn)),
              0.5);
         Twice    : constant Velocities.Vector :=
           Turn_Velocities.Rotate (Half_Way * Half_Way, Start);
      begin
         Check
           (abs (Long_Float (Twice (1)) - 3.0) <= 1.0E-12, "MKS velocity");
      end;
   end Mks_System;

   --  The pure matrix product needs no native quaternions.
   procedure Overflow_Is_Reported is
      use type OpenCV.Float32_Value;
      package DCM is new
        OpenCV.Core.Fixed_Matrices (OpenCV.Float32_Value, 3, 3);
      package Axes is new OpenCV.Core.Vectors (OpenCV.Float32_Value, 3);
      package Products is new
        OpenCV.Core.Generic_Matrix_Vector_Products
          (OpenCV.Float32_Value, DCM, Axes);
      Twice : constant DCM.Matrix := (others => (others => 2.0));
      Huge  : constant Axes.Vector :=
        (others => OpenCV.Float32_Value'Last);
      package Attitude is new
        OpenCV.Core.Generic_Quaternions (OpenCV.Float32_Value, DCM, Axes);
      Result : Axes.Vector;
   begin
      begin
         Result := Products.Multiply (Twice, Huge);
         Check (Result (0) = 0.0, "overflow not reported");
      exception
         when OpenCV.OpenCV_Error =>
            null;
      end;
      --  An overflowing native sum is reported the same way.
      declare
         Big : constant Attitude.Quaternion :=
           (others => OpenCV.Float32_Value'Last);
         Sum : Attitude.Quaternion;
         use type Attitude.Quaternion;
      begin
         Sum := Big + Big;
         Check (Sum.W = 0.0, "native overflow not reported");
      exception
         when OpenCV.OpenCV_Error =>
            null;
      end;
   end Overflow_Is_Reported;

begin
   Custom_System;
   Mks_System;
   Overflow_Is_Reported;
   Ada.Text_IO.Put_Line ("DIMENSIONAL_EXAMPLE PASS");
end Dimensional_Example;
