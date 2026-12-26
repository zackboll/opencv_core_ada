with Ada.Text_IO;
with OpenCV; use OpenCV;
with OpenCV.Core.Dual_Quaternions;
with OpenCV.Core.Quaternions;

procedure Dualquat_Example is
   package D renames OpenCV.Core.Dual_Quaternions;
   package Poses renames D.Float64;
   use type Float64_Value;
   Origin : constant D.Vec64.Vector := (others => 0.0);
begin
   if not Poses.Is_Available then
      Ada.Text_IO.Put_Line ("cv::DualQuat unavailable");
      return;
   end if;
   declare
      A         : constant Poses.Rigid_Transform :=
        D.From_Rotation_Translation
          (OpenCV.Core.Quaternions.Float64_Identity, (2.0, 0.0, 0.0));
      Mid       : constant Poses.Rigid_Transform :=
        Poses.Sclerp (Poses.Identity, A, 0.5);
      Position  : constant D.Vec64.Vector :=
        Poses.Transform_Point (Mid, Origin);
      Direction : constant D.Vec64.Vector :=
        Poses.Transform_Vector (Mid, Origin);
   begin
      if abs (Position (0) - 1.0) > 1.0E-12 or else Direction (0) /= 0.0 then
         raise Program_Error with "rigid transformation example failed";
      end if;
      Ada.Text_IO.Put_Line ("DUALQUAT_EXAMPLE_PASS");
   end;
end Dualquat_Example;
