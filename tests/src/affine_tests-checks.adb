with Ada.Numerics;
with Ada.Numerics.Long_Elementary_Functions;
with AUnit.Assertions; use AUnit.Assertions;
with Mat_Test_Support; use Mat_Test_Support;

package body Affine_Tests.Checks is

   --  NaN and infinities are passed deliberately; see Quaternion_Tests.
   pragma Suppress (Validity_Check);

   use type V.Vector;
   use type M3.Matrix;
   use type M4.Matrix;

   Half_Pi : constant Real := Real (Ada.Numerics.Pi / 2.0);

   Zero : constant V.Vector := (0.0, 0.0, 0.0);
   X    : constant V.Vector := (1.0, 0.0, 0.0);
   Y    : constant V.Vector := (0.0, 1.0, 0.0);
   Z    : constant V.Vector := (0.0, 0.0, 1.0);

   I3 : constant M3.Matrix :=
     ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0));
   I4 : constant M4.Matrix :=
     ((1.0, 0.0, 0.0, 0.0),
      (0.0, 1.0, 0.0, 0.0),
      (0.0, 0.0, 1.0, 0.0),
      (0.0, 0.0, 0.0, 1.0));

   --  +90 degrees about Z acting on column vectors.
   Turn_Z : constant M3.Matrix :=
     ((0.0, -1.0, 0.0), (1.0, 0.0, 0.0), (0.0, 0.0, 1.0));

   --  Nonuniform scale with shear; not a rotation.
   General : constant M3.Matrix :=
     ((2.0, 1.0, 0.0), (0.0, 3.0, 0.0), (0.0, 0.0, 4.0));

   function Close (Left, Right : V.Vector) return Boolean
   is (for all I in Left'Range =>
         abs (Long_Float (Left (I)) - Long_Float (Right (I))) <= Tolerance);

   function Close (Left, Right : M3.Matrix) return Boolean
   is (for all R in Left'Range (1) =>
         (for all C in Left'Range (2) =>
            abs (Long_Float (Left (R, C)) - Long_Float (Right (R, C)))
            <= Tolerance));

   function Close (Left, Right : M4.Matrix) return Boolean
   is (for all R in Left'Range (1) =>
         (for all C in Left'Range (2) =>
            abs (Long_Float (Left (R, C)) - Long_Float (Right (R, C)))
            <= Tolerance));

   procedure Check (Value : Boolean; Message : String) is
   begin
      Assert (Value, Real'Digits'Image & " digits: " & Message);
   end Check;

   function Diagonal (A, B, C : Real) return M3.Matrix
   is ((A, 0.0, 0.0), (0.0, B, 0.0), (0.0, 0.0, C));

   procedure Check_Inverse_Raises
     (Transform : Affine; Limit : Real; Message : String)
   is
      procedure Attempt is
         Ignored : constant Affine := Inverse (Transform, Limit);
      begin
         null;
      end Attempt;
   begin
      Assert_Raises_OpenCV_Error (Attempt'Access, Message);
   end Check_Inverse_Raises;

   --  A default object and Identity are the same exact identity, which is a
   --  two-sided unit of composition.
   procedure Identity_And_Defaults is
      --  Deliberately never assigned: the default value is under test.
      Default : Affine;
      pragma Warnings (Off, Default);
      Sample  : constant Affine := From_Linear (General, (1.0, 2.0, 3.0));
      P       : constant V.Vector := (7.0, -8.0, 9.0);
   begin
      Check (To_Matrix (Default) = I4, "default value is the identity");
      Check (To_Matrix (Identity) = I4, "native identity");
      Check (Linear_Part (Identity) = I3, "identity linear part");
      Check (Translation (Identity) = Zero, "identity translation");
      Check (Transform_Point (Identity, P) = P, "identity point");
      Check (To_Matrix (Identity * Sample) = To_Matrix (Sample), "I * T");
      Check (To_Matrix (Sample * Identity) = To_Matrix (Sample), "T * I");
      Check (Is_Rigid (Identity, 0.0), "identity is exactly rigid");
   end Identity_And_Defaults;

   --  (Row, Column) layout: linear part in the upper left, translation in
   --  column 3, and extraction returns exactly what was stored.
   procedure Matrix_Layout_And_Extraction is
      Matrix : constant M4.Matrix :=
        ((1.0, 2.0, 3.0, 4.0),
         (5.0, 6.0, 7.0, 8.0),
         (9.0, 10.0, 11.0, 12.0),
         (0.0, 0.0, 0.0, 1.0));
      T      : constant Affine := From_Matrix (Matrix);
      L      : constant M3.Matrix :=
        ((1.0, 2.0, 3.0), (5.0, 6.0, 7.0), (9.0, 10.0, 11.0));
      Copy   : Affine;
   begin
      Check (To_Matrix (T) = Matrix, "matrix round trip");
      Check (Linear_Part (T) = L, "linear part");
      Check (Translation (T) = (4.0, 8.0, 12.0), "translation column");
      Check
        (To_Matrix (From_Linear (L, (4.0, 8.0, 12.0))) = Matrix,
         "from linear and translation");
      Check (Transform_Point (T, X) = (5.0, 13.0, 21.0), "row times column");
      Copy := T;
      Copy := Translate (Copy, (1.0, 1.0, 1.0));
      Check (To_Matrix (T) = Matrix, "values have copy semantics");
      Check (To_Matrix (Copy) /= Matrix, "the copy changed");
   end Matrix_Layout_And_Extraction;

   --  Translation moves positions and leaves directions unchanged.
   procedure Pure_Translation is
      T : constant Affine := From_Linear (I3, (1.0, 2.0, 3.0));
   begin
      Check
        (Transform_Point (T, (10.0, 20.0, 30.0)) = (11.0, 22.0, 33.0),
         "point is translated");
      Check (Transform_Point (T, Zero) = Translation (T), "origin maps to t");
      Check
        (Transform_Vector (T, (10.0, 20.0, 30.0)) = (10.0, 20.0, 30.0),
         "direction ignores translation");
      Check
        (To_Matrix (From_Rotation_Vector (Zero, (1.0, 2.0, 3.0)))
         = To_Matrix (T),
         "zero rotation vector gives a pure translation");
      Check (Is_Rigid (T, Rigid_Tolerance), "translation is rigid");
   end Pure_Translation;

   --  Right-handed active rotations about each axis, including a tiny angle.
   procedure Pure_Rotation is
      About_X : constant Affine :=
        From_Rotation_Vector ((Half_Pi, 0.0, 0.0), Zero);
      About_Y : constant Affine :=
        From_Rotation_Vector ((0.0, Half_Pi, 0.0), Zero);
      About_Z : constant Affine :=
        From_Rotation_Vector ((0.0, 0.0, Half_Pi), Zero);
      Tiny    : constant Real := 1.0E-10;
      Small   : constant M3.Matrix :=
        Linear_Part (From_Rotation_Vector ((0.0, 0.0, Tiny), Zero));
   begin
      Check (Close (Transform_Point (About_X, Y), Z), "X: Y to Z");
      Check (Close (Transform_Point (About_Y, Z), X), "Y: Z to X");
      Check (Close (Transform_Point (About_Z, X), Y), "Z: X to Y");
      Check (Close (Linear_Part (About_Z), Turn_Z), "Z rotation matrix");
      Check (Translation (About_Z) = Zero, "no translation");
      Check
        (Transform_Vector (About_Z, X) = Transform_Point (About_Z, X),
         "point and direction agree without translation");
      Check
        (Small (1, 0) = Tiny and then Small (0, 1) = -Tiny,
         "a tiny rotation is preserved");
      Check (Is_Rigid (About_X, Rigid_Tolerance), "rotation is rigid");
   end Pure_Rotation;

   --  Rotation precedes translation; Rotate and Translate act afterwards in
   --  the destination frame.
   procedure Combined_And_Operations is
      Both          : constant Affine :=
        From_Rotation_Vector ((0.0, 0.0, Half_Pi), (5.0, 0.0, 0.0));
      Shift         : constant Affine := From_Linear (I3, X);
      Turned        : constant Affine := Rotate (Shift, (0.0, 0.0, Half_Pi));
      By_M          : constant Affine := Rotate_By_Matrix (Shift, Turn_Z);
      Moved         : constant Affine := Translate (Both, (1.0, 2.0, 3.0));
      Generic_Value : constant Affine :=
        From_Linear (General, (1.0, 2.0, 3.0));
   begin
      Check
        (Close (Transform_Point (Both, X), (5.0, 1.0, 0.0)), "rotate, move");
      Check (Close (Linear_Part (Turned), Turn_Z), "rotated linear part");
      Check (Close (Translation (Turned), Y), "rotation also rotates t");
      Check
        (To_Matrix (By_M) = To_Matrix (From_Linear (Turn_Z, Y)), "by matrix");
      Check (Translation (Moved) = (6.0, 2.0, 3.0), "translate adds");
      Check (Linear_Part (Moved) = Linear_Part (Both), "translate keeps L");
      Check
        (Close
           (Transform_Point (Rotate (Generic_Value, (0.0, 0.0, Half_Pi)), X),
            (-2.0, 3.0, 3.0)),
         "rotating a general transformation");
   end Combined_And_Operations;

   --  A * B applies B first, Compose names the application order, and the
   --  two orders differ for rigid and for scaling transformations.
   procedure Composition_Order is
      Shift : constant Affine := From_Linear (I3, (1.0, 2.0, 3.0));
      Turn  : constant Affine := From_Linear (Turn_Z, Zero);
      Scale : constant Affine := From_Linear (Diagonal (2.0, 1.0, 1.0), Zero);
   begin
      Check
        (Transform_Point (Shift * Turn, X) = (1.0, 3.0, 3.0),
         "Shift * Turn turns first");
      Check
        (Transform_Point (Turn * Shift, X) = (-2.0, 2.0, 3.0),
         "Turn * Shift shifts first");
      Check
        (To_Matrix (Compose (First => Turn, Second => Shift))
         = To_Matrix (Shift * Turn),
         "Compose (First, Second) = Second * First");
      Check (To_Matrix (Shift * Turn) /= To_Matrix (Turn * Shift), "order");
      Check (Transform_Point (Scale * Turn, X) = Y, "scale after turn");
      Check
        (Transform_Point (Turn * Scale, X) = (0.0, 2.0, 0.0),
         "turn after scale");
      Check
        (Transform_Point (Shift * Turn, Y)
         = Transform_Point (Shift, Transform_Point (Turn, Y)),
         "composition agrees with successive application");
   end Composition_Order;

   --  Inverse undoes both the linear part and the translation, for rigid,
   --  general and far-translated transformations.
   procedure Inverse_Round_Trips is
      Both      : constant Affine := From_Linear (Turn_Z, (5.0, 0.0, 0.0));
      Back      : constant Affine := Inverse (Both, Singular_Tolerance);
      Sample    : constant Affine := From_Linear (General, (1.0, -2.0, 3.0));
      Undo      : constant Affine := Inverse (Sample, Singular_Tolerance);
      Distant   : constant Affine := From_Linear (I3, (1.0E+8, 0.0, 0.0));
      Far       : constant Affine := Inverse (Distant, Singular_Tolerance);
      P         : constant V.Vector := (3.0, -2.0, 5.0);
      Turn_Back : constant M3.Matrix :=
        ((0.0, 1.0, 0.0), (-1.0, 0.0, 0.0), (0.0, 0.0, 1.0));
   begin
      Check (Close (Linear_Part (Back), Turn_Back), "rigid inverse is R^T");
      Check (Close (Translation (Back), (0.0, 5.0, 0.0)), "-R^T t");
      Check (Is_Rigid (Back, Rigid_Tolerance), "rigid inverse stays rigid");
      Check (Close (To_Matrix (Undo * Sample), I4), "left inverse");
      Check (Close (To_Matrix (Sample * Undo), I4), "right inverse");
      Check
        (Close (Transform_Point (Undo, Transform_Point (Sample, P)), P),
         "point round trip");
      Check
        (Translation (Far) = (-1.0E+8, 0.0, 0.0)
         and then Linear_Part (Far) = I3,
         "large translation inverts exactly");
      Check (To_Matrix (Far) (3, 3) = 1.0, "affine row is kept");
   end Inverse_Round_Trips;

   --  Non-uniform scale, shear and reflection are valid general transforms
   --  and are never reported as rigid.
   procedure Scaling_And_Shear is
      Scale   : constant Affine :=
        From_Linear (Diagonal (2.0, 3.0, 4.0), Zero);
      Shear   : constant Affine :=
        From_Linear
          (((1.0, 0.5, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0)), Zero);
      Mirror  : constant Affine :=
        From_Linear (Diagonal (-1.0, 1.0, 1.0), Zero);
      Uniform : constant Affine :=
        From_Linear (Diagonal (2.0, 2.0, 2.0), Zero);
      Huge    : constant Affine :=
        From_Linear (Diagonal (Big, Big, Big), Zero);
      One     : constant V.Vector := (1.0, 1.0, 1.0);
   begin
      Check (Transform_Point (Scale, One) = (2.0, 3.0, 4.0), "scale");
      Check (Transform_Point (Shear, One) = (1.5, 1.0, 1.0), "shear");
      Check (Linear_Part (Shear) (0, 1) = 0.5, "shear is preserved");
      Check (Transform_Point (Mirror, X) = (-1.0, 0.0, 0.0), "reflection");
      Check (not Is_Rigid (Scale, Rigid_Tolerance), "scale is not rigid");
      Check (not Is_Rigid (Shear, Rigid_Tolerance), "shear is not rigid");
      Check (not Is_Rigid (Mirror, Rigid_Tolerance), "mirror is not rigid");
      Check (not Is_Rigid (Uniform, 1.0), "uniform scale is not rigid");
      Check (not Is_Rigid (Huge, 1.0), "huge scale does not overflow");
      Check
        (Close
           (Transform_Point (Inverse (Shear, Singular_Tolerance), One),
            (0.5, 1.0, 1.0)),
         "shear inverse");
   end Scaling_And_Shear;

   --  Singular linear parts construct, compose and map points; only Inverse
   --  rejects them.
   procedure Singular_Transforms is
      Flat      : constant Affine :=
        From_Linear (Diagonal (1.0, 1.0, 0.0), (1.0, 2.0, 3.0));
      Deficient : constant Affine :=
        From_Linear
          (((1.0, 2.0, 3.0), (4.0, 5.0, 6.0), (7.0, 8.0, 9.0)), Zero);
      Null_Map  : constant Affine :=
        From_Linear (Diagonal (0.0, 0.0, 0.0), (1.0, 2.0, 3.0));
      Combined  : constant Affine := Flat * Flat;
   begin
      Check
        (Transform_Point (Flat, (4.0, 5.0, 6.0)) = (5.0, 7.0, 3.0),
         "projection onto a plane");
      Check (Translation (Combined) = (2.0, 4.0, 3.0), "composition works");
      Check (not Is_Rigid (Flat, Rigid_Tolerance), "singular is not rigid");
      Check_Inverse_Raises (Flat, Singular_Tolerance, "rank 2");
      Check_Inverse_Raises (Flat, 0.0, "rank 2 with zero tolerance");
      Check_Inverse_Raises (Deficient, Singular_Tolerance, "dependent rows");
      Check_Inverse_Raises (Null_Map, 0.0, "zero linear part");
   end Singular_Transforms;

   --  The conditioning limit and the native pivot floor behave as
   --  documented on both sides of each threshold.
   procedure Near_Singular is
      Single          : constant Boolean := Real'Digits < 10;
      Good            : constant Real := (if Single then 1.0E-5 else 1.0E-10);
      Bad             : constant Real := (if Single then 1.0E-7 else 1.0E-13);
      Floor           : constant Real := (if Single then 1.0E-7 else 1.0E-15);
      Small           : constant Real := (if Single then 1.0E-3 else 1.0E-8);
      Usable          : constant Affine :=
        From_Linear (Diagonal (1.0, 1.0, Good), (1.0, 2.0, 3.0));
      Close_To_Rank_2 : constant Affine :=
        From_Linear (Diagonal (1.0, 1.0, Bad), Zero);
      Uniformly_Small : constant Affine :=
        From_Linear (Diagonal (Small, Small, Small), Zero);
      Below_Floor     : constant Affine :=
        From_Linear (Diagonal (Floor, Floor, Floor), Zero);
      Inverted        : constant Affine :=
        Inverse (Usable, Singular_Tolerance);
      Scaled          : constant Affine :=
        Inverse (Uniformly_Small, Singular_Tolerance);
   begin
      Check
        (abs (Long_Float (Linear_Part (Inverted) (2, 2))
              * Long_Float (Good)
              - 1.0)
         <= Tolerance,
         "ill-conditioned but accepted");
      Check_Inverse_Raises (Close_To_Rank_2, Singular_Tolerance, "limit");
      Check_Inverse_Raises (Usable, 0.5, "caller tightens the limit");
      Check
        (abs (Long_Float (Linear_Part (Scaled) (0, 0))
              * Long_Float (Small)
              - 1.0)
         <= Tolerance,
         "uniform small scale is well conditioned");
      Check_Inverse_Raises (Below_Floor, 0.0, "native pivot floor");
   end Near_Singular;

   --  Quaternion, rotation-vector and matrix constructions of one rotation
   --  agree; without native quaternions only the quaternion entry points
   --  fail.
   procedure Quaternion_Consistency (Available : Boolean) is
      Offset : constant V.Vector := (1.0, 2.0, 3.0);
   begin
      if not Available then
         declare
            Value : Quaternion;
            pragma Warnings (Off, Value);
            procedure Construct is
               Ignored : constant Affine := From_Quaternion (Value, Offset);
            begin
               null;
            end Construct;
            procedure Turn is
               Ignored : constant Affine :=
                 Rotate_By_Quaternion (Identity, Value);
            begin
               null;
            end Turn;
         begin
            Assert_Raises_OpenCV_Error (Construct'Access, "From_Quaternion");
            Assert_Raises_OpenCV_Error (Turn'Access, "Rotate_By_Quaternion");
         end;
         return;
      end if;

      declare
         --  Native toRotMat3x3 would silently yield the identity for both.
         --  A representable norm keeps its rotation (CORE-QUAT-001-R1); an
         --  unrepresentable norm is still rejected.
         Turned : constant Affine :=
           From_Quaternion (Huge_Quaternion, Offset);

         procedure Excessive_Construct is
            Ignored : constant Affine :=
              From_Quaternion (Excessive_Quaternion, Offset);
         begin
            null;
         end Excessive_Construct;
         procedure Excessive_Turn is
            Ignored : constant Affine :=
              Rotate_By_Quaternion (Identity, Excessive_Quaternion);
         begin
            null;
         end Excessive_Turn;
      begin
         Check
           (Close (Linear_Part (Turned), Turn_Z)
            and then Translation (Turned) = Offset,
            "huge quaternion keeps its rotation");
         Check
           (Close
              (Linear_Part
                 (Rotate_By_Quaternion (Identity, Huge_Quaternion)),
               Turn_Z),
            "huge quaternion turn");
         Assert_Raises_OpenCV_Error
           (Excessive_Construct'Access, "norm overflow");
         Assert_Raises_OpenCV_Error
           (Excessive_Turn'Access, "norm overflow turn");
      end;

      declare
         Unit   : constant Real :=
           Real (1.0 / Ada.Numerics.Long_Elementary_Functions.Sqrt (14.0));
         Angle  : constant Real := 0.7;
         Value  : constant Quaternion :=
           From_Axis_Angle ((1.0, 2.0, 3.0), Angle);
         Vector : constant V.Vector :=
           (Unit * Angle, 2.0 * Unit * Angle, 3.0 * Unit * Angle);
         T      : constant Affine := From_Quaternion (Value, Offset);
         R      : constant Affine := From_Rotation_Vector (Vector, Offset);
         P      : constant V.Vector := (-4.0, 5.0, 6.0);
         Moved  : constant V.Vector := Quaternion_Rotate (Value, P);
         Start  : constant Affine := From_Linear (General, Offset);
      begin
         Check (Close (To_Matrix (T), To_Matrix (R)), "rotation vector");
         Check
           (Close
              (Transform_Point (T, P),
               (Moved (0) + 1.0, Moved (1) + 2.0, Moved (2) + 3.0)),
            "point = rotate then translate");
         Check
           (To_Matrix (From_Quaternion (-Value, Offset)) = To_Matrix (T),
            "q and -q give one transformation");
         Check
           (Same_Rotation (From_Rotation_Matrix (Linear_Part (T)), Value),
            "matrix back to quaternion");
         Check
           (To_Matrix (Rotate_By_Quaternion (Start, Value))
            = To_Matrix (Rotate_By_Matrix (Start, Linear_Part (T))),
            "Rotate_By_Quaternion matches Rotate_By_Matrix");
         Check
           (Close
              (To_Matrix (Rotate_By_Quaternion (Start, Value)),
               To_Matrix (Rotate (Start, Vector))),
            "Rotate_By_Quaternion matches Rotate");
         Check (Is_Rigid (T, Rigid_Tolerance), "quaternion result is rigid");
      end;
   end Quaternion_Consistency;

   --  NaN, infinity, overflow, projective rows, non-rotations and invalid
   --  tolerances are OpenCV_Error, never a non-finite value.
   procedure Non_Finite_And_Invalid is
      Bad_V : constant V.Vector := (NaN, 0.0, 0.0);
      Inf_V : constant V.Vector := (0.0, Infinity, 0.0);
      Big_V : constant V.Vector := (Big, Big, Big);
      Huge  : constant Affine := From_Linear (Diagonal (Big, Big, Big), Big_V);

      procedure Raises (Attempt : not null access procedure; Name : String) is
      begin
         Assert_Raises_OpenCV_Error (Attempt, Name);
      end Raises;

      procedure Matrix_Case (Row, Column : M4.Row_Index; Element : Real) is
         Matrix : M4.Matrix := I4;
         procedure Attempt is
            Ignored : constant Affine := From_Matrix (Matrix);
         begin
            null;
         end Attempt;
      begin
         Matrix (Row, Column) := Element;
         Raises (Attempt'Access, "matrix" & Row'Image & Column'Image);
      end Matrix_Case;

      procedure NaN_Linear is
         Ignored : constant Affine :=
           From_Linear (Diagonal (1.0, NaN, 1.0), Zero);
      begin
         null;
      end NaN_Linear;
      procedure Inf_Offset is
         Ignored : constant Affine := From_Linear (I3, Inf_V);
      begin
         null;
      end Inf_Offset;
      procedure NaN_Rotation is
         Ignored : constant Affine := From_Rotation_Vector (Bad_V, Zero);
      begin
         null;
      end NaN_Rotation;
      procedure Overflow_Angle is
         Ignored : constant Affine := From_Rotation_Vector (Big_V, Zero);
      begin
         null;
      end Overflow_Angle;
      procedure NaN_Point is
         Ignored : constant V.Vector := Transform_Point (Identity, Bad_V);
      begin
         null;
      end NaN_Point;
      procedure Inf_Direction is
         Ignored : constant V.Vector := Transform_Vector (Identity, Inf_V);
      begin
         null;
      end Inf_Direction;
      procedure NaN_Rotate is
         Ignored : constant Affine := Rotate (Identity, Bad_V);
      begin
         null;
      end NaN_Rotate;
      procedure Inf_Translate is
         Ignored : constant Affine := Translate (Identity, Inf_V);
      begin
         null;
      end Inf_Translate;
      procedure Scaled_Rotation is
         Ignored : constant Affine :=
           Rotate_By_Matrix (Identity, Diagonal (2.0, 2.0, 2.0));
      begin
         null;
      end Scaled_Rotation;
      procedure Mirrored_Rotation is
         Ignored : constant Affine :=
           Rotate_By_Matrix (Identity, Diagonal (-1.0, 1.0, 1.0));
      begin
         null;
      end Mirrored_Rotation;
      procedure Overflow_Product is
         Ignored : constant Affine := Huge * Huge;
      begin
         null;
      end Overflow_Product;
      procedure Overflow_Point is
         Ignored : constant V.Vector := Transform_Point (Huge, Big_V);
      begin
         null;
      end Overflow_Point;
      procedure Overflow_Inverse is
         Ignored : constant Affine :=
           Inverse
             (From_Linear (Diagonal (1.0E-3, 1.0E-3, 1.0E-3), Big_V),
              Singular_Tolerance);
      begin
         null;
      end Overflow_Inverse;
      procedure NaN_Rigid is
         Ignored : constant Boolean := Is_Rigid (Identity, NaN);
      begin
         null;
      end NaN_Rigid;
      procedure Negative_Rigid is
         Ignored : constant Boolean := Is_Rigid (Identity, -1.0);
      begin
         null;
      end Negative_Rigid;
   begin
      Matrix_Case (0, 0, NaN);
      Matrix_Case (2, 3, Infinity);
      Matrix_Case (3, 0, 1.0);
      Matrix_Case (3, 1, 1.0);
      Matrix_Case (3, 2, 1.0E-20);
      Matrix_Case (3, 3, 2.0);
      Matrix_Case (3, 3, NaN);
      Raises (NaN_Linear'Access, "NaN linear part");
      Raises (Inf_Offset'Access, "infinite translation");
      Raises (NaN_Rotation'Access, "NaN rotation vector");
      --  Native evaluates the angle in binary64, so only binary64 rotation
      --  vectors can overflow it.
      if Real'Digits > 10 then
         Raises (Overflow_Angle'Access, "overflowing rotation angle");
      end if;
      Raises (NaN_Point'Access, "NaN point");
      Raises (Inf_Direction'Access, "infinite direction");
      Raises (NaN_Rotate'Access, "NaN rotation");
      Raises (Inf_Translate'Access, "infinite offset");
      Raises (Scaled_Rotation'Access, "scale as rotation");
      Raises (Mirrored_Rotation'Access, "reflection as rotation");
      Raises (Overflow_Product'Access, "overflowing composition");
      Raises (Overflow_Point'Access, "overflowing point");
      Raises (Overflow_Inverse'Access, "overflowing inverse");
      Raises (NaN_Rigid'Access, "NaN rigid tolerance");
      Raises (Negative_Rigid'Access, "negative rigid tolerance");
      Check_Inverse_Raises (Identity, -1.0, "negative singular tolerance");
      Check_Inverse_Raises (Identity, 2.0, "singular tolerance above 1");
      Check_Inverse_Raises (Identity, NaN, "NaN singular tolerance");
   end Non_Finite_And_Invalid;

end Affine_Tests.Checks;
