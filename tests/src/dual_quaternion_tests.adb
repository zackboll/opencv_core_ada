with AUnit.Assertions; use AUnit.Assertions;
with AUnit.Test_Caller;
with Ada.IO_Exceptions;
with Ada.Streams;
with Ada.Unchecked_Conversion;
with Interfaces;
with Mat_Test_Support; use Mat_Test_Support;
with OpenCV;           use OpenCV;
with OpenCV.Core.Dual_Quaternions;
with OpenCV.Core.Fixed_Matrices;
with OpenCV.Core.Generic_Affine_Transforms;
with OpenCV.Core.Generic_Dual_Quaternions;
with OpenCV.Core.Generic_Matrix_Vector_Products;
with OpenCV.Core.Generic_Quaternions;
with OpenCV.Core.Vectors;
with Stream_Test_Support;
with System.Dim.Generic_Mks;

package body Dual_Quaternion_Tests is
   pragma Suppress (Validity_Check);

   package D renames OpenCV.Core.Dual_Quaternions;
   package Caller is new AUnit.Test_Caller (Mat_Test_Fixture);
   Result : aliased AUnit.Test_Suites.Test_Suite;

   generic
      type Real is digits <>;
      with package Mat is new OpenCV.Core.Fixed_Matrices (Real, 3, 3);
      with package Vec is new OpenCV.Core.Vectors (Real, 3);
      with package Q is new OpenCV.Core.Generic_Quaternions (Real, Mat, Vec);
      with package P is new
        OpenCV.Core.Generic_Matrix_Vector_Products (Real, Mat, Vec);
      with package A is new
        OpenCV.Core.Generic_Affine_Transforms (Real, Mat, Vec, Q, Vec, P);
      with package C is new OpenCV.Core.Vectors (Real, 4);
      with package T is new
        OpenCV.Core.Generic_Dual_Quaternions
          (Real_Type         => Real,
           Matrices          => Mat,
           Directions        => Vec,
           Quaternions       => Q,
           Positions         => Vec,
           Products          => P,
           Affines           => A,
           Dual_Coefficients => C,
           Translation_Unit  => <>);
   procedure Exercise (Test : in out Mat_Test_Fixture);

   procedure Exercise (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
      use type T.Rigid_Transform;
      use type T.Dual_Quaternion;
      use type T.Factor;
      use type C.Vector;
      use type Q.Quaternion;
      use type Ada.Streams.Stream_Element_Offset;
      Tiny             : constant Real :=
        Real'Scaling (1.0, Real'Machine_Emin - 2);
      Eps              : constant Real :=
        (if Real'Machine_Mantissa = 24 then 2.0E-5 else 1.0E-12);
      Unit             : constant Q.Quaternion := Q.Identity;
      Shift            : constant Vec.Vector := (1.0, 2.0, 3.0);
      Point            : constant Vec.Vector := (1.0, 0.0, 0.0);
      Origin           : constant Vec.Vector := (others => 0.0);
      Default          : T.Rigid_Transform;
      S, R, SR         : T.Rigid_Transform;
      Algebra, Encoded : T.Dual_Quaternion;
      Buffer           : aliased Stream_Test_Support.Memory_Stream;

      procedure Near (Actual, Expected : Vec.Vector; Label : String) is
      begin
         for I in Vec.Component_Index loop
            Assert (abs (Actual (I) - Expected (I)) <= Eps, Label);
         end loop;
      end Near;
   begin
      Assert (Default = T.Identity, "identity default");
      T.Rigid_Transform'Output (Buffer'Access, Default);
      Assert (Buffer.Length = 7 * Real'Size / 8, "seven scalars on the wire");
      Assert
        (T.Rigid_Transform'Input (Buffer'Access) = Default, "identity stream");
      if not T.Is_Available then
         begin
            Encoded := T.Coefficients (Default);
            Assert
              (False, "native coefficient encoding must report unavailable");
         exception
            when OpenCV_Error =>
               null;
         end;
         return;
      end if;
      S := T.From_Rotation_Translation (Unit, Shift);
      R :=
        T.From_Rotation_Matrix
          (((0.0, -1.0, 0.0), (1.0, 0.0, 0.0), (0.0, 0.0, 1.0)), Origin);
      SR := T.Compose (R, S);
      Near (T.Transform_Point (SR, Point), (1.0, 3.0, 3.0), "turn then shift");
      Near
        (T.Transform_Point (T.Compose (S, R), Point),
         (-2.0, 2.0, 3.0),
         "shift then turn");
      Near (T.Transform_Vector (SR, Point), (0.0, 1.0, 0.0), "rotate only");
      Near
        (T.Transform_Point (T.Inverse (SR), T.Transform_Point (SR, Point)),
         Point,
         "inverse");
      Near
        (T.Transform_Point (T.From_Affine (T.To_Affine (SR)), Point),
         T.Transform_Point (SR, Point),
         "affine parity");
      Encoded := T.Coefficients (S);
      Assert (Encoded.Dual = (0.0, 0.5, 1.0, 1.5), "WXYZ encoding");
      Algebra := (Encoded + Encoded) - Encoded;
      Assert
        (Algebra = Encoded and then Encoded * 2.0 / 2.0 = Encoded, "algebra");
      Near
        (T.Translation (T.From_Coefficients (T.Normalize (Encoded * 2.0))),
         Shift,
         "normalize");
      Near
        (T.Translation (T.From_Coefficients (Encoded * T.Inverse (Encoded))),
         Origin,
         "native inverse");
      Assert (T.Conjugate (Encoded) = T.Inverse (Encoded), "unit conjugate");
      Assert (T.Norm (Encoded).Real = Unit, "dual norm real part");
      Near
        (T.Translation (T.From_Coefficients (Encoded * (-1.0))),
         Shift,
         "both signs");
      Near
        (T.Translation (T.Sclerp (Default, S, 0.5)),
         (0.5, 1.0, 1.5),
         "ScLERP");
      Near
        (T.Translation (T.Blend (Default, S, 0.5)), (0.5, 1.0, 1.5), "blend");
      Assert (T.Sclerp (Default, S, 0.0) = Default, "ScLERP start");
      Assert (T.Sclerp (Default, S, 1.0) = S, "ScLERP finish");
      Assert
        (T.Rotation
           (T.From_Rotation_Translation ((Tiny, 0.0, 0.0, 0.0), Shift))
         = Unit,
         "subnormal rotation");
      Assert
        (T.Normalize ((Real => (Tiny, 0.0, 0.0, 0.0), Dual => (others => 0.0)))
           .Real
         = Unit,
         "subnormal algebraic normalization");
   end Exercise;

   procedure Check32 is new
     Exercise
       (Float32_Value,
        D.Mat32,
        D.Vec32,
        D.Quat32,
        D.Products32,
        D.Affine32,
        D.Dual32,
        D.Float32);
   procedure Check64 is new
     Exercise
       (Float64_Value,
        D.Mat64,
        D.Vec64,
        D.Quat64,
        D.Products64,
        D.Affine64,
        D.Dual64,
        D.Float64);

   procedure Dimensions (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
      package U is new System.Dim.Generic_Mks (Long_Float);
      use U;
      subtype Acceleration is Mks_Type
      with Dimension => (Meter => 1, Second => -2, others => 0);
      package Mat is new OpenCV.Core.Fixed_Matrices (Mks_Type, 3, 3);
      package Mat4 is new OpenCV.Core.Fixed_Matrices (Mks_Type, 4, 4);
      package Vec is new OpenCV.Core.Vectors (Mks_Type, 3);
      package Pos is new OpenCV.Core.Vectors (Length, 3);
      package Vel is new OpenCV.Core.Vectors (Speed, 3);
      package Acc is new OpenCV.Core.Vectors (Acceleration, 3);
      package Dual is new OpenCV.Core.Vectors (Length, 4);
      package Q is new OpenCV.Core.Generic_Quaternions (Mks_Type, Mat, Vec);
      package P is new
        OpenCV.Core.Generic_Matrix_Vector_Products (Mks_Type, Mat, Pos);
      package A is new
        OpenCV.Core.Generic_Affine_Transforms (Mks_Type, Mat, Vec, Q, Pos, P);
      package T is new
        OpenCV.Core.Generic_Dual_Quaternions
          (Mks_Type,
           Mat,
           Vec,
           Q,
           Pos,
           P,
           A,
           Dual,
           (others => 0.001 * m));
      package Velocity is new T.Free_Vectors (Vel);
      package Accel is new T.Free_Vectors (Acc);
      package H is new T.Homogeneous (Mat4);
      R        : constant Mat.Matrix :=
        ((0.0, -1.0, 0.0), (1.0, 0.0, 0.0), (0.0, 0.0, 1.0));
      Position : constant Pos.Vector := (m, 0.0 * m, 0.0 * m);
      Pose     : T.Rigid_Transform;
   begin
      if not T.Is_Available then
         return;
      end if;
      Pose := T.From_Rotation_Matrix (R, Position);
      declare
         Frame      : constant A.Transform := T.To_Affine (Pose);
         Matrix     : constant Mat4.Matrix := H.To_Matrix (Pose);
         Mapped     : constant Pos.Vector :=
           T.Transform_Point (H.From_Matrix (Matrix), Position);
         Via_Affine : constant Pos.Vector :=
           A.Transform_Point (Frame, Position);
         V          : constant Vel.Vector :=
           Velocity.Transform_Vector (Pose, (m / s, 0.0 * m / s, 0.0 * m / s));
         Accel_Unit : constant Acceleration := m / (s * s);
         B          : constant Acc.Vector :=
           Accel.Transform_Vector
             (Pose, (Accel_Unit, 0.0 * Accel_Unit, 0.0 * Accel_Unit));
         Encoded    : constant T.Dual_Quaternion := T.Coefficients (Pose);
         Decoded    : constant T.Rigid_Transform :=
           T.From_Coefficients (Encoded);
         Offset     : constant Pos.Vector := T.Translation (Decoded);
      begin
         Assert
           (abs (Matrix (0, 3) - 1_000.0) <= 1.0E-9, "millimetres in matrix");
         Assert
           (abs (Mapped (0) - m) < 1.0E-12 * m
            and then abs (Mapped (1) - Via_Affine (1)) < 1.0E-12 * m,
            "point parity");
         Assert (abs (V (1) - m / s) < 1.0E-12 * m / s, "velocity rotation");
         Assert
           (abs (B (1) - Accel_Unit) < 1.0E-12 * Accel_Unit,
            "acceleration rotation");
         Assert
           (abs (Offset (0) - m) < 1.0E-12 * m,
            "physical coefficient round trip");
      end;
   end Dimensions;

   procedure Stream_Rejection (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
      use type D.Float32.Rigid_Transform;
      S : aliased Stream_Test_Support.Memory_Stream;
      V : D.Float32.Rigid_Transform := D.Float32.Identity;
      procedure Reject (W, X : Interfaces.Unsigned_32) is
      begin
         S.Position := 0;
         S.Length := 0;
         Interfaces.Unsigned_32'Write (S'Access, W);
         for I in 1 .. 5 loop
            Interfaces.Unsigned_32'Write (S'Access, 0);
         end loop;
         Interfaces.Unsigned_32'Write (S'Access, X);
         S.Position := 0;
         begin
            D.Float32.Rigid_Transform'Read (S'Access, V);
            Assert (False, "malformed stream accepted");
         exception
            when Ada.IO_Exceptions.Data_Error =>
               null;
         end;
         Assert
           (V = D.Float32.Identity, "stream rejection left target unchanged");
      end Reject;
   begin
      Reject (0, 0);
      Reject (16#4000_0000#, 0);
      Reject (16#7FC0_0000#, 0);
      Reject (16#3F80_0000#, 16#7F80_0000#);
      S.Position := 0;
      S.Length := 0;
      begin
         V := D.Float32.Rigid_Transform'Input (S'Access);
         Assert (False, "truncated stream accepted");
      exception
         when Ada.IO_Exceptions.End_Error =>
            null;
      end;
   end Stream_Rejection;

   procedure Boundary (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
      use type Float64_Value;
      use type D.Float64.Dual_Quaternion;
      use type D.Vec64.Vector;
      function F is new
        Ada.Unchecked_Conversion (Interfaces.Unsigned_64, Float64_Value);
      NaN      : constant Float64_Value := F (16#7FF8_0000_0000_0000#);
      Infinity : constant Float64_Value := F (16#7FF0_0000_0000_0000#);
      Big      : constant Float64_Value := Float64_Value'Last;
      Unit     : constant D.Quat64.Quaternion := D.Quat64.Identity;
      Zero     : constant D.Vec64.Vector := (others => 0.0);
      R        : D.Float64.Rigid_Transform;
      Coeff    : D.Float64.Dual_Quaternion;
      Bad      : D.Mat64.Matrix;
   begin
      if not D.Float64.Is_Available then
         return;
      end if;
      R := D.Float64.From_Rotation_Translation (Unit, (Big, 0.0, 0.0));
      Assert
        (D.Float64.Translation (R) = (Big, 0.0, 0.0), "exact stored maximum");
      R := D.Float64.From_Coefficients (D.Float64.Coefficients (R));
      Assert
        (D.Float64.Translation (R) = (Big, 0.0, 0.0),
         "largest pure translation round trip");
      for Case_Number in 1 .. 11 loop
         begin
            case Case_Number is
               when 1       =>
                  R :=
                    D.Float64.From_Rotation_Translation
                      ((others => 0.0), Zero);

               when 2       =>
                  R :=
                    D.Float64.From_Rotation_Translation
                      ((NaN, 0.0, 0.0, 0.0), Zero);

               when 3       =>
                  R :=
                    D.Float64.From_Rotation_Translation
                      (Unit, (0.0, 0.0, Infinity));

               when 4       =>
                  R :=
                    D.Float64.From_Coefficients
                      (((2.0, 0.0, 0.0, 0.0), (others => 0.0)));

               when 5       =>
                  R :=
                    D.Float64.From_Coefficients ((Unit, (1.0, 0.0, 0.0, 0.0)));

               when 6       =>
                  Coeff := (Unit, (others => 0.0));
                  Coeff := Coeff / 0.0;

               when 7       =>
                  Coeff := ((others => 0.0), (others => 0.0));
                  Coeff := D.Float64.Inverse (Coeff);

               when 8       =>
                  Coeff := ((Big, 0.0, 0.0, 0.0), (others => 0.0));
                  Coeff := Coeff + Coeff;

               when 9 .. 11 =>
                  Bad := ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0));
                  case Case_Number is
                     when 9      =>
                        Bad (0, 0) := 2.0;

                     when 10     =>
                        Bad (0, 1) := 0.1;

                     when others =>
                        Bad (0, 0) := -1.0;
                  end case;
                  R :=
                    D.Float64.From_Affine (D.Affine64.From_Linear (Bad, Zero));
            end case;
            Assert
              (False,
               "accepted invalid dual quaternion case" & Case_Number'Image);
         exception
            when OpenCV_Error =>
               null;
         end;
      end loop;
   end Boundary;

   function Suite return AUnit.Test_Suites.Access_Test_Suite is
   begin
      Result.Add_Test
        (Caller.Create ("Dual quaternion binary32", Check32'Access));
      Result.Add_Test
        (Caller.Create ("Dual quaternion binary64", Check64'Access));
      Result.Add_Test
        (Caller.Create ("Dual quaternion dimensioned", Dimensions'Access));
      Result.Add_Test
        (Caller.Create
           ("Dual quaternion stream rejection", Stream_Rejection'Access));
      Result.Add_Test
        (Caller.Create
           ("Dual quaternion numerical and rigid rejection", Boundary'Access));
      return Result'Access;
   end Suite;
end Dual_Quaternion_Tests;
