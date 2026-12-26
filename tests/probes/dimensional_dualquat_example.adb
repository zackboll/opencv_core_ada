with Ada.Text_IO;
with OpenCV.Core.Fixed_Matrices;
with OpenCV.Core.Generic_Affine_Transforms;
with OpenCV.Core.Generic_Dual_Quaternions;
with OpenCV.Core.Generic_Matrix_Vector_Products;
with OpenCV.Core.Generic_Quaternions;
with OpenCV.Core.Vectors;
with System.Dim.Generic_Mks;

procedure Dimensional_Dualquat_Example is
   package Units is new System.Dim.Generic_Mks (Long_Float);
   use Units;
   package Matrices is new OpenCV.Core.Fixed_Matrices (Mks_Type, 3, 3);
   package Directions is new OpenCV.Core.Vectors (Mks_Type, 3);
   package Positions is new OpenCV.Core.Vectors (Length, 3);
   package Velocities is new OpenCV.Core.Vectors (Speed, 3);
   package Dual is new OpenCV.Core.Vectors (Length, 4);
   package Rotations is new
     OpenCV.Core.Generic_Quaternions (Mks_Type, Matrices, Directions);
   package Products is new
     OpenCV.Core.Generic_Matrix_Vector_Products
       (Mks_Type,
        Matrices,
        Positions);
   package Affines is new
     OpenCV.Core.Generic_Affine_Transforms
       (Mks_Type,
        Matrices,
        Directions,
        Rotations,
        Positions,
        Products);
   package Poses is new
     OpenCV.Core.Generic_Dual_Quaternions
       (Mks_Type,
        Matrices,
        Directions,
        Rotations,
        Positions,
        Products,
        Affines,
        Dual,
        (others => 0.001 * m));
   package Free_Velocities is new Poses.Free_Vectors (Velocities);
   Origin  : constant Positions.Vector := (others => 0.0 * m);
   Speed_X : constant Velocities.Vector := (m / s, 0.0 * m / s, 0.0 * m / s);
   Level   : constant Matrices.Matrix :=
     ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0));
begin
   if not Poses.Is_Available then
      Ada.Text_IO.Put_Line ("cv::DualQuat unavailable");
      return;
   end if;
   declare
      A     : constant Affines.Transform :=
        Affines.From_Rotation_Matrix (Level, (m, 0.0 * m, 0.0 * m));
      Pose  : constant Poses.Rigid_Transform := Poses.From_Affine (A);
      P     : constant Positions.Vector :=
        Poses.Transform_Point (Pose, Origin);
      V     : constant Velocities.Vector :=
        Free_Velocities.Transform_Vector (Pose, Speed_X);
      Coeff : constant Poses.Dual_Quaternion := Poses.Coefficients (Pose);
   begin
      if P (0) /= m
        or else V (0) /= m / s
        or else abs (Coeff.Dual (1) - 0.5 * m) > 1.0E-12 * m
      then
         raise Program_Error with "dimensioned rigid transformation failed";
      end if;
      Ada.Text_IO.Put_Line ("DUALQUAT_DIMENSIONAL_EXAMPLE_PASS");
   end;
end Dimensional_Dualquat_Example;
