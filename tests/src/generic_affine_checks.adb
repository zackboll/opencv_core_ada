with AUnit.Assertions;    use AUnit.Assertions;
with Ada.IO_Exceptions;
with Ada.Streams;         use Ada.Streams;
with Ada.Unchecked_Conversion;
with OpenCV.Core.Generic_Affine_Transforms;
with OpenCV.Core.Generic_Matrix_Vector_Products;
with OpenCV.Core.Generic_Quaternions;
with Stream_Test_Support; use Stream_Test_Support;

package body Generic_Affine_Checks is

   --  NaN and infinities are passed to the public API deliberately.
   pragma Suppress (Validity_Check);

   package Attitude is new OpenCV.Core.Generic_Quaternions (Real, M3, V3);
   package Products is new
     OpenCV.Core.Generic_Matrix_Vector_Products (Real, M3, V3);
   package Poses is new
     OpenCV.Core.Generic_Affine_Transforms
       (Real,
        M3,
        V3,
        Attitude,
        V3,
        Products);
   package M4 is new OpenCV.Core.Fixed_Matrices (Real, 4, 4);
   package Unit_Matrices is new Poses.Homogeneous (M4, (others => 1.0));

   use type M3.Matrix;
   use type V3.Vector;
   use type Poses.Transform;
   use type Attitude.Tolerance_Value;

   --  The values assigned by the rejected calls are never needed.
   pragma Warnings (Off, "variable ""*"" is assigned but never read");

   function To_Real is new Ada.Unchecked_Conversion (Bits, Real);

   Single : constant Boolean := Real'Machine_Mantissa = 24;
   Close  : constant Long_Float := (if Single then 1.0E-5 else 1.0E-12);

   Level   : constant M3.Matrix :=
     ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0));
   About_Z : constant M3.Matrix :=
     ((0.0, -1.0, 0.0), (1.0, 0.0, 0.0), (0.0, 0.0, 1.0));
   About_X : constant M3.Matrix :=
     ((1.0, 0.0, 0.0), (0.0, 0.0, -1.0), (0.0, 1.0, 0.0));
   --  Scale and shear; not rigid, well conditioned.
   Skew    : constant M3.Matrix :=
     ((2.0, 0.5, 0.0), (0.0, 4.0, 0.0), (0.25, 0.0, 0.5));
   Offset  : constant V3.Vector := (1.0, -2.0, 3.0);
   Point   : constant V3.Vector := (0.5, 4.0, -1.5);

   procedure Expect
     (Actual, Expected : V3.Vector;
      What             : String;
      Within           : Long_Float := Close) is
   begin
      for I in V3.Component_Index loop
         Assert
           (abs (Long_Float (Actual (I)) - Long_Float (Expected (I)))
            <= Within * Long_Float'Max (1.0, abs Long_Float (Expected (I))),
            Label & " " & What & Actual (I)'Image & Expected (I)'Image);
      end loop;
   end Expect;

   procedure Expect_Matrix (Actual, Expected : M3.Matrix; What : String) is
   begin
      for Row in M3.Row_Index loop
         for Column in M3.Column_Index loop
            Assert
              (abs (Long_Float (Actual (Row, Column))
                    - Long_Float (Expected (Row, Column)))
               <= Close,
               Label & " " & What & Actual (Row, Column)'Image);
         end loop;
      end loop;
   end Expect_Matrix;

   --  Purpose: the generic operations agree with the existing API; the
   --  linear parts, which are native in both, agree exactly.
   procedure Existing_API_Parity (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
      A  : constant Poses.Transform := Poses.From_Linear (Skew, Offset);
      B  : constant Poses.Transform := Poses.From_Linear (About_Z, Point);
      NA : constant Native_Affine := Native_From_Linear (Skew, Offset);
      NB : constant Native_Affine := Native_From_Linear (About_Z, Point);
      AB : constant Poses.Transform := A * B;
      NC : constant Native_Affine := Native_Multiply (NA, NB);
      AI : constant Poses.Transform := Poses.Inverse (A);
      NI : constant Native_Affine := Native_Inverse (NA);
   begin
      Assert (Poses.Linear_Part (A) = Native_Linear (NA), Label & " linear");
      Assert
        (Poses.Translation (A) = Native_Translation (NA),
         Label & " translation");
      Assert (Poses.Linear_Part (AB) = Native_Linear (NC), Label & " product");
      Expect
        (Poses.Translation (AB), Native_Translation (NC), "product offset");
      Assert (Poses.Linear_Part (AI) = Native_Linear (NI), Label & " inverse");
      Expect
        (Poses.Translation (AI), Native_Translation (NI), "inverse offset");
      Expect
        (Poses.Transform_Point (A, Point), Native_Point (NA, Point), "point");
      Expect
        (Poses.Transform_Vector (A, Point),
         Native_Direction (NA, Point),
         "direction");
   end Existing_API_Parity;

   procedure Compositions_And_Inverses (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
      A : constant Poses.Transform :=
        Poses.From_Rotation_Matrix (About_Z, (1.0, 0.0, 0.0));
      B : constant Poses.Transform :=
        Poses.From_Rotation_Matrix (About_X, (0.0, 2.0, 0.0));
      G : constant Poses.Transform := Poses.From_Linear (Skew, Offset);
      D : Poses.Transform;

      Values : constant array (1 .. 3) of Poses.Transform := (A * B, G, A * G);
   begin
      Assert (D = Poses.Identity, Label & " default is identity");
      Assert (Poses.Linear_Part (D) = Level, Label & " identity linear");
      Assert
        (Poses.Translation (D) = (0.0, 0.0, 0.0), Label & " identity offset");
      Assert (A * B /= B * A, Label & " composition order matters");
      Assert (Poses.Compose (B, A) = A * B, Label & " Compose");
      Expect
        (Poses.Transform_Point (A * B, Point),
         Poses.Transform_Point (A, Poses.Transform_Point (B, Point)),
         "composition of positions");
      Expect
        (Poses.Transform_Vector (A * B, Point),
         Poses.Transform_Vector (A, Poses.Transform_Vector (B, Point)),
         "composition of directions");
      for Value of Values loop
         declare
            Back : constant Poses.Transform := Poses.Inverse (Value);
         begin
            Expect
              (Poses.Transform_Point
                 (Back, Poses.Transform_Point (Value, Point)),
               Point,
               "inverse round trip",
               4.0 * Close);
            Expect_Matrix
              (Poses.Linear_Part (Value * Back), Level, "inverse linear");
            Expect
              (Poses.Translation (Back * Value),
               (0.0, 0.0, 0.0),
               "inverse offset",
               4.0 * Close);
         end;
      end loop;
      Assert (Poses.Is_Rigid (A * B), Label & " rigid product");
      Assert (Poses.Is_Rigid (Poses.Inverse (A)), Label & " rigid inverse");
      Assert (not Poses.Is_Rigid (G), Label & " skew is not rigid");
      Assert (Poses.Rotation_Matrix (A) = About_Z, Label & " extraction");
   end Compositions_And_Inverses;

   --  Purpose: DCM and quaternion construction give the same transformation,
   --  and rotation extraction returns the same orientation.
   procedure Quaternion_Interoperation (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
      General : constant Attitude.Quaternion := (0.9, -0.2, 0.3, 0.1);
      Huge_Q  : constant Attitude.Quaternion :=
        (Real'Last, 0.0, 0.0, Real'Last);

      procedure Too_Small is
         Ignored : constant Poses.Transform :=
           Poses.From_Quaternion ((others => 0.0), Offset);
      begin
         null;
      end Too_Small;

      procedure Norm_Overflows is
         Ignored : constant Poses.Transform :=
           Poses.From_Quaternion (Huge_Q, Offset);
      begin
         null;
      end Norm_Overflows;

      procedure Unavailable is
         Ignored : constant Poses.Transform :=
           Poses.From_Quaternion (Attitude.Identity, Offset);
      begin
         null;
      end Unavailable;

      procedure No_Extraction is
         Ignored : constant Attitude.Quaternion :=
           Poses.To_Quaternion (Poses.Identity);
      begin
         null;
      end No_Extraction;
   begin
      if not Attitude.Is_Available then
         Assert_Raises_OpenCV_Error
           (Unavailable'Access, Label & " unavailable construction");
         Assert_Raises_OpenCV_Error
           (No_Extraction'Access, Label & " unavailable extraction");
         return;
      end if;
      declare
         R        : constant M3.Matrix :=
           Attitude.To_Rotation_Matrix (General);
         By_Quat  : constant Poses.Transform :=
           Poses.From_Quaternion (General, Offset);
         By_DCM   : constant Poses.Transform :=
           Poses.From_Rotation_Matrix (R, Offset);
         Negated  : constant Poses.Transform :=
           Poses.From_Quaternion ((-0.9, 0.2, -0.3, -0.1), Offset);
         Again    : constant Attitude.Quaternion :=
           Poses.To_Quaternion (By_DCM);
         Rotated  : constant V3.Vector := Attitude.Rotate (General, Point);
         Expected : V3.Vector;
      begin
         Assert (By_Quat = By_DCM, Label & " construction parity");
         Assert (Negated = By_Quat, Label & " Q and -Q");
         Assert
           (Attitude.Same_Rotation (Again, General),
            Label & " quaternion extraction");
         for I in V3.Component_Index loop
            Expected (I) := Rotated (I) + Offset (I);
         end loop;
         Expect
           (Poses.Transform_Point (By_Quat, Point), Expected, "rigid point");
         Expect
           (Poses.Transform_Vector (By_Quat, Point), Rotated, "rigid vector");
      end;
      Assert_Raises_OpenCV_Error (Too_Small'Access, Label & " zero norm");
      Assert_Raises_OpenCV_Error
        (Norm_Overflows'Access, Label & " norm overflow");
   end Quaternion_Interoperation;

   --  Purpose: large and small finite values work, and overflow is reported.
   procedure Extreme_Magnitudes (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
      Large  : constant Real := (if Single then 1.0E30 else 1.0E250);
      Small  : constant Real := (if Single then 1.0E-30 else 1.0E-250);
      Turn   : constant Poses.Transform :=
        Poses.From_Rotation_Matrix (About_Z, (Large, Small, -Large));
      Moved  : constant V3.Vector :=
        Poses.Transform_Point (Turn, (Small, Large, Large));
      Back   : constant Poses.Transform := Poses.Inverse (Turn);
      --  Well conditioned, with determinant far above the native LU floor.
      Wide   : constant Poses.Transform :=
        Poses.From_Linear
          (((Large, 0.0, 0.0), (0.0, Large, 0.0), (0.0, 0.0, Large)),
           (Large, 0.0, 0.0));
      Narrow : constant Poses.Transform := Poses.Inverse (Wide);
      Huge   : constant Poses.Transform :=
        Poses.From_Linear (Level, (Real'Last, 0.0, 0.0));
      Twice  : constant Poses.Transform :=
        Poses.From_Linear
          (((2.0, 0.0, 0.0), (0.0, 2.0, 0.0), (0.0, 0.0, 2.0)),
           (0.0, 0.0, 0.0));

      procedure Point_Overflows is
         Ignored : constant V3.Vector :=
           Poses.Transform_Point (Huge, (Real'Last, 0.0, 0.0));
      begin
         null;
      end Point_Overflows;

      procedure Product_Overflows is
         Ignored : constant Poses.Transform := Twice * Huge;
      begin
         null;
      end Product_Overflows;

      procedure Inverse_Overflows is
         Tiny_Scale : constant Poses.Transform :=
           Poses.From_Linear
             (((0.5, 0.0, 0.0), (0.0, 0.5, 0.0), (0.0, 0.0, 0.5)),
              (Real'Last, 0.0, 0.0));
         Ignored    : constant Poses.Transform := Poses.Inverse (Tiny_Scale);
      begin
         null;
      end Inverse_Overflows;
   begin
      Assert (Moved (0) = -Large + Large, Label & " cancellation");
      Assert (Moved (1) = Small + Small, Label & " tiny sum");
      Assert (Moved (2) = 0.0, Label & " large sum");
      Assert
        (Poses.Translation (Back) = (-Small, Large, Large),
         Label & " extreme inverse translation");
      Assert
        (abs (Long_Float (Poses.Translation (Narrow) (0)) + 1.0) <= Close,
         Label & " inverse of a large scale");
      Assert_Raises_OpenCV_Error
        (Point_Overflows'Access, Label & " point overflow");
      Assert_Raises_OpenCV_Error
        (Product_Overflows'Access, Label & " product overflow");
      Assert_Raises_OpenCV_Error
        (Inverse_Overflows'Access, Label & " inverse overflow");
   end Extreme_Magnitudes;

   function Tolerance_Of (Value : Real) return Attitude.Tolerance_Value
   is (Attitude.Tolerance_Value (Value));

   --  Purpose: non-finite, singular, non-rigid and out-of-range inputs raise
   --  OpenCV_Error, and singular values remain usable where documented.
   procedure Invalid_Inputs (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
      Bad      : constant array (1 .. 4) of Real :=
        (To_Real (Quiet_NaN),
         To_Real (Signalling_NaN),
         To_Real (Infinity),
         To_Real (Negative_Infinity));
      Flat     : constant M3.Matrix :=
        ((1.0, 2.0, 3.0), (2.0, 4.0, 6.0), (0.0, 1.0, 5.0));
      Stiff    : constant M3.Matrix :=
        ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0E-4));
      Mirror   : constant M3.Matrix :=
        ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, -1.0));
      Singular : constant Poses.Transform := Poses.From_Linear (Flat, Offset);
      Weak     : constant Poses.Transform := Poses.From_Linear (Stiff, Offset);
      Value    : Real := 0.0;
      Index    : Natural := 0;

      procedure Attempt is
         T : Poses.Transform;
         V : V3.Vector;
         B : Boolean;
         R : M3.Matrix;
         L : M3.Matrix := Level;
         P : V3.Vector := Offset;
      begin
         L (1, 2) := Value;
         P (1) := Value;
         case Index is
            when 1      =>
               T := Poses.From_Linear (L, Offset);

            when 2      =>
               T := Poses.From_Linear (Level, P);

            when 3      =>
               T := Poses.From_Rotation_Matrix (L, Offset);

            when 4      =>
               T := Poses.From_Rotation_Matrix (Level, P);

            when 5      =>
               V := Poses.Transform_Point (Poses.Identity, P);

            when 6      =>
               V := Poses.Transform_Vector (Poses.Identity, P);

            when 7      =>
               T := Poses.Inverse (Singular);

            when 8      =>
               T := Poses.Inverse (Singular, 0.0);

            when 9      =>
               T := Poses.Inverse (Weak, 0.01);

            when 10     =>
               T := Poses.Inverse (Poses.Identity, -0.5);

            when 11     =>
               B := Poses.Is_Rigid (Poses.Identity, 2.0);

            when 12     =>
               T := Poses.From_Rotation_Matrix (Mirror, Offset);

            when 13     =>
               R := Poses.Rotation_Matrix (Poses.From_Linear (Mirror, Offset));

            when 14     =>
               R := Poses.Rotation_Matrix (Weak);

            when 15     =>
               T :=
                 Poses.Inverse
                   (Poses.Identity, Tolerance_Of (To_Real (Quiet_NaN)));

            when 16     =>
               B :=
                 Poses.Is_Rigid
                   (Poses.Identity, Tolerance_Of (To_Real (Infinity)));

            when others =>
               raise Program_Error;
         end case;
      end Attempt;
   begin
      for Number of Bad loop
         Value := Number;
         for Case_Number in 1 .. 6 loop
            Index := Case_Number;
            Assert_Raises_OpenCV_Error
              (Attempt'Access, Label & " non-finite" & Case_Number'Image);
         end loop;
      end loop;
      Value := 0.0;
      for Case_Number in 7 .. 16 loop
         Index := Case_Number;
         Assert_Raises_OpenCV_Error
           (Attempt'Access, Label & " invalid" & Case_Number'Image);
      end loop;
      --  A singular linear part is otherwise valid, and a positive tolerance
      --  is not required to invert a badly scaled one.
      Assert
        (Poses.Linear_Part (Singular * Poses.Identity) = Flat,
         Label & " singular composes");
      Expect
        (Poses.Transform_Point (Singular, (1.0, 0.0, 0.0)),
         (2.0, 0.0, 3.0),
         "singular maps points");
      Assert
        (Poses.Linear_Part (Poses.Inverse (Weak, 0.0)) (2, 2) > 1.0E3,
         Label & " weak inverse without tolerance");
   end Invalid_Inputs;

   --  Purpose: the homogeneous matrix divides the translation by the unit and
   --  only the translation; invalid units and matrices are rejected.
   procedure Homogeneous_Conversion (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
      package Halves is new Poses.Homogeneous (M4, (others => 0.5));
      package Zero_Unit is new Poses.Homogeneous (M4, (others => 0.0));
      package Negative_Unit is new Poses.Homogeneous (M4, (others => -1.0));
      package Uneven_Unit is new Poses.Homogeneous (M4, (1.0, 1.0, 2.0));
      package Tiny_Unit is new
        Poses.Homogeneous (M4, (others => Real'Succ (0.0)));

      G      : constant Poses.Transform := Poses.From_Linear (Skew, Offset);
      Matrix : constant M4.Matrix := Unit_Matrices.To_Matrix (G);
      Halved : constant M4.Matrix := Halves.To_Matrix (G);
      Value  : M4.Matrix;
      Index  : Natural := 0;

      procedure Attempt is
         M : M4.Matrix;
         T : Poses.Transform;
      begin
         case Index is
            when 1      =>
               M := Zero_Unit.To_Matrix (G);

            when 2      =>
               T := Negative_Unit.From_Matrix (Matrix);

            when 3      =>
               M := Uneven_Unit.To_Matrix (G);

            when 4      =>
               M := Tiny_Unit.To_Matrix (G);

            when 5      =>
               T := Unit_Matrices.From_Matrix (Value);

            when others =>
               raise Program_Error;
         end case;
      end Attempt;
   begin
      for Row in M3.Row_Index loop
         for Column in M3.Column_Index loop
            Assert
              (Matrix (Row, Column) = Skew (Row, Column)
               and then Halved (Row, Column) = Skew (Row, Column),
               Label & " linear block");
         end loop;
         Assert (Matrix (Row, 3) = Offset (Row), Label & " unit column");
         Assert (Halved (Row, 3) = 2.0 * Offset (Row), Label & " half unit");
         Assert (Matrix (3, Row) = 0.0, Label & " last row");
      end loop;
      Assert (Matrix (3, 3) = 1.0, Label & " corner");
      Assert (Unit_Matrices.From_Matrix (Matrix) = G, Label & " round trip");
      Assert (Halves.From_Matrix (Halved) = G, Label & " half round trip");
      for Case_Number in 1 .. 4 loop
         Index := Case_Number;
         Assert_Raises_OpenCV_Error
           (Attempt'Access, Label & " unit" & Case_Number'Image);
      end loop;
      Index := 5;
      for Column in 0 .. 3 loop
         Value := Matrix;
         Value (3, Column) := 2.0;
         Assert_Raises_OpenCV_Error (Attempt'Access, Label & " last row");
      end loop;
      for Column in 0 .. 3 loop
         Value := Matrix;
         Value (1, Column) := To_Real (Quiet_NaN);
         Assert_Raises_OpenCV_Error (Attempt'Access, Label & " NaN matrix");
      end loop;
   end Homogeneous_Conversion;

   type Bits_Array is array (Positive range <>) of Bits;

   Width : constant Stream_Element_Offset := Real'Size / Stream_Element'Size;
   Size  : constant Stream_Element_Offset := 12 * Width;

   --  The stream image of one bit pattern, stored in element Position (from
   --  zero) of the 12 written values.
   procedure Patch
     (Target : in out Memory_Stream; Position : Natural; Value : Bits)
   is
      subtype Image is Stream_Element_Array (1 .. Width);
      function To_Image is new Ada.Unchecked_Conversion (Real, Image);
      First : constant Stream_Element_Offset :=
        Stream_Element_Offset (Position) * Width + 1;
   begin
      Target.Data (First .. First + Width - 1) := To_Image (To_Real (Value));
   end Patch;

   procedure Stream_Round_Trips (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
      type Holder is record
         Pose : Poses.Transform;
      end record;

      G      : constant Poses.Transform := Poses.From_Linear (Skew, Offset);
      Data   : aliased Memory_Stream;
      Read   : Poses.Transform;
      Nested : Holder;
   begin
      Poses.Transform'Write (Data'Access, G);
      Assert (Data.Length = Size, Label & " 12 values");
      Poses.Transform'Read (Data'Access, Read);
      Assert (Read = G, Label & " 'Read");
      Poses.Transform'Output (Data'Access, G);
      Assert (Poses.Transform'Input (Data'Access) = G, Label & " 'Input");
      Holder'Write (Data'Access, (Pose => G));
      Holder'Read (Data'Access, Nested);
      Assert (Nested.Pose = G, Label & " component");
      Assert (Data.Position = Data.Length, Label & " consumed");
   end Stream_Round_Trips;

   procedure Stream_Rejections (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
      G        : constant Poses.Transform := Poses.From_Linear (Skew, Offset);
      Sentinel : constant Poses.Transform :=
        Poses.From_Linear (About_Z, Point);
      Target   : Poses.Transform := Sentinel;
      Data     : aliased Memory_Stream;
      Rejected : Boolean;
   begin
      for Number of
        Bits_Array'(Quiet_NaN, Signalling_NaN, Infinity, Negative_Infinity)
      loop
         for Position in 0 .. 11 loop
            Data.Length := 0;
            Data.Position := 0;
            Poses.Transform'Write (Data'Access, G);
            Patch (Data, Position, Number);
            Rejected := False;
            begin
               Poses.Transform'Read (Data'Access, Target);
            exception
               when Ada.IO_Exceptions.Data_Error =>
                  Rejected := True;
            end;
            Assert (Rejected, Label & " non-finite" & Position'Image);
            Assert (Data.Position = Size, Label & " consumed");
            Assert (Target = Sentinel, Label & " target unchanged");
         end loop;
      end loop;
      Data.Length := 0;
      Data.Position := 0;
      Poses.Transform'Write (Data'Access, G);
      Data.Length := Size - 1;
      Rejected := False;
      begin
         Poses.Transform'Read (Data'Access, Target);
      exception
         when Ada.IO_Exceptions.End_Error =>
            Rejected := True;
      end;
      Assert (Rejected, Label & " truncated");
      Assert (Target = Sentinel, Label & " truncated target unchanged");
      --  'Input applies the same check.
      Data.Length := 0;
      Data.Position := 0;
      Poses.Transform'Output (Data'Access, G);
      Patch (Data, 3, Infinity);
      Rejected := False;
      begin
         Target := Poses.Transform'Input (Data'Access);
      exception
         when Ada.IO_Exceptions.Data_Error =>
            Rejected := True;
      end;
      Assert (Rejected, Label & " 'Input non-finite");
      Assert (Target = Sentinel, Label & " 'Input target unchanged");
   end Stream_Rejections;

end Generic_Affine_Checks;
