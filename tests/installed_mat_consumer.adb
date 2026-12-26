with Ada.IO_Exceptions;
with Ada.Numerics;
with Ada.Streams.Stream_IO;
with Ada.Text_IO;
with OpenCV;
with OpenCV.Core;
with OpenCV.Core.Affine_Transforms;
with OpenCV.Core.Fixed_Matrices;
with OpenCV.Core.Generic_Affine_Transforms;
with OpenCV.Core.Generic_Dual_Quaternions;
with OpenCV.Core.Generic_Matrix_Vector_Products;
with OpenCV.Core.Generic_Quaternions;
with OpenCV.Core.Vectors;
with System.Dim.Generic_Mks;
with OpenCV.Core.Float32_Vec3;
with OpenCV.Core.Float64_Matx3x3;
with OpenCV.Core.Float64_Vec3;
with OpenCV.Core.Quaternions;
with OpenCV.Core.UInt8_Access;

procedure Installed_Mat_Consumer is
   use OpenCV.Core;
   use type OpenCV.UInt8_Value;
   Image          : Mat := Create (3, 4, (Depth => UInt8, Channels => 1));
   Survivor       : Mat;
   Native_Version : constant String := Native_Version_String;
   Native_Build   : constant String := Native_Build_Information;
begin
   if Image.Is_Empty or else Image.Depth /= UInt8 or else Image.Channels /= 1
   then
      raise Program_Error with "installed Mat metadata failed";
   end if;
   OpenCV.Core.UInt8_Access.Set (Image, 1, 2, 37);
   declare
      Copy   : constant Mat := Clone (Image);
      Shared : constant Mat := Image;
      View   : Mat := Image.Region ((X => 1, Y => 0, Width => 2, Height => 2));
   begin
      OpenCV.Core.UInt8_Access.Set (Image, 1, 2, 19);
      if Rows (Copy) /= 3
        or else Columns (Copy) /= 4
        or else OpenCV.Core.UInt8_Access.Get (Copy, 1, 2) /= 37
        or else OpenCV.Core.UInt8_Access.Get (Image, 1, 2) /= 19
      then
         raise Program_Error with "installed Mat/clone contract failed";
      end if;
      if OpenCV.Core.UInt8_Access.Get (Shared, 1, 2) /= 19 then
         raise Program_Error with "assignment must share storage";
      end if;
      OpenCV.Core.UInt8_Access.Set (View, 1, 1, 53);
      if View.Rows /= 2
        or else View.Columns /= 2
        or else OpenCV.Core.UInt8_Access.Get (Image, 1, 2) /= 53
        or else OpenCV.Core.UInt8_Access.Get (Copy, 1, 2) /= 37
      then
         raise Program_Error with "region sharing/clone independence failed";
      end if;
      Survivor := View;
   end;
   Image := Create (1, 1, (Depth => UInt8, Channels => 1));
   if OpenCV.Core.UInt8_Access.Get (Survivor, 1, 1) /= 53 then
      raise Program_Error with "storage lost after other headers finalized";
   end if;
   begin
      declare
         Invalid : constant Mat :=
           Image.Region ((X => 1, Y => 0, Width => 1, Height => 1));
      begin
         raise Program_Error
           with "invalid region accepted" & Invalid.Rows'Image;
      end;
   exception
      when OpenCV.OpenCV_Error =>
         null;
   end;
   --  The default empty source reaches cv::LUT and tests native translation.
   begin
      declare
         Empty   : Mat;
         Table   : constant Mat :=
           Create (1, 256, (Depth => UInt8, Channels => 1));
         Invalid : constant Mat := Empty.Apply_LUT (Table);
      begin
         raise Program_Error
           with "native failure accepted" & Invalid.Rows'Image;
      end;
   exception
      when OpenCV.OpenCV_Error =>
         null;
   end;
   --  Repeated scopes exercise controlled cleanup, including reassignment.
   for Iteration in 1 .. 100 loop
      declare
         Temporary : Mat := Survivor.Clone;
      begin
         Temporary := Image;
         if Temporary.Rows /= 1 then
            raise Program_Error with "reassignment failed" & Iteration'Image;
         end if;
      end;
   end loop;
   if Native_Version'Length = 0 or else Native_Build'Length = 0 then
      raise Program_Error with "installed native runtime identity is empty";
   end if;
   for Iteration in 1 .. 20 loop
      declare
         Build     : constant String := Native_Build_Information;
         Version   : String := Native_Version_String;
         Temporary : Mat := Create (1, 1, (UInt8, 1));
      begin
         Temporary.Set_To (OpenCV.Make_Scalar (Long_Float (Iteration)));
         if Version /= Native_Version or else Build /= Native_Build then
            raise Program_Error with "installed runtime identity changed";
         end if;
         Version (Version'First) := '#';
      end;
      if Native_Version_String /= Native_Version
        or else Native_Build_Information /= Native_Build
      then
         raise Program_Error with "installed runtime String ownership failed";
      end if;
   end loop;
   --  CORE-FIN-02: compile and execute new operations using only installed
   --  projects/sources, including after relocating the installation prefix.
   declare
      Left  : Mat := Create (1, 3, (UInt8, 1));
      Right : Mat := Create (1, 3, (UInt8, 1));
      Mask  : Mat := Create (1, 3, (UInt8, 1));
   begin
      Left.Set_To (OpenCV.Make_Scalar (3.0));
      Right.Set_To (OpenCV.Make_Scalar (0.0));
      Mask.Set_To (OpenCV.Make_Scalar (127.0));
      if Difference_Norm (Left, Right, Kind => L1) /= 9.0
        or else Squared_L2_Norm (Left, Mask) /= 27.0
        or else Squared_L2_Difference_Norm (Left, Right, Mask) /= 27.0
        or else Hamming_Norm (Left) /= 6.0
        or else Hamming_Pairwise_Norm (Left, Right, Two_Bits) /= 3.0
      then
         raise Program_Error with "installed numerical norms failed";
      end if;
   end;
   --  CORE-AFFINE-001: the installed projects provide native affine
   --  composition, inversion and point transformation.
   --  No array aggregates: GNAT 12 rejects the () form under -gnat2022.
   declare
      use OpenCV.Core.Affine_Transforms;
      use type OpenCV.Float64_Value;
      Linear : OpenCV.Core.Float64_Matx3x3.Matrix;
      Offset : OpenCV.Core.Float64_Vec3.Vector;
      One    : OpenCV.Core.Float64_Vec3.Vector;
   begin
      for Row in Linear'Range (1) loop
         for Column in Linear'Range (2) loop
            Linear (Row, Column) := (if Row = Column then 2.0 else 0.0);
         end loop;
         Offset (Row) := OpenCV.Float64_Value (Row + 1);
         One (Row) := 1.0;
      end loop;
      declare
         Shift : constant Float64_Affine3 := From_Linear (Linear, Offset);
         Moved : constant OpenCV.Core.Float64_Vec3.Vector :=
           Transform_Point (Shift, One);
         Back  : constant OpenCV.Core.Float64_Vec3.Vector :=
           Transform_Point (Inverse (Shift), Moved);
      begin
         if Moved (0) /= 3.0
           or else Moved (1) /= 4.0
           or else Moved (2) /= 5.0
           or else Back (0) /= 1.0
           or else Back (1) /= 1.0
           or else Back (2) /= 1.0
           or else Is_Rigid (Shift)
         then
            raise Program_Error with "installed affine transforms failed";
         end if;

         --  CORE-AFFINE-001-R2: the installed projects supply the validating
         --  stream attributes and the exact singularity test.
         declare
            package SIO renames Ada.Streams.Stream_IO;
            File     : SIO.File_Type;
            Copy     : Float64_Affine3;
            Rejected : Boolean := False;
         begin
            SIO.Create (File);
            Float64_Affine3'Write (SIO.Stream (File), Shift);
            for Element in 1 .. 16 loop
               OpenCV.Float64_Value'Write (SIO.Stream (File), 7.0);
            end loop;
            SIO.Reset (File, SIO.In_File);
            Float64_Affine3'Read (SIO.Stream (File), Copy);
            begin
               Float64_Affine3'Read (SIO.Stream (File), Copy);
            exception
               when Ada.IO_Exceptions.Data_Error =>
                  Rejected := True;
            end;
            SIO.Delete (File);
            if Copy /= Shift or else not Rejected then
               raise Program_Error with "installed affine streams failed";
            end if;
         end;
         for Row in Linear'Range (1) loop
            for Column in Linear'Range (2) loop
               Linear (Row, Column) :=
                 OpenCV.Float64_Value (Row * 3 + Column + 1);
            end loop;
         end loop;
         declare
            Rejected : Boolean := False;
         begin
            begin
               declare
                  Unused : constant Float64_Affine3 :=
                    Inverse (From_Linear (Linear), 0.0);
                  pragma Unreferenced (Unused);
               begin
                  null;
               end;
            exception
               when OpenCV.OpenCV_Error =>
                  Rejected := True;
            end;
            if not Rejected then
               raise Program_Error with "installed singularity test failed";
            end if;
         end;
      end;
   end;
   --  CORE-QUAT-001-R1: the installed shim handles a quaternion whose squared
   --  norm overflows. (H, 0, 0, H) is a quarter turn about Z.
   if OpenCV.Core.Quaternions.Is_Available then
      declare
         Turned : constant OpenCV.Core.Float32_Vec3.Vector :=
           OpenCV.Core.Quaternions.Rotate
             (OpenCV.Core.Quaternions.Float32_Quaternion'
                (1.0E30, 0.0, 0.0, 1.0E30),
              [1.0, 0.0, 0.0]);
      begin
         if abs (Float (Turned (1)) - 1.0) > 1.0E-5 then
            raise Program_Error with "installed quaternion range failed";
         end if;
      end;
   end if;
   --  CORE-QUAT-001-R2: the generic rotation packages instantiate from the
   --  installed sources over an application dimension system.
   declare
      package MKS is new System.Dim.Generic_Mks (Float);
      use MKS;
      package DCM is new OpenCV.Core.Fixed_Matrices (Mks_Type, 3, 3);
      package Axes is new OpenCV.Core.Vectors (Mks_Type, 3);
      package Positions is new OpenCV.Core.Vectors (Length, 3);
      package Attitude is new
        OpenCV.Core.Generic_Quaternions (Mks_Type, DCM, Axes);
      package Turns is new Attitude.Angles (Angle, Axes, rad);
      package Turn_Positions is new Attitude.Rotations (Positions);
      package Products is new
        OpenCV.Core.Generic_Matrix_Vector_Products (Mks_Type, DCM, Positions);
      Quarter : constant DCM.Matrix :=
        [[0.0, -1.0, 0.0], [1.0, 0.0, 0.0], [0.0, 0.0, 1.0]];
      Start   : constant Positions.Vector := [m, 0.0 * m, 0.0 * m];
      Turned  : constant Positions.Vector := Products.Rotate (Quarter, Start);
   begin
      if abs (Float (Turned (1)) - 1.0) > 1.0E-6 then
         raise Program_Error with "installed matrix rotation failed";
      end if;
      if Attitude.Is_Available then
         declare
            Half_Pi : constant Angle :=
              Mks_Type (Ada.Numerics.Pi / 2.0) * rad;
            Q       : constant Attitude.Quaternion :=
              Turns.From_Axis_Angle ([0.0, 0.0, 1.0], (Value => Half_Pi));
            Again   : constant Positions.Vector :=
              Turn_Positions.Rotate (Q, Start);
         begin
            if abs (Float (Again (1)) - 1.0) > 1.0E-6 then
               raise Program_Error with "installed quaternion rotation failed";
            end if;
         end;
      end if;
   end;
   --  CORE-AFFINE-001-R3: the generic affine package instantiates from the
   --  installed sources over an application dimension system.
   declare
      package MKS is new System.Dim.Generic_Mks (Float);
      use MKS;
      package DCM is new OpenCV.Core.Fixed_Matrices (Mks_Type, 3, 3);
      package Matrix_4 is new OpenCV.Core.Fixed_Matrices (Mks_Type, 4, 4);
      package Axes is new OpenCV.Core.Vectors (Mks_Type, 3);
      package Positions is new OpenCV.Core.Vectors (Length, 3);
      package Velocities is new OpenCV.Core.Vectors (Speed, 3);
      package Attitude is new
        OpenCV.Core.Generic_Quaternions (Mks_Type, DCM, Axes);
      package Position_Products is new
        OpenCV.Core.Generic_Matrix_Vector_Products (Mks_Type, DCM, Positions);
      package Velocity_Products is new
        OpenCV.Core.Generic_Matrix_Vector_Products (Mks_Type, DCM, Velocities);
      package Poses is new
        OpenCV.Core.Generic_Affine_Transforms
          (Mks_Type,
           DCM,
           Axes,
           Attitude,
           Positions,
           Position_Products);
      package Pose_Velocities is new
        Poses.Free_Vectors (Velocities, Velocity_Products);
      package Metres is new Poses.Homogeneous (Matrix_4, [others => m]);
      package Dual_Parts is new OpenCV.Core.Vectors (Length, 4);
      package Rigid is new
        OpenCV.Core.Generic_Dual_Quaternions
          (Mks_Type,
           DCM,
           Axes,
           Attitude,
           Positions,
           Position_Products,
           Poses,
           Dual_Parts,
           [others => m]);
      Pose  : constant Poses.Transform :=
        Poses.From_Rotation_Matrix
          ([[0.0, -1.0, 0.0], [1.0, 0.0, 0.0], [0.0, 0.0, 1.0]],
           [5.0 * m, 0.0 * m, 0.0 * m]);
      Point : constant Positions.Vector :=
        Poses.Transform_Point (Pose, [m, 0.0 * m, 0.0 * m]);
      Rate  : constant Velocities.Vector :=
        Pose_Velocities.Transform_Vector
          (Pose, [m / s, 0.0 * m / s, 0.0 * m / s]);
      Back  : constant Positions.Vector :=
        Poses.Transform_Point (Poses.Inverse (Pose), Point);
   begin
      if abs (Float (Point (0)) - 5.0) > 1.0E-6
        or else abs (Float (Point (1)) - 1.0) > 1.0E-6
        or else abs (Float (Rate (0))) > 1.0E-6
        or else abs (Float (Rate (1)) - 1.0) > 1.0E-6
        or else abs (Float (Back (0)) - 1.0) > 1.0E-6
        or else abs (Metres.To_Matrix (Pose) (0, 3) - 5.0) > 1.0E-6
      then
         raise Program_Error with "installed generic affine failed";
      end if;
      if Rigid.Is_Available then
         declare
            Value    : constant Rigid.Rigid_Transform :=
              Rigid.From_Affine (Pose);
            Restored : constant Rigid.Rigid_Transform :=
              Rigid.From_Coefficients (Rigid.Coefficients (Value));
            Offset   : constant Positions.Vector :=
              Rigid.Translation (Restored);
         begin
            if abs (Offset (0) - 5.0 * m) > 1.0E-5 * m then
               raise Program_Error
                 with "installed dimensioned dual quaternion";
            end if;
         end;
      end if;
   end;
   Ada.Text_IO.Put_Line ("opencv_core installed Mat consumer ok");
end Installed_Mat_Consumer;
