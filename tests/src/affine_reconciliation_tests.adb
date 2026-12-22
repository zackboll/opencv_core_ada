with AUnit.Assertions;              use AUnit.Assertions;
with AUnit.Test_Caller;
with Ada.Unchecked_Deallocation;
with Interfaces;
with Mat_Test_Support;              use Mat_Test_Support;
with OpenCV;                        use OpenCV;
with OpenCV.Core.Affine_Transforms; use OpenCV.Core.Affine_Transforms;
with OpenCV.Core.Float32_Matx3x3;
with OpenCV.Core.Float32_Matx4x4;
with OpenCV.Core.Float32_Vec3;
with OpenCV.Core.Float64_Matx3x3;
with OpenCV.Core.Float64_Matx4x4;
with OpenCV.Core.Float64_Vec3;
with OpenCV.Core.Quaternions;       use OpenCV.Core.Quaternions;

package body Affine_Reconciliation_Tests is

   use type Interfaces.IEEE_Float_32;
   use type Interfaces.IEEE_Float_64;
   use type OpenCV.Core.Float32_Matx4x4.Matrix;

   package Caller is new AUnit.Test_Caller (Mat_Test_Fixture);
   Result : aliased AUnit.Test_Suites.Test_Suite;

   --  Both precisions are driven through one Long_Float view of the affine
   --  block (L | t). Expected values are computed by hand.
   type Precision is (Single, Double);
   type Linear is array (0 .. 2, 0 .. 2) of Long_Float;
   type Triple is array (0 .. 2) of Long_Float;
   type Block is record
      L : Linear;
      T : Triple;
   end record;

   Zero_T     : constant Triple := (0.0, 0.0, 0.0);
   Identity_L : constant Linear :=
     ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0));
   Turn_L     : constant Linear :=
     ((0.0, -1.0, 0.0), (1.0, 0.0, 0.0), (0.0, 0.0, 1.0));
   Identity_B : constant Block := (Identity_L, Zero_T);

   function Diagonal (A, B, C : Long_Float) return Linear
   is ((A, 0.0, 0.0), (0.0, B, 0.0), (0.0, 0.0, C));

   function Times (A, B : Linear) return Linear is
      Value : Linear;
   begin
      for R in Value'Range (1) loop
         for C in Value'Range (2) loop
            Value (R, C) :=
              A (R, 0) * B (0, C) + A (R, 1) * B (1, C) + A (R, 2) * B (2, C);
         end loop;
      end loop;
      return Value;
   end Times;

   function Near (A, B : Linear; Tolerance : Long_Float) return Boolean
   is (for all R in A'Range (1) =>
         (for all C in A'Range (2) => abs (A (R, C) - B (R, C)) <= Tolerance));

   function Near (A, B : Triple; Tolerance : Long_Float) return Boolean
   is (for all I in A'Range => abs (A (I) - B (I)) <= Tolerance);

   function Epsilon (P : Precision) return Long_Float
   is (case P is
         when Single => 1.0E-5,
         when Double => 1.0E-12);

   function Largest (P : Precision) return Long_Float
   is (case P is
         when Single => Long_Float (Float32_Value'Last),
         when Double => Long_Float'Last);

   --  Native LU pivot floor: 10 (single) or 100 (double) machine epsilons.
   function Floor (P : Precision) return Long_Float
   is (case P is
         when Single => 10.0 * Long_Float (Float32_Value'Model_Epsilon),
         when Double => 100.0 * Long_Float'Model_Epsilon);

   function Below (P : Precision; Value : Long_Float) return Long_Float
   is (case P is
         when Single =>
           Long_Float (Float32_Value'Pred (Float32_Value (Value))),
         when Double => Long_Float'Pred (Value));

   function Default_Tolerance (P : Precision) return Long_Float
   is (case P is
         when Single => Long_Float (Float32_Singular_Tolerance),
         when Double => Long_Float (Float64_Singular_Tolerance));

   procedure Check (P : Precision; Value : Boolean; Message : String) is
   begin
      Assert (Value, P'Image & ": " & Message);
   end Check;

   function Narrow (L : Linear) return OpenCV.Core.Float32_Matx3x3.Matrix is
      Value : OpenCV.Core.Float32_Matx3x3.Matrix;
   begin
      for R in Value'Range (1) loop
         for C in Value'Range (2) loop
            Value (R, C) := Float32_Value (L (R, C));
         end loop;
      end loop;
      return Value;
   end Narrow;

   function Exact (L : Linear) return OpenCV.Core.Float64_Matx3x3.Matrix is
      Value : OpenCV.Core.Float64_Matx3x3.Matrix;
   begin
      for R in Value'Range (1) loop
         for C in Value'Range (2) loop
            Value (R, C) := Float64_Value (L (R, C));
         end loop;
      end loop;
      return Value;
   end Exact;

   function Narrow (T : Triple) return OpenCV.Core.Float32_Vec3.Vector
   is (Float32_Value (T (0)), Float32_Value (T (1)), Float32_Value (T (2)));

   function Exact (T : Triple) return OpenCV.Core.Float64_Vec3.Vector
   is (Float64_Value (T (0)), Float64_Value (T (1)), Float64_Value (T (2)));

   --  Returns the block after checking the private type's invariant: every
   --  element finite and row 3 exactly (0, 0, 0, 1).
   function Read (Transform : Float32_Affine3) return Block is
      M     : constant OpenCV.Core.Float32_Matx4x4.Matrix :=
        To_Matrix (Transform);
      Value : Block;
   begin
      for R in 0 .. 3 loop
         for C in 0 .. 3 loop
            Assert (abs M (R, C) <= Float32_Value'Last, "finite element");
         end loop;
      end loop;
      Assert
        (M (3, 0) = 0.0
         and then M (3, 1) = 0.0
         and then M (3, 2) = 0.0
         and then M (3, 3) = 1.0,
         "row 3 is (0, 0, 0, 1)");
      for R in 0 .. 2 loop
         for C in 0 .. 2 loop
            Value.L (R, C) := Long_Float (M (R, C));
         end loop;
         Value.T (R) := Long_Float (M (R, 3));
      end loop;
      return Value;
   end Read;

   function Read (Transform : Float64_Affine3) return Block is
      M     : constant OpenCV.Core.Float64_Matx4x4.Matrix :=
        To_Matrix (Transform);
      Value : Block;
   begin
      for R in 0 .. 3 loop
         for C in 0 .. 3 loop
            Assert (abs M (R, C) <= Float64_Value'Last, "finite element");
         end loop;
      end loop;
      Assert
        (M (3, 0) = 0.0
         and then M (3, 1) = 0.0
         and then M (3, 2) = 0.0
         and then M (3, 3) = 1.0,
         "row 3 is (0, 0, 0, 1)");
      for R in 0 .. 2 loop
         for C in 0 .. 2 loop
            Value.L (R, C) := Long_Float (M (R, C));
         end loop;
         Value.T (R) := Long_Float (M (R, 3));
      end loop;
      return Value;
   end Read;

   function Invert
     (P : Precision; A : Block; Tolerance : Long_Float) return Block
   is (case P is
         when Single =>
           Read
             (Inverse
                (From_Linear (Narrow (A.L), Narrow (A.T)),
                 Float32_Value (Tolerance))),
         when Double =>
           Read
             (Inverse
                (From_Linear (Exact (A.L), Exact (A.T)),
                 Float64_Value (Tolerance))));

   procedure Check_Rejected
     (P : Precision; A : Block; Tolerance : Long_Float; Message : String)
   is
      procedure Attempt is
         Ignored : constant Block := Invert (P, A, Tolerance);
      begin
         null;
      end Attempt;
   begin
      Assert_Raises_OpenCV_Error (Attempt'Access, P'Image & ": " & Message);
   end Check_Rejected;

   --  Purpose: every way of creating an object without a value gives the
   --  exact identity, never uninitialized storage.
   generic
      type Affine is private;
      with function Identity return Affine is <>;
      with function Read (Transform : Affine) return Block is <>;
      with function Inverted (Transform : Affine) return Affine;
   procedure Default_Checks (P : Precision);

   procedure Default_Checks (P : Precision) is
      type Holder is record
         Pose : Affine;
      end record;
      type Affine_Array is array (1 .. 3) of Affine;
      type Affine_Access is access Affine;
      procedure Free is new Ada.Unchecked_Deallocation (Affine, Affine_Access);

      Plain     : Affine;
      Component : Holder;
      Elements  : Affine_Array;
      Allocated : Affine_Access := new Affine;
      pragma Warnings (Off, Plain);
      pragma Warnings (Off, Component);
      pragma Warnings (Off, Elements);
   begin
      Check (P, Read (Plain) = Identity_B, "default object");
      Check (P, Read (Component.Pose) = Identity_B, "record component");
      for Element of Elements loop
         Check (P, Read (Element) = Identity_B, "array element");
      end loop;
      Check (P, Read (Allocated.all) = Identity_B, "allocated object");
      Check (P, Plain = Identity, "default equals native identity");
      Check (P, Read (Inverted (Plain)) = Identity_B, "inverse of default");
      Free (Allocated);
   end Default_Checks;

   function Inverted_32 (Transform : Float32_Affine3) return Float32_Affine3
   is (Inverse (Transform));
   function Inverted_64 (Transform : Float64_Affine3) return Float64_Affine3
   is (Inverse (Transform));

   procedure Default_32 is new
     Default_Checks (Affine => Float32_Affine3, Inverted => Inverted_32);
   procedure Default_64 is new
     Default_Checks (Affine => Float64_Affine3, Inverted => Inverted_64);

   procedure Default_Initialization (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
   begin
      Default_32 (Single);
      Default_64 (Double);
   end Default_Initialization;

   --  Purpose: every producing operation keeps the invariant, and a failed
   --  operation leaves the destination object unchanged.
   procedure Invariant_Preserved (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
      General : constant Block :=
        (((2.0, 1.0, 0.0), (0.0, 3.0, 0.5), (0.25, 0.0, 4.0)),
         (1.0, -2.0, 3.0));
      Spin    : constant Triple := (0.3, -0.2, 0.5);
      Offset  : constant Triple := (7.0, 8.0, 9.0);
   begin
      declare
         A      : constant Float32_Affine3 :=
           From_Linear (Narrow (General.L), Narrow (General.T));
         B      : constant Float32_Affine3 :=
           From_Rotation_Vector (Narrow (Spin), Narrow (Offset));
         Values : constant array (1 .. 8) of Float32_Affine3 :=
           (A * B,
            Compose (A, B),
            Inverse (A),
            Inverse (A * B),
            Rotate (A, Narrow (Spin)),
            Rotate_By_Matrix (A, Narrow (Turn_L)),
            Translate (A, Narrow (Offset)),
            From_Matrix (To_Matrix (A)));
         Kept   : Float32_Affine3 := A;
         Big    : constant Float32_Affine3 :=
           From_Linear (Narrow (Diagonal (3.0E+38, 3.0E+38, 3.0E+38)));

         procedure Overflow is
         begin
            Kept := Big * Big;
         end Overflow;
      begin
         --  Read asserts the invariant.
         for Value of Values loop
            declare
               Unused : constant Block := Read (Value);
            begin
               null;
            end;
         end loop;
         Assert_Raises_OpenCV_Error (Overflow'Access, "overflow");
         Check (Single, Kept = A, "failed operation keeps the old value");
      end;
      --  Double precision.
      declare
         A      : constant Float64_Affine3 :=
           From_Linear (Exact (General.L), Exact (General.T));
         B      : constant Float64_Affine3 :=
           From_Rotation_Vector (Exact (Spin), Exact (Offset));
         Values : constant array (1 .. 8) of Float64_Affine3 :=
           (A * B,
            Compose (A, B),
            Inverse (A),
            Inverse (A * B),
            Rotate (A, Exact (Spin)),
            Rotate_By_Matrix (A, Exact (Turn_L)),
            Translate (A, Exact (Offset)),
            From_Matrix (To_Matrix (A)));
         Kept   : Float64_Affine3 := A;
         Big    : constant Float64_Affine3 :=
           From_Linear (Exact (Diagonal (1.0E+308, 1.0E+308, 1.0E+308)));

         procedure Overflow is
         begin
            Kept := Big * Big;
         end Overflow;
      begin
         for Value of Values loop
            declare
               Unused : constant Block := Read (Value);
            begin
               null;
            end;
         end loop;
         Assert_Raises_OpenCV_Error (Overflow'Access, "overflow");
         Check (Double, Kept = A, "failed operation keeps the old value");
      end;
   end Invariant_Preserved;

   --  Purpose: the quaternion entry points accept any representable norm,
   --  give the same rotation at every scale and keep their documented
   --  rejections. (H, 0, 0, H) is a quarter turn about Z.
   procedure Quaternion_Operations (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);

      function Built (P : Precision; W, Z : Long_Float) return Block
      is (case P is
            when Single =>
              Read
                (From_Quaternion
                   (Float32_Quaternion'
                      (Float32_Value (W), 0.0, 0.0, Float32_Value (Z)))),
            when Double =>
              Read
                (From_Quaternion
                   (Float64_Quaternion'
                      (Float64_Value (W), 0.0, 0.0, Float64_Value (Z)))));

      function Turned (P : Precision; W, Z : Long_Float) return Block
      is (case P is
            when Single =>
              Read
                (Rotate_By_Quaternion
                   (Float32_Affine3'(Identity),
                    (Float32_Value (W), 0.0, 0.0, Float32_Value (Z)))),
            when Double =>
              Read
                (Rotate_By_Quaternion
                   (Float64_Affine3'(Identity),
                    (Float64_Value (W), 0.0, 0.0, Float64_Value (Z)))));
   begin
      if not Is_Available then
         return;
      end if;
      for P in Precision loop
         declare
            Magnitudes : constant array (1 .. 4) of Long_Float :=
              (1.0E-3,
               1.0,
               (case P is
                  when Single => 1.0E+30,
                  when Double => 1.0E+200),
               Largest (P) / 2.0);
         begin
            for M of Magnitudes loop
               Check
                 (P,
                  Near (Built (P, M, M).L, Turn_L, Epsilon (P))
                  and then Near (Turned (P, M, M).L, Turn_L, Epsilon (P))
                  and then Near (Built (P, -M, -M).L, Turn_L, Epsilon (P)),
                  "quarter turn at" & M'Image);
            end loop;
            for M of Triple'(1.0E-7, 0.0, Largest (P)) loop
               declare
                  procedure Construct is
                     Ignored : constant Block := Built (P, M, M);
                  begin
                     null;
                  end Construct;
                  procedure Turn is
                     Ignored : constant Block := Turned (P, M, M);
                  begin
                     null;
                  end Turn;
               begin
                  Assert_Raises_OpenCV_Error
                    (Construct'Access,
                     P'Image & ": From_Quaternion at" & M'Image);
                  Assert_Raises_OpenCV_Error
                    (Turn'Access,
                     P'Image & ": Rotate_By_Quaternion at" & M'Image);
               end;
            end loop;
         end;
      end loop;
   end Quaternion_Operations;

   --  Purpose: the native pivot floor is exact. A well conditioned scale at
   --  the floor inverts; the next value below it is rejected.
   procedure Small_Scales (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
   begin
      for P in Precision loop
         declare
            F     : constant Long_Float := Floor (P);
            Under : constant Long_Float := Below (P, F);
            S     : constant Long_Float := 64.0 * F;
         begin
            for Tolerance of
              Triple'(0.0, Default_Tolerance (P), Default_Tolerance (P))
            loop
               declare
                  Value : constant Block :=
                    Invert (P, (Diagonal (F, F, F), Zero_T), Tolerance);
               begin
                  Check
                    (P,
                     Near
                       (Times (Value.L, Diagonal (F, F, F)),
                        Identity_L,
                        Epsilon (P)),
                     "scale at the floor inverts");
               end;
               Check_Rejected
                 (P,
                  (Diagonal (Under, Under, Under), Zero_T),
                  Tolerance,
                  "scale below the floor");
            end loop;
            declare
               Rotated : constant Linear := Times (Turn_L, Diagonal (S, S, S));
               Value   : constant Block :=
                 Invert
                   (P,
                    (Rotated, (S, 2.0 * S, 3.0 * S)),
                    Default_Tolerance (P));
            begin
               Check
                 (P,
                  Near (Times (Value.L, Rotated), Identity_L, Epsilon (P))
                  and then Near
                             (Value.T, (-2.0, 1.0, -3.0), 3.0 * Epsilon (P)),
                  "small rotated scale with translation");
            end;
         end;
      end loop;
   end Small_Scales;

   --  Purpose: nonuniform scale and shear invert accurately, and the
   --  conditioning limit, not the pivot floor, rejects a wide scale spread.
   procedure Nonuniform_And_Shear (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
      Shear   : constant Linear :=
        ((1.0, 100.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0));
      Unshear : constant Linear :=
        ((1.0, -100.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0));
   begin
      for P in Precision loop
         declare
            S     : constant Long_Float :=
              (case P is
                 when Single => 1.0E+2,
                 when Double => 1.0E+4);
            Wide  : constant Long_Float :=
              (case P is
                 when Single => 1.0E+4,
                 when Double => 1.0E+7);
            Value : constant Block :=
              Invert
                (P,
                 (Diagonal (1.0 / S, 1.0, S), (1.0, 2.0, 3.0)),
                 Default_Tolerance (P));
            Skew  : constant Block :=
              Invert (P, (Shear, (1.0, 1.0, 1.0)), Default_Tolerance (P));
            Both  : constant Block :=
              Invert
                (P,
                 (Times (Shear, Diagonal (0.5, 2.0, 4.0)), Zero_T),
                 Default_Tolerance (P));
            Loose : constant Block :=
              Invert (P, (Diagonal (1.0 / Wide, 1.0, Wide), Zero_T), 0.0);
         begin
            Check
              (P,
               abs (Value.L (0, 0) / S - 1.0) <= Epsilon (P)
               and then abs (Value.L (1, 1) - 1.0) <= Epsilon (P)
               and then abs (Value.L (2, 2) * S - 1.0) <= Epsilon (P)
               and then abs (Value.T (0) / S + 1.0) <= Epsilon (P),
               "nonuniform scale");
            Check
              (P,
               Near (Skew.L, Unshear, 100.0 * Epsilon (P))
               and then Near (Skew.T, (99.0, -1.0, -1.0), 100.0 * Epsilon (P)),
               "shear");
            Check
              (P,
               Near
                 (Times (Both.L, Times (Shear, Diagonal (0.5, 2.0, 4.0))),
                  Identity_L,
                  100.0 * Epsilon (P)),
               "shear with nonuniform scale");
            Check_Rejected
              (P,
               (Diagonal (1.0 / Wide, 1.0, Wide), Zero_T),
               Default_Tolerance (P),
               "ill-conditioned scale spread");
            Check
              (P,
               abs (Loose.L (0, 0) / Wide - 1.0) <= Epsilon (P),
               "the same spread is accepted with tolerance zero");
         end;
      end loop;
   end Nonuniform_And_Shear;

   --  Purpose: translation magnitude changes neither acceptance nor the
   --  linear part of the inverse, up to the largest finite value.
   procedure Large_Translations (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
   begin
      for P in Precision loop
         declare
            H     : constant Long_Float :=
              (case P is
                 when Single => 2.0**100,
                 when Double => 2.0**660);
            M     : constant Long_Float := Largest (P);
            Plain : constant Block :=
              Invert (P, (Turn_L, Zero_T), Default_Tolerance (P));
            Far   : constant Block :=
              Invert
                (P, (Turn_L, (H, 2.0 * H, 3.0 * H)), Default_Tolerance (P));
            Edge  : constant Block :=
              Invert (P, (Identity_L, (M, -M, M)), Default_Tolerance (P));
         begin
            Check (P, Far.L = Plain.L, "linear part ignores translation");
            Check
              (P,
               Far.T = (-2.0 * H, H, -3.0 * H),
               "huge translation inverts exactly");
            Check
              (P,
               Edge.L = Identity_L and then Edge.T = (-M, M, -M),
               "largest translation inverts exactly");
         end;
      end loop;
   end Large_Translations;

   --  Purpose: genuinely singular linear parts are rejected at the default
   --  tolerance, whatever their scale or translation.
   procedure Genuinely_Singular (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
   begin
      for P in Precision loop
         declare
            M     : constant Long_Float := Largest (P);
            Cases : constant array (1 .. 6) of Linear :=
              (Diagonal (0.0, 0.0, 0.0),
               Diagonal (1.0, 0.0, 0.0),
               Diagonal (M, M, 0.0),
               ((1.0, 2.0, 3.0), (2.0, 4.0, 6.0), (0.0, 0.0, 1.0)),
               ((1.0, 2.0, 3.0), (4.0, 5.0, 6.0), (7.0, 8.0, 9.0)),
               ((M, M, 0.0), (M, M, 0.0), (0.0, 0.0, M)));
         begin
            for L of Cases loop
               Check_Rejected
                 (P, (L, Zero_T), Default_Tolerance (P), "singular");
               Check_Rejected
                 (P,
                  (L, (1.0E+20, 1.0, -1.0)),
                  Default_Tolerance (P),
                  "singular with translation");
            end loop;
         end;
      end loop;
   end Genuinely_Singular;

   --  Purpose: elements near the largest finite value must not make native
   --  elimination overflow into a finite but wrong inverse.
   procedure Near_Overflow_Inverse (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
      Planar         : constant Linear :=
        ((1.0, 1.0, 0.0), (-1.0, 1.0, 0.0), (0.0, 0.0, 1.0));
      Planar_Inverse : constant Linear :=
        ((0.5, -0.5, 0.0), (0.5, 0.5, 0.0), (0.0, 0.0, 1.0));
      Dense          : constant Linear :=
        ((1.0, 1.0, 1.0), (-1.0, 1.0, 1.0), (-1.0, -1.0, 1.0));
      Dense_Inverse  : constant Linear :=
        ((0.5, -0.5, 0.0), (0.0, 0.5, -0.5), (0.5, 0.0, 0.5));
   begin
      for P in Precision loop
         --  A turned linear part with the largest translation: the inverse
         --  translation (0, -M, -M) is representable.
         declare
            M      : constant Long_Float := Largest (P);
            Turned : constant Block :=
              Invert (P, (Planar, (M, M, M)), Default_Tolerance (P));
         begin
            Check
              (P,
               Near (Turned.L, Planar_Inverse, Epsilon (P))
               and then Turned.T = (0.0, -M, -M),
               "turned linear part with the largest translation");
         end;
         for Divisor of Triple'(4.0, 2.0, 1.0) loop
            declare
               S      : constant Long_Float := Largest (P) / Divisor;
               Scaled : constant Linear := Diagonal (S, S, S);

               --  Multiplies each element separately; no product overflows.
               function Unscaled (A : Linear) return Linear is
                  Value : Linear;
               begin
                  for R in Value'Range (1) loop
                     for C in Value'Range (2) loop
                        Value (R, C) := A (R, C) * S;
                     end loop;
                  end loop;
                  return Value;
               end Unscaled;

               A     : constant Block :=
                 Invert
                   (P,
                    (Times (Planar, Scaled), (S, S, S)),
                    Default_Tolerance (P));
               B     : constant Block :=
                 Invert
                   (P, (Times (Dense, Scaled), Zero_T), Default_Tolerance (P));
               Label : constant String := " at max /" & Divisor'Image;
            begin
               Check
                 (P,
                  Near (Unscaled (A.L), Planar_Inverse, Epsilon (P))
                  and then Near (A.T, (0.0, -1.0, -1.0), Epsilon (P)),
                  "planar inverse" & Label);
               Check
                 (P,
                  Near (Unscaled (B.L), Dense_Inverse, Epsilon (P)),
                  "dense inverse" & Label);
            end;
         end loop;
      end loop;
   end Near_Overflow_Inverse;

   function Suite return AUnit.Test_Suites.Access_Test_Suite is
      procedure Add (Name : String; Method : Caller.Test_Method) is
      begin
         Result.Add_Test
           (Caller.Create ("Affine reconciliation " & Name, Method));
      end Add;
   begin
      Add ("default initialization", Default_Initialization'Access);
      Add ("invariant preserved", Invariant_Preserved'Access);
      Add ("quaternion operations", Quaternion_Operations'Access);
      Add ("small scales", Small_Scales'Access);
      Add ("nonuniform scale and shear", Nonuniform_And_Shear'Access);
      Add ("large translations", Large_Translations'Access);
      Add ("genuinely singular", Genuinely_Singular'Access);
      Add ("near overflow inverse", Near_Overflow_Inverse'Access);
      return Result'Access;
   end Suite;

end Affine_Reconciliation_Tests;
