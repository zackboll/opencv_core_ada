--  CORE-COMPAT-510-001 clean external Alire consumer. Copied into a fresh
--  crate by scripts/qualify_alire_consumer.sh; uses only the public API.
with Ada.Text_IO;
with OpenCV;
with OpenCV.Core;
with OpenCV.Core.Affine_Transforms;
with OpenCV.Core.Dual_Quaternions;
with OpenCV.Core.Fixed_Matrices;
with OpenCV.Core.Float32_Access;
with OpenCV.Core.Float32_Vec3;
with OpenCV.Core.Generic_Affine_Transforms;
with OpenCV.Core.Generic_Matrix_Vector_Products;
with OpenCV.Core.Generic_Quaternions;
with OpenCV.Core.UInt8_Access;
with OpenCV.Core.Vectors;

procedure Core_Consumer is
   use OpenCV.Core;
   use type OpenCV.UInt8_Value;
   use type OpenCV.Float32_Value;

   procedure Require (Condition : Boolean; Message : String) is
   begin
      if not Condition then
         raise Program_Error with Message;
      end if;
   end Require;

   Image : Mat := Create (2, 3, (Depth => UInt8, Channels => 1));
   Empty : Mat;
begin
   Ada.Text_IO.Put_Line ("OpenCV " & Native_Version_String);
   Image.Set_To (OpenCV.Make_Scalar (7.0));
   UInt8_Access.Set (Image, 1, 2, 9);
   declare
      Copy    : constant Mat := Image.Clone;
      Reduced : constant Mat := Image.Reduce (Across_Rows, Maximum);
      Left    : Mat := Create (1, 2, (Depth => Float32, Channels => 1));
      Right   : Mat := Create (1, 2, (Depth => Float32, Channels => 1));
      Diff    : Mat;
   begin
      Require (UInt8_Access.Get (Copy, 1, 2) = 9, "clone");
      Require
        (Reduced.Rows = 1 and then UInt8_Access.Get (Reduced, 0, 2) = 9,
         "reduce");
      Float32_Access.Set (Left, 0, 0, 5.0);
      Float32_Access.Set (Right, 0, 0, 2.5);
      Float32_Access.Set (Left, 0, 1, 0.0);
      Float32_Access.Set (Right, 0, 1, -0.0);
      Diff := Abs_Diff (Left, Right);
      Require (Float32_Access.Get (Diff, 0, 0) = 2.5, "abs diff");
   end;
   --  OpenCV 5.1 compatibility contracts on empty Mats.
   Require
     (Empty.Reduce (Across_Rows, Average).Rows = 1, "empty reduce shape");
   Require
     (Empty.Copy_Make_Border (0, 0, 0, 0, OpenCV.Constant_Border).Is_Empty,
      "empty border");
   declare
      Destination : Mat := Create (0, 0, (Depth => UInt8, Channels => 3));
   begin
      Destination.Insert_Channel
        (Create (0, 0, (Depth => UInt8, Channels => 1)), 1);
      Require
        (Destination.Is_Empty and then Destination.Channels = 3,
         "empty insert channel");
   end;
   --  CORE-AFFINE-001: native affine transformations through the crate.
   declare
      use OpenCV.Core.Affine_Transforms;
      Pose : constant Float32_Affine3 :=
        From_Linear
          (((0.0, -1.0, 0.0), (1.0, 0.0, 0.0), (0.0, 0.0, 1.0)),
           (5.0, 0.0, 0.0));
      Back : constant OpenCV.Core.Float32_Vec3.Vector :=
        Transform_Point
          (Inverse (Pose), Transform_Point (Pose, (1.0, 2.0, 3.0)));
   begin
      Require (Is_Rigid (Pose), "affine rigid pose");
      Require
        (abs (Back (0) - 1.0) < 1.0E-5
         and then abs (Back (1) - 2.0) < 1.0E-5
         and then abs (Back (2) - 3.0) < 1.0E-5,
         "affine round trip");
   end;
   --  CORE-QUAT-001-R2: the generic rotation packages instantiate over an
   --  application's own floating-point type.
   declare
      type Real is new Float;
      package DCM is new OpenCV.Core.Fixed_Matrices (Real, 3, 3);
      package Axes is new OpenCV.Core.Vectors (Real, 3);
      package Attitude is new
        OpenCV.Core.Generic_Quaternions (Real, DCM, Axes);
      package Products is new
        OpenCV.Core.Generic_Matrix_Vector_Products (Real, DCM, Axes);
      Quarter : constant DCM.Matrix :=
        ((0.0, -1.0, 0.0), (1.0, 0.0, 0.0), (0.0, 0.0, 1.0));
      Start   : constant Axes.Vector := (1.0, 0.0, 0.0);
      Turned  : constant Axes.Vector := Products.Rotate (Quarter, Start);
   begin
      Require (abs (Turned (1) - 1.0) <= 1.0E-6, "matrix rotation");
      --  CORE-AFFINE-001-R3: the generic affine package over the same
      --  instances.
      declare
         package Poses is new
           OpenCV.Core.Generic_Affine_Transforms
             (Real,
              DCM,
              Axes,
              Attitude,
              Axes,
              Products);
         Pose  : constant Poses.Transform :=
           Poses.From_Rotation_Matrix (Quarter, (5.0, 0.0, 0.0));
         Moved : constant Axes.Vector := Poses.Transform_Point (Pose, Start);
         Free  : constant Axes.Vector := Poses.Transform_Vector (Pose, Start);
      begin
         Require
           (abs (Moved (0) - 5.0) <= 1.0E-6 and then abs (Free (0)) <= 1.0E-6,
            "generic affine");
      end;
      if Attitude.Is_Available then
         declare
            Q     : constant Attitude.Quaternion :=
              Attitude.From_Rotation_Matrix (Quarter);
            Again : constant Axes.Vector := Attitude.Rotate (Q, Start);
         begin
            Require (abs (Again (1) - 1.0) <= 1.0E-6, "quaternion rotation");
         end;
      end if;
   end;
   declare
      package D renames OpenCV.Core.Dual_Quaternions;
      package Rigid renames D.Float32;
   begin
      if Rigid.Is_Available then
         declare
            Value : constant Rigid.Rigid_Transform :=
              Rigid.From_Rotation_Translation
                (D.Quat32.Identity, (2.0, 0.0, 0.0));
            Mid   : constant Rigid.Rigid_Transform :=
              Rigid.Sclerp (Rigid.Identity, Value, 0.5);
         begin
            Require
              (abs (Rigid.Translation (Mid) (0) - 1.0) < 1.0E-6,
               "native dual quaternion midpoint");
         end;
      end if;
   end;
   Ada.Text_IO.Put_Line ("PASS core consumer");
end Core_Consumer;
