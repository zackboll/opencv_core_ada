--  CORE-AFFINE-001 executable examples: the worked example from the package
--  specification, a general (scaled and sheared) transformation, and
--  quaternion interoperation where the linked OpenCV provides it.

with Ada.Numerics;
with Ada.Text_IO;
with OpenCV;
with OpenCV.Core;
with OpenCV.Core.Affine_Transforms;
with OpenCV.Core.Float64_Vec3;
with OpenCV.Core.Quaternions;

procedure Affine_Example is
   use OpenCV;
   use OpenCV.Core.Affine_Transforms;
   use type OpenCV.Float64_Value;

   package Vec3 renames OpenCV.Core.Float64_Vec3;
   package Quaternions renames OpenCV.Core.Quaternions;

   procedure Expect
     (Actual : Vec3.Vector; X, Y, Z : Float64_Value; What : String) is
   begin
      if abs (Actual (0) - X) > 1.0E-9
        or else abs (Actual (1) - Y) > 1.0E-9
        or else abs (Actual (2) - Z) > 1.0E-9
      then
         raise Program_Error with What;
      end if;
   end Expect;

   Half_Pi           : constant Float64_Value := Ada.Numerics.Pi / 2.0;
   World_From_Base   : constant Float64_Affine3 :=
     From_Rotation_Vector ((0.0, 0.0, 0.0), (10.0, 0.0, 0.0));
   Base_From_Sensor  : constant Float64_Affine3 :=
     From_Rotation_Vector ((0.0, 0.0, Half_Pi), (1.0, 0.0, 0.0));
   World_From_Sensor : constant Float64_Affine3 :=
     World_From_Base * Base_From_Sensor;
   Seen              : constant Vec3.Vector :=
     Transform_Point (World_From_Sensor, (2.0, 0.0, 0.0));
   Back              : constant Vec3.Vector :=
     Transform_Point (Inverse (World_From_Sensor), Seen);

   --  A calibration-style map: millimetre to metre scale with a small skew.
   Metres_From_Raw : constant Float64_Affine3 :=
     From_Linear
       (((0.001, 0.0001, 0.0), (0.0, 0.001, 0.0), (0.0, 0.0, 0.001)),
        (0.5, 0.0, 0.0));
begin
   Expect (Seen, 11.0, 2.0, 0.0, "sensor point in the world frame");
   Expect (Back, 2.0, 0.0, 0.0, "world point back in the sensor frame");

   if Is_Rigid (Metres_From_Raw) or else not Is_Rigid (World_From_Sensor) then
      raise Program_Error with "rigid classification";
   end if;
   Expect
     (Transform_Point (Metres_From_Raw, (1000.0, 1000.0, 1000.0)),
      1.6,
      1.0,
      1.0,
      "general transformation");

   if Quaternions.Is_Available then
      declare
         Heading : constant Quaternions.Float64_Quaternion :=
           Quaternions.From_Axis_Angle ((0.0, 0.0, 1.0), Half_Pi);
         Pose    : constant Float64_Affine3 :=
           From_Quaternion (Heading, (1.0, 0.0, 0.0));
         Again   : constant Quaternions.Float64_Quaternion :=
           Quaternions.From_Rotation_Matrix (Linear_Part (Pose));
      begin
         Expect
           (Transform_Point (Pose, (2.0, 0.0, 0.0)),
            1.0,
            2.0,
            0.0,
            "quaternion pose");
         if not Quaternions.Same_Rotation (Again, Heading) then
            raise Program_Error with "quaternion round trip";
         end if;
      end;
   end if;

   Ada.Text_IO.Put_Line ("PASS affine example");
end Affine_Example;
