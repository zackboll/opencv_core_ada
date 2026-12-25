--  CORE-AFFINE-001-R3 executable example: affine transformations over an
--  application-defined dimension system and over System.Dim.Generic_Mks.
--
--  A sensor is mounted 1 m ahead of a robot base and turned 90 degrees about
--  the base Z axis, with the base at (10, 0, 0) m in the world. Positions are
--  translated; velocities, accelerations, angular velocities and directions
--  are only rotated. The transformation is static: if the base moved, the
--  application would have to add the velocity of the base and the transport
--  and Coriolis terms itself.

with Ada.Numerics;
with Ada.Text_IO;
with Example_Units;
with OpenCV;
with OpenCV.Core.Fixed_Matrices;
with OpenCV.Core.Generic_Affine_Transforms;
with OpenCV.Core.Generic_Matrix_Vector_Products;
with OpenCV.Core.Generic_Quaternions;
with OpenCV.Core.Vectors;
with System.Dim.Generic_Mks;

procedure Dimensional_Affine_Example is

   procedure Check (Condition : Boolean; Message : String) is
   begin
      if not Condition then
         raise Program_Error with Message;
      end if;
   end Check;

   procedure Sensor_Mount is
      use Example_Units;

      package DCM is new OpenCV.Core.Fixed_Matrices (Real, 3, 3);
      package Matrix_4 is new OpenCV.Core.Fixed_Matrices (Real, 4, 4);
      package Axes is new OpenCV.Core.Vectors (Real, 3);
      package Positions is new OpenCV.Core.Vectors (Length, 3);
      package Velocities is new OpenCV.Core.Vectors (Speed, 3);
      package Accelerations is new OpenCV.Core.Vectors (Acceleration, 3);
      package Rates is new OpenCV.Core.Vectors (Angular_Velocity, 3);
      package Angle_Triples is new OpenCV.Core.Vectors (Angle, 3);

      package Attitude is new
        OpenCV.Core.Generic_Quaternions (Real, DCM, Axes);
      package Turns is new Attitude.Angles (Angle, Angle_Triples, Radian);

      package Position_Products is new
        OpenCV.Core.Generic_Matrix_Vector_Products (Real, DCM, Positions);
      package Velocity_Products is new
        OpenCV.Core.Generic_Matrix_Vector_Products (Real, DCM, Velocities);
      package Acceleration_Products is new
        OpenCV.Core.Generic_Matrix_Vector_Products (Real, DCM, Accelerations);
      package Rate_Products is new
        OpenCV.Core.Generic_Matrix_Vector_Products (Real, DCM, Rates);

      package Poses is new
        OpenCV.Core.Generic_Affine_Transforms
          (Real,
           DCM,
           Axes,
           Attitude,
           Positions,
           Position_Products);
      package Pose_Velocities is new
        Poses.Free_Vectors (Velocities, Velocity_Products);
      package Pose_Accelerations is new
        Poses.Free_Vectors (Accelerations, Acceleration_Products);
      package Pose_Rates is new Poses.Free_Vectors (Rates, Rate_Products);

      --  Homogeneous matrices with the translation in millimetres.
      package In_Millimetres is new
        Poses.Homogeneous (Matrix_4, (others => 1.0E-3 * Meter));

      use type Poses.Transform;

      Quarter_DCM : constant DCM.Matrix :=
        ((0.0, -1.0, 0.0), (1.0, 0.0, 0.0), (0.0, 0.0, 1.0));
      Level       : constant DCM.Matrix :=
        ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0));

      World_From_Base   : constant Poses.Transform :=
        Poses.From_Rotation_Matrix
          (Level, (10.0 * Meter, 0.0 * Meter, 0.0 * Meter));
      Base_From_Sensor  : constant Poses.Transform :=
        Poses.From_Rotation_Matrix
          (Quarter_DCM, (1.0 * Meter, 0.0 * Meter, 0.0 * Meter));
      World_From_Sensor : constant Poses.Transform :=
        World_From_Base * Base_From_Sensor;

      Seen : constant Positions.Vector :=
        Poses.Transform_Point
          (World_From_Sensor, (2.0 * Meter, 0.0 * Meter, 0.0 * Meter));
      Back : constant Positions.Vector :=
        Poses.Transform_Point (Poses.Inverse (World_From_Sensor), Seen);

      Velocity : constant Velocities.Vector :=
        Pose_Velocities.Transform_Vector
          (World_From_Sensor,
           (3.0 * Meter_Per_Second,
            0.0 * Meter_Per_Second,
            0.0 * Meter_Per_Second));
      Speeding : constant Accelerations.Vector :=
        Pose_Accelerations.Transform_Vector
          (World_From_Sensor,
           (0.0 * Meter_Per_Second_Square,
            2.0 * Meter_Per_Second_Square,
            0.0 * Meter_Per_Second_Square));
      Rate     : constant Rates.Vector :=
        Pose_Rates.Transform_Vector
          (World_From_Sensor,
           (1.0 * Radian_Per_Second,
            0.0 * Radian_Per_Second,
            0.0 * Radian_Per_Second));
      Heading  : constant Axes.Vector :=
        Poses.Transform_Vector (World_From_Sensor, (1.0, 0.0, 0.0));
      Matrix   : constant Matrix_4.Matrix :=
        In_Millimetres.To_Matrix (World_From_Sensor);
   begin
      Check (abs (Real (Seen (0) / Meter) - 11.0) <= 1.0E-5, "position x");
      Check (abs (Real (Seen (1) / Meter) - 2.0) <= 1.0E-5, "position y");
      Check (abs (Real (Back (0) / Meter) - 2.0) <= 1.0E-5, "round trip");
      Check
        (abs (Real (Velocity (1) / Meter_Per_Second) - 3.0) <= 1.0E-5
         and then abs (Real (Velocity (0) / Meter_Per_Second)) <= 1.0E-5,
         "velocity is rotated, not translated");
      Check
        (abs (Real (Speeding (0) / Meter_Per_Second_Square) + 2.0) <= 1.0E-5,
         "acceleration");
      Check
        (abs (Real (Rate (1) / Radian_Per_Second) - 1.0) <= 1.0E-5,
         "angular velocity");
      Check (abs (Heading (1) - 1.0) <= 1.0E-5, "direction");
      Check (abs (Matrix (0, 3) - 11_000.0) <= 1.0E-2, "millimetres");
      Check
        (abs (Real
                (Poses.Translation (In_Millimetres.From_Matrix (Matrix)) (0)
                 / Meter)
              - 11.0)
         <= 1.0E-5,
         "homogeneous round trip");
      Check
        (Poses.Compose (Base_From_Sensor, World_From_Base) = World_From_Sensor,
         "compose order");

      --  Overflow is reported as OpenCV_Error, also when the application is
      --  built with -gnateF and -gnatVa as this program is.
      declare
         Far    : constant Length := Real'Last * Meter;
         Away   : constant Poses.Transform :=
           Poses.From_Linear (Level, (Far, Far, Far));
         Result : Positions.Vector;
      begin
         Result := Poses.Transform_Point (Away, (Far, Far, Far));
         Check (Result (0) = Far, "overflow not reported");
      exception
         when OpenCV.OpenCV_Error =>
            null;
      end;

      if Attitude.Is_Available then
         declare
            Quarter : constant Angle := Real (Ada.Numerics.Pi / 2.0) * Radian;
            Q       : constant Attitude.Quaternion :=
              Turns.From_Axis_Angle ((0.0, 0.0, 1.0), (Value => Quarter));
            Pose    : constant Poses.Transform :=
              Poses.From_Quaternion (Q, Poses.Translation (Base_From_Sensor));
            R       : constant DCM.Matrix := Poses.Rotation_Matrix (Pose);
         begin
            for Row in DCM.Row_Index loop
               for Column in DCM.Column_Index loop
                  Check
                    (abs (R (Row, Column) - Quarter_DCM (Row, Column))
                     <= 1.0E-6,
                     "quaternion and matrix construction agree");
               end loop;
            end loop;
            Check
              (Attitude.Same_Rotation (Poses.To_Quaternion (Pose), Q),
               "rotation extraction");
         end;
      end if;
   end Sensor_Mount;

   --  GNAT's MKS system at the precision of cv::Affine3d. A general (scaled
   --  and sheared) linear part is not rigid, and can still be inverted.
   procedure Mks_Calibration is
      package MKS is new System.Dim.Generic_Mks (Long_Float);
      use MKS;

      package DCM is new OpenCV.Core.Fixed_Matrices (Mks_Type, 3, 3);
      package Axes is new OpenCV.Core.Vectors (Mks_Type, 3);
      package Positions is new OpenCV.Core.Vectors (Length, 3);
      package Velocities is new OpenCV.Core.Vectors (Speed, 3);
      package Attitude is new
        OpenCV.Core.Generic_Quaternions (Mks_Type, DCM, Axes);
      package Position_Products is new
        OpenCV.Core.Generic_Matrix_Vector_Products (Mks_Type, DCM, Positions);
      package Velocity_Products is new
        OpenCV.Core.Generic_Matrix_Vector_Products (Mks_Type, DCM, Velocities);
      package Maps is new
        OpenCV.Core.Generic_Affine_Transforms
          (Mks_Type,
           DCM,
           Axes,
           Attitude,
           Positions,
           Position_Products);
      package Map_Velocities is new
        Maps.Free_Vectors (Velocities, Velocity_Products);

      Calibration : constant Maps.Transform :=
        Maps.From_Linear
          (((2.0, 0.5, 0.0), (0.0, 4.0, 0.0), (0.0, 0.0, 0.5)),
           (1.0 * m, -2.0 * m, 3.0 * m));
      Point       : constant Positions.Vector := (1.0 * m, 2.0 * m, 4.0 * m);
      Mapped      : constant Positions.Vector :=
        Maps.Transform_Point (Calibration, Point);
      Back        : constant Positions.Vector :=
        Maps.Transform_Point (Maps.Inverse (Calibration), Mapped);
      Rate        : constant Velocities.Vector :=
        Map_Velocities.Transform_Vector
          (Calibration, (1.0 * m / s, 0.0 * m / s, 0.0 * m / s));
   begin
      Check (not Maps.Is_Rigid (Calibration), "general map is not rigid");
      Check (abs (Long_Float (Mapped (0) / m) - 4.0) <= 1.0E-12, "MKS x");
      Check (abs (Long_Float (Mapped (1) / m) - 6.0) <= 1.0E-12, "MKS y");
      Check (abs (Long_Float (Back (2) / m) - 4.0) <= 1.0E-12, "MKS inverse");
      Check
        (abs (Long_Float (Rate (0) / (m / s)) - 2.0) <= 1.0E-12,
         "MKS velocity");
   end Mks_Calibration;

begin
   Sensor_Mount;
   Mks_Calibration;
   Ada.Text_IO.Put_Line ("DIMENSIONAL_AFFINE_EXAMPLE PASS");
end Dimensional_Affine_Example;
