with Ada.Numerics;
with AUnit.Assertions;    use AUnit.Assertions;
with AUnit.Test_Caller;
with Mat_Test_Support;    use Mat_Test_Support;
with OpenCV.Core.Fixed_Matrices;
with OpenCV.Core.Generic_Matrix_Vector_Products;
with OpenCV.Core.Generic_Quaternions;
with OpenCV.Core.Quaternions;
with OpenCV.Core.Vectors;
with Rotation_Test_Units; use Rotation_Test_Units;

package body Dimensional_Rotation_Tests is

   use type Mks_Single.Mks_Type;
   use type Mks_Double.Mks_Type;

   package Caller is new AUnit.Test_Caller (Mat_Test_Fixture);
   Result : aliased AUnit.Test_Suites.Test_Suite;

   function Native_Quaternions return Boolean
   renames OpenCV.Core.Quaternions.Is_Available;

   --  Every property that does not depend on particular unit names, checked
   --  once per numerical representation. Quantities holds a physical quantity
   --  of the same system and P is one such vector. Its package is declared
   --  over Real_Type, so inside this generic only the instance's actual
   --  dimension distinguishes the two.
   generic
      type Real_Type is digits <>;
      type Angle_Type is digits <>;
      with package Matrices is new
        OpenCV.Core.Fixed_Matrices (Real_Type, 3, 3);
      with package Axes is new OpenCV.Core.Vectors (Real_Type, 3);
      with package Quantities is new OpenCV.Core.Vectors (Real_Type, 3);
      with package Triples is new OpenCV.Core.Vectors (Angle_Type, 3);
      One_Radian : Angle_Type;
      P : Quantities.Vector;
   procedure Check_System (Label : String);

   procedure Check_System (Label : String) is
      package Attitude is new
        OpenCV.Core.Generic_Quaternions (Real_Type, Matrices, Axes);
      package Turns is new Attitude.Angles (Angle_Type, Triples, One_Radian);
      package Turn_Quantities is new Attitude.Rotations (Quantities);
      package Products is new
        OpenCV.Core.Generic_Matrix_Vector_Products
          (Real_Type,
           Matrices,
           Quantities);

      Tolerance : constant Long_Float :=
        (if Real_Type'Machine_Mantissa = 24 then 1.0E-5 else 1.0E-12);
      Half_Pi   : constant Long_Float := Ada.Numerics.Pi / 2.0;
      Quarter   : constant Angle_Type :=
        Angle_Type'Base (Half_Pi) * One_Radian;

      About_X : constant Attitude.Quaternion :=
        Turns.From_Axis_Angle ((1.0, 0.0, 0.0), (Value => Quarter));
      About_Y : constant Attitude.Quaternion :=
        Turns.From_Axis_Angle ((0.0, 1.0, 0.0), (Value => Quarter));
      About_Z : constant Attitude.Quaternion :=
        Turns.From_Axis_Angle ((0.0, 0.0, 1.0), (Value => Quarter));
      General : constant Attitude.Quaternion :=
        Turns.From_Axis_Angle
          ((1.0, 2.0, 3.0), (Value => Angle_Type'Base (0.7) * One_Radian));

      procedure Expect
        (Value : Quantities.Vector; X, Y, Z : Long_Float; What : String)
      is
         Expected : constant array (0 .. 2) of Long_Float := (X, Y, Z);
      begin
         for I in Expected'Range loop
            Assert
              (abs (Long_Float (Value (I)) - Expected (I)) <= 4.0 * Tolerance,
               Label & " " & What & Long_Float (Value (I))'Image);
         end loop;
      end Expect;

      --  R * P and Rotate (Q, P) have the caller's vector type and agree.
      procedure Both
        (Q : Attitude.Quaternion; X, Y, Z : Long_Float; What : String)
      is
         R       : constant Matrices.Matrix := Attitude.To_Rotation_Matrix (Q);
         By_DCM  : constant Quantities.Vector := Products.Multiply (R, P);
         Rigid   : constant Quantities.Vector := Products.Rotate (R, P);
         By_Quat : constant Quantities.Vector := Turn_Quantities.Rotate (Q, P);
      begin
         Expect (By_DCM, X, Y, Z, What & " matrix");
         Expect (Rigid, X, Y, Z, What & " rigid matrix");
         Expect (By_Quat, X, Y, Z, What & " quaternion");
      end Both;

      --  Direct assignment into the caller's matrix type and back.
      R : Matrices.Matrix;
      Q : Attitude.Quaternion;
   begin
      Both (Attitude.Identity, 1.0, 2.0, -3.0, "identity");
      Both (About_X, 1.0, 3.0, 2.0, "about X");
      Both (About_Y, -3.0, 2.0, -1.0, "about Y");
      Both (About_Z, -2.0, 1.0, -3.0, "about Z");
      --  Z then X, and X then Z: the two orders differ. By hand, with
      --  P = (1, 2, -3): Z gives (-2, 1, -3) and then X gives (-2, 3, 1);
      --  X gives (1, 3, 2) and then Z gives (-3, 1, 2).
      Both (Attitude.Compose (About_Z, About_X), -2.0, 3.0, 1.0, "Z then X");
      Both (Attitude.Compose (About_X, About_Z), -3.0, 1.0, 2.0, "X then Z");
      Assert
        (not Attitude.Same_Rotation
               (Attitude."*" (About_X, About_Z),
                Attitude."*" (About_Z, About_X),
                1.0E-3),
         Label & " noncommuting");

      R := Attitude.To_Rotation_Matrix (General);
      Q := Attitude.From_Rotation_Matrix (R);
      Assert
        (Attitude.Same_Rotation (Q, General), Label & " matrix round trip");
      declare
         Again : constant Matrices.Matrix := Attitude.To_Rotation_Matrix (Q);
      begin
         for Row in Matrices.Row_Index loop
            for Column in Matrices.Column_Index loop
               Assert
                 (abs (Long_Float (Again (Row, Column))
                       - Long_Float (R (Row, Column)))
                  <= Tolerance,
                  Label & " quaternion round trip");
            end loop;
         end loop;
      end;

      --  Composition and inverse rotation round trips.
      declare
         Turned   : constant Quantities.Vector :=
           Turn_Quantities.Rotate (General, P);
         Back     : constant Quantities.Vector :=
           Turn_Quantities.Rotate (Attitude.Inverse (General), Turned);
         Twice    : constant Quantities.Vector :=
           Products.Rotate (R, Products.Rotate (R, P));
         Composed : constant Quantities.Vector :=
           Turn_Quantities.Rotate (Attitude."*" (General, General), P);
      begin
         Expect (Back, 1.0, 2.0, -3.0, "inverse round trip");
         Expect
           (Twice,
            Long_Float (Composed (0)),
            Long_Float (Composed (1)),
            Long_Float (Composed (2)),
            "composed");
      end;

      --  Rotation vectors in the caller's angle type.
      declare
         Turned : constant Triples.Vector :=
           Turns.To_Rotation_Vector (General);
         Again  : constant Attitude.Quaternion :=
           Turns.From_Rotation_Vector (Turned);
         Angle  : constant Triples.Vector :=
           Turns.To_Rotation_Vector (About_Z);
      begin
         Assert
           (Attitude.Same_Rotation (Again, General),
            Label & " rotation vector");
         Assert
           (abs (Long_Float (Angle (2)) - Half_Pi) <= Tolerance,
            Label & " rotation vector angle");
      end;
   end Check_System;

   package Single_DCM is new OpenCV.Core.Fixed_Matrices (Single, 3, 3);
   package Single_Axes is new OpenCV.Core.Vectors (Single, 3);
   package Single_Positions is new OpenCV.Core.Vectors (Single_Length, 3);
   package Single_Triples is new OpenCV.Core.Vectors (Single_Angle, 3);

   package Double_DCM is new OpenCV.Core.Fixed_Matrices (Double, 3, 3);
   package Double_Axes is new OpenCV.Core.Vectors (Double, 3);
   package Double_Positions is new OpenCV.Core.Vectors (Double_Length, 3);
   package Double_Triples is new OpenCV.Core.Vectors (Double_Angle, 3);

   package SM_DCM is new
     OpenCV.Core.Fixed_Matrices (Mks_Single.Mks_Type, 3, 3);
   package SM_Axes is new OpenCV.Core.Vectors (Mks_Single.Mks_Type, 3);
   package SM_Positions is new OpenCV.Core.Vectors (Mks_Single.Length, 3);
   package SM_Triples is new OpenCV.Core.Vectors (Mks_Single.Angle, 3);

   package DM_DCM is new
     OpenCV.Core.Fixed_Matrices (Mks_Double.Mks_Type, 3, 3);
   package DM_Axes is new OpenCV.Core.Vectors (Mks_Double.Mks_Type, 3);
   package DM_Positions is new OpenCV.Core.Vectors (Mks_Double.Length, 3);
   package DM_Triples is new OpenCV.Core.Vectors (Mks_Double.Angle, 3);

   package PS_DCM is new OpenCV.Core.Fixed_Matrices (Plain_Single, 3, 3);
   package PS_Axes is new OpenCV.Core.Vectors (Plain_Single, 3);
   package PD_DCM is new OpenCV.Core.Fixed_Matrices (Plain_Double, 3, 3);
   package PD_Axes is new OpenCV.Core.Vectors (Plain_Double, 3);

   P_Single     : constant Single_Positions.Vector :=
     (Single_Meter, 2.0 * Single_Meter, -3.0 * Single_Meter);
   P_Double     : constant Double_Positions.Vector :=
     (Double_Metre, 2.0 * Double_Metre, -3.0 * Double_Metre);
   P_Mks_Single : constant SM_Positions.Vector :=
     (Mks_Single.m, 2.0 * Mks_Single.m, -3.0 * Mks_Single.m);
   P_Mks_Double : constant DM_Positions.Vector :=
     (Mks_Double.m, 2.0 * Mks_Double.m, -3.0 * Mks_Double.m);

   procedure Check_Single is new
     Check_System
       (Single,
        Single_Angle,
        Single_DCM,
        Single_Axes,
        Single_Positions,
        Single_Triples,
        Single_Radian,
        P_Single);

   procedure Check_Double is new
     Check_System
       (Double,
        Double_Angle,
        Double_DCM,
        Double_Axes,
        Double_Positions,
        Double_Triples,
        Double_Radian,
        P_Double);

   procedure Check_Mks_Single is new
     Check_System
       (Mks_Single.Mks_Type,
        Mks_Single.Angle,
        SM_DCM,
        SM_Axes,
        SM_Positions,
        SM_Triples,
        Mks_Single.rad,
        P_Mks_Single);

   procedure Check_Mks_Double is new
     Check_System
       (Mks_Double.Mks_Type,
        Mks_Double.Angle,
        DM_DCM,
        DM_Axes,
        DM_Positions,
        DM_Triples,
        Mks_Double.rad,
        P_Mks_Double);

   procedure Check_Plain_Single is new
     Check_System
       (Plain_Single,
        Plain_Single,
        PS_DCM,
        PS_Axes,
        PS_Axes,
        PS_Axes,
        1.0,
        (1.0, 2.0, -3.0));

   procedure Check_Plain_Double is new
     Check_System
       (Plain_Double,
        Plain_Double,
        PD_DCM,
        PD_Axes,
        PD_Axes,
        PD_Axes,
        1.0,
        (1.0, 2.0, -3.0));

   --  Purpose: rotations, compositions, round trips and DCM/quaternion
   --  agreement for custom dimension systems at both precisions.
   procedure Custom_Dimension_Systems (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
   begin
      if not Native_Quaternions then
         return;
      end if;
      Check_Single ("custom Float32");
      Check_Double ("custom Float64");
   end Custom_Dimension_Systems;

   --  Purpose: the same properties for GNAT's MKS system, where an angle is
   --  dimensionless, at both native precisions.
   procedure Mks_Dimension_System (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
   begin
      if not Native_Quaternions then
         return;
      end if;
      Check_Mks_Single ("MKS Float");
      Check_Mks_Double ("MKS Long_Float");
   end Mks_Dimension_System;

   --  Purpose: ordinary derived floating-point types need no dimension
   --  system.
   procedure Ordinary_Derived_Types (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
   begin
      if not Native_Quaternions then
         return;
      end if;
      Check_Plain_Single ("derived Float");
      Check_Plain_Double ("derived Long_Float");
   end Ordinary_Derived_Types;

   --  Purpose: every requested quantity keeps the caller's exact vector type
   --  and dimension. The declarations are the dimensional assertions: GNAT
   --  rejects the test if a result has another type or dimension. The matrix
   --  is written by hand, so this also runs without native quaternions.
   procedure Quantities_Keep_Type (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
      package Velocities is new OpenCV.Core.Vectors (Single_Speed, 3);
      package Accelerations is new
        OpenCV.Core.Vectors (Single_Acceleration, 3);
      package Rates is new OpenCV.Core.Vectors (Single_Angular_Velocity, 3);
      package Direction_Products is new
        OpenCV.Core.Generic_Matrix_Vector_Products
          (Single,
           Single_DCM,
           Single_Axes);
      package Position_Products is new
        OpenCV.Core.Generic_Matrix_Vector_Products
          (Single,
           Single_DCM,
           Single_Positions);
      package Velocity_Products is new
        OpenCV.Core.Generic_Matrix_Vector_Products
          (Single,
           Single_DCM,
           Velocities);
      package Acceleration_Products is new
        OpenCV.Core.Generic_Matrix_Vector_Products
          (Single,
           Single_DCM,
           Accelerations);
      package Rate_Products is new
        OpenCV.Core.Generic_Matrix_Vector_Products (Single, Single_DCM, Rates);
      use Direction_Products;
      use Position_Products;
      use Velocity_Products;
      use Acceleration_Products;
      use Rate_Products;

      Quarter_Z : constant Single_DCM.Matrix :=
        ((0.0, -1.0, 0.0), (1.0, 0.0, 0.0), (0.0, 0.0, 1.0));
      Zero_P    : constant Single_Length := 0.0 * Single_Meter;
      Zero_V    : constant Single_Speed := 0.0 * Single_Meter_Rate;
      Zero_A    : constant Single_Acceleration := 0.0 * Single_Meter_Acc;
      Zero_W    : constant Single_Angular_Velocity := 0.0 * Single_Turn_Rate;

      N  : constant Single_Axes.Vector := (1.0, 0.0, 0.0);
      P  : constant Single_Positions.Vector := (Single_Meter, Zero_P, Zero_P);
      V  : constant Velocities.Vector := (Single_Meter_Rate, Zero_V, Zero_V);
      A  : constant Accelerations.Vector := (Single_Meter_Acc, Zero_A, Zero_A);
      W  : constant Rates.Vector := (Single_Turn_Rate, Zero_W, Zero_W);
      RN : constant Single_Axes.Vector := Quarter_Z * N;
      RP : constant Single_Positions.Vector := Quarter_Z * P;
      RV : constant Velocities.Vector := Quarter_Z * V;
      RA : constant Accelerations.Vector := Quarter_Z * A;
      RW : constant Rates.Vector := Quarter_Z * W;
   begin
      Assert (RN (0) = 0.0 and then RN (1) = 1.0, "direction");
      Assert (RP (0) = Zero_P and then RP (1) = Single_Meter, "position");
      Assert (RV (1) = Single_Meter_Rate, "velocity");
      Assert (RA (1) = Single_Meter_Acc, "acceleration");
      Assert (RW (1) = Single_Turn_Rate, "angular velocity");
   end Quantities_Keep_Type;

   --  Purpose: the same quantities in the MKS system, rotated by both a DCM
   --  and a quaternion, agree and keep their dimensions.
   procedure Mks_Quantities (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
      use Mks_Single;
      package Velocities is new OpenCV.Core.Vectors (Speed, 3);
      package Accelerations is new OpenCV.Core.Vectors (Mks_Acceleration, 3);
      package Rates is new OpenCV.Core.Vectors (Mks_Angular_Velocity, 3);
      package Attitude is new
        OpenCV.Core.Generic_Quaternions (Mks_Type, SM_DCM, SM_Axes);
      package Turns is new Attitude.Angles (Angle, SM_Triples, rad);
      package Turn_V is new Attitude.Rotations (Velocities);
      package Turn_A is new Attitude.Rotations (Accelerations);
      package Turn_W is new Attitude.Rotations (Rates);
      package Mul_V is new
        OpenCV.Core.Generic_Matrix_Vector_Products
          (Mks_Type,
           SM_DCM,
           Velocities);
      package Mul_A is new
        OpenCV.Core.Generic_Matrix_Vector_Products
          (Mks_Type,
           SM_DCM,
           Accelerations);
      package Mul_W is new
        OpenCV.Core.Generic_Matrix_Vector_Products (Mks_Type, SM_DCM, Rates);
      Half_Pi : constant Angle := Mks_Type (Ada.Numerics.Pi / 2.0) * rad;
   begin
      if not Native_Quaternions then
         return;
      end if;
      declare
         Q  : constant Attitude.Quaternion :=
           Turns.From_Axis_Angle ((0.0, 0.0, 1.0), (Value => Half_Pi));
         R  : constant SM_DCM.Matrix := Attitude.To_Rotation_Matrix (Q);
         V  : constant Velocities.Vector :=
           (2.0 * m / s, 0.0 * m / s, 0.0 * m / s);
         A  : constant Accelerations.Vector :=
           (3.0 * m / (s * s), 0.0 * m / (s * s), 0.0 * m / (s * s));
         W  : constant Rates.Vector :=
           (4.0 * rad / s, 0.0 * rad / s, 0.0 * rad / s);
         V1 : constant Velocities.Vector := Mul_V.Multiply (R, V);
         V2 : constant Velocities.Vector := Turn_V.Rotate (Q, V);
         A1 : constant Accelerations.Vector := Mul_A.Multiply (R, A);
         A2 : constant Accelerations.Vector := Turn_A.Rotate (Q, A);
         W1 : constant Rates.Vector := Mul_W.Multiply (R, W);
         W2 : constant Rates.Vector := Turn_W.Rotate (Q, W);
      begin
         for I in 0 .. 2 loop
            Assert
              (abs (Float (V1 (I)) - Float (V2 (I))) <= 1.0E-6, "MKS speed");
            Assert
              (abs (Float (A1 (I)) - Float (A2 (I))) <= 1.0E-6, "MKS accel");
            Assert
              (abs (Float (W1 (I)) - Float (W2 (I))) <= 1.0E-6, "MKS rate");
         end loop;
         Assert (abs (Float (V1 (1)) - 2.0) <= 1.0E-6, "MKS speed turned");
         Assert (abs (Float (A1 (1)) - 3.0) <= 1.0E-6, "MKS accel turned");
         Assert (abs (Float (W1 (1)) - 4.0) <= 1.0E-6, "MKS rate turned");
      end;
   end Mks_Quantities;

   function Suite return AUnit.Test_Suites.Access_Test_Suite is
      procedure Add (Name : String; Method : Caller.Test_Method) is
      begin
         Result.Add_Test
           (Caller.Create ("Dimensional rotation: " & Name, Method));
      end Add;
   begin
      Add ("custom dimension systems", Custom_Dimension_Systems'Access);
      Add ("MKS dimension system", Mks_Dimension_System'Access);
      Add ("ordinary derived types", Ordinary_Derived_Types'Access);
      Add ("quantities keep type", Quantities_Keep_Type'Access);
      Add ("MKS quantities", Mks_Quantities'Access);
      return Result'Access;
   end Suite;
end Dimensional_Rotation_Tests;
