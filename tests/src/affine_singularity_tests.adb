with AUnit.Assertions;              use AUnit.Assertions;
with AUnit.Test_Caller;
with Mat_Test_Support;              use Mat_Test_Support;
with OpenCV;                        use OpenCV;
with OpenCV.Core.Affine_Transforms; use OpenCV.Core.Affine_Transforms;
with OpenCV.Core.Float32_Matx3x3;
with OpenCV.Core.Float32_Matx4x4;
with OpenCV.Core.Float64_Matx3x3;
with OpenCV.Core.Float64_Matx4x4;

package body Affine_Singularity_Tests is

   package Caller is new AUnit.Test_Caller (Mat_Test_Fixture);
   Result : aliased AUnit.Test_Suites.Test_Suite;

   type Precision is (Single, Double);
   type Linear is array (0 .. 2, 0 .. 2) of Long_Float;
   type Triple is array (0 .. 2) of Long_Float;
   type Block is record
      L : Linear;
      T : Triple;
   end record;

   Zero_T : constant Triple := (0.0, 0.0, 0.0);
   Turn_L : constant Linear :=
     ((0.0, -1.0, 0.0), (1.0, 0.0, 0.0), (0.0, 0.0, 1.0));

   function Diagonal (A, B, C : Long_Float) return Linear
   is ((A, 0.0, 0.0), (0.0, B, 0.0), (0.0, 0.0, C));

   function Epsilon (P : Precision) return Long_Float
   is (case P is
         when Single => Long_Float (Float32_Value'Model_Epsilon),
         when Double => Long_Float'Model_Epsilon);

   function Default_Tolerance (P : Precision) return Long_Float
   is (case P is
         when Single => Long_Float (Float32_Singular_Tolerance),
         when Double => Long_Float (Float64_Singular_Tolerance));

   function Invert
     (P : Precision; A : Block; Tolerance : Long_Float) return Block
   is
      Value : Block;
   begin
      case P is
         when Single =>
            declare
               L : OpenCV.Core.Float32_Matx3x3.Matrix;
            begin
               for R in 0 .. 2 loop
                  for C in 0 .. 2 loop
                     L (R, C) := Float32_Value (A.L (R, C));
                  end loop;
               end loop;
               declare
                  M : constant OpenCV.Core.Float32_Matx4x4.Matrix :=
                    To_Matrix
                      (Inverse
                         (From_Linear
                            (L,
                             (Float32_Value (A.T (0)),
                              Float32_Value (A.T (1)),
                              Float32_Value (A.T (2)))),
                          Float32_Value (Tolerance)));
               begin
                  for R in 0 .. 2 loop
                     for C in 0 .. 2 loop
                        Value.L (R, C) := Long_Float (M (R, C));
                     end loop;
                     Value.T (R) := Long_Float (M (R, 3));
                  end loop;
               end;
            end;

         when Double =>
            declare
               L : OpenCV.Core.Float64_Matx3x3.Matrix;
            begin
               for R in 0 .. 2 loop
                  for C in 0 .. 2 loop
                     L (R, C) := Float64_Value (A.L (R, C));
                  end loop;
               end loop;
               declare
                  M : constant OpenCV.Core.Float64_Matx4x4.Matrix :=
                    To_Matrix
                      (Inverse
                         (From_Linear
                            (L,
                             (Float64_Value (A.T (0)),
                              Float64_Value (A.T (1)),
                              Float64_Value (A.T (2)))),
                          Float64_Value (Tolerance)));
               begin
                  for R in 0 .. 2 loop
                     for C in 0 .. 2 loop
                        Value.L (R, C) := Long_Float (M (R, C));
                     end loop;
                     Value.T (R) := Long_Float (M (R, 3));
                  end loop;
               end;
            end;
      end case;
      return Value;
   end Invert;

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

   --  Purpose: a linear part whose stored determinant is exactly zero is
   --  rejected at tolerance zero and at any tiny tolerance, although rounding
   --  in native elimination or SVD need not reveal it.
   procedure Exactly_Singular (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
   begin
      for P in Precision loop
         declare
            Scales : constant array (1 .. 5) of Long_Float :=
              (1.0,
               2.0**7,
               2.0**40,
               (if P = Single then 2.0**100 else 2.0**900),
               (if P = Single then 2.0**(-100) else 2.0**(-900)));
         begin
            for S of Scales loop
               for A in 1 .. 7 loop
                  for B in 1 .. 7 loop
                     declare
                        Rows       : constant Linear :=
                          ((Long_Float (A),
                            Long_Float (B),
                            Long_Float (A + 2 * B)),
                           (Long_Float (3 * B + 1),
                            Long_Float (5 * A + 2),
                            7.0),
                           (Long_Float (A + 3 * B + 1),
                            Long_Float (B + 5 * A + 2),
                            Long_Float (A + 2 * B + 7)));
                        L, Flipped : Linear;
                        Case_Name  : constant String :=
                          "scale" & S'Image & " a" & A'Image & " b" & B'Image;
                     begin
                        for R in 0 .. 2 loop
                           for C in 0 .. 2 loop
                              L (R, C) := Rows (R, C) * S;
                              Flipped (C, R) := L (R, C);
                           end loop;
                        end loop;
                        Check_Rejected (P, (L, Zero_T), 0.0, Case_Name);
                        Check_Rejected
                          (P,
                           (Flipped, (1.0, -2.0, 3.0)),
                           0.0,
                           "transposed " & Case_Name);
                        Check_Rejected
                          (P, (L, Zero_T), 1.0E-30, "tiny " & Case_Name);
                     end;
                  end loop;
               end loop;
            end loop;
            Check_Rejected (P, (Diagonal (0.0, 0.0, 0.0), Zero_T), 0.0, "0");
            Check_Rejected
              (P,
               (Diagonal (1.0, 1.0, 0.0), (1.0E+20, 1.0, -1.0)),
               0.0,
               "rank 2");
            Check_Rejected
              (P,
               (((1.0, 2.0, 3.0), (4.0, 5.0, 6.0), (7.0, 8.0, 9.0)), Zero_T),
               0.0,
               "arithmetic progression");
         end;
      end loop;
   end Exactly_Singular;

   --  Purpose: separate numerical singularity (native pivot floor) from
   --  ill-conditioning (the caller's tolerance). (1, 1; 1, 1 + d) is never
   --  exactly singular, its LU pivot is exactly d and its inverse is
   --  (1 + 1/d, -1/d; -1/d, 1/d).
   procedure Near_Singular (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
   begin
      for P in Precision loop
         declare
            function Near (Delta_Value : Long_Float) return Block
            is ((((1.0, 1.0, 0.0),
                  (1.0, 1.0 + Delta_Value, 0.0),
                  (0.0, 0.0, 1.0)),
                 Zero_T));

            --  Above the floor (10 or 100 epsilons), below the default
            --  tolerance.
            Ill      : constant Long_Float :=
              Epsilon (P) * (if P = Single then 16.0 else 512.0);
            Fair     : constant Long_Float := 2.0**(-10);
            Below    : constant Long_Float := 4.0 * Epsilon (P);
            Accepted : constant Block := Invert (P, Near (Ill), 0.0);
            Ordinary : constant Block :=
              Invert (P, Near (Fair), Default_Tolerance (P));
         begin
            Assert
              (Accepted.L (1, 1) = 1.0 / Ill
               and then Accepted.L (0, 1) = -1.0 / Ill
               and then Accepted.L (0, 0) = 1.0 / Ill + 1.0,
               P'Image & ": ill-conditioned inverse at tolerance zero");
            Check_Rejected
              (P, Near (Ill), Default_Tolerance (P), "ill-conditioned");
            Assert
              (Ordinary.L (1, 1) = 1.0 / Fair,
               P'Image & ": near-singular but within the default limit");
            Check_Rejected (P, Near (Below), 0.0, "below the pivot floor");
         end;
      end loop;
   end Near_Singular;

   --  Purpose: the exact test changes nothing for invertible values with
   --  large translations or extreme finite scales.
   procedure Extreme_Invertible (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
   begin
      for P in Precision loop
         declare
            H      : constant Long_Float :=
              (if P = Single then 2.0**100 else 2.0**900);
            Far    : constant Block := Invert (P, (Turn_L, (H, H, H)), 0.0);
            Big    : constant Block :=
              Invert (P, (Diagonal (H, H, H), Zero_T), 0.0);
            Mixed  : constant Block :=
              Invert (P, (Diagonal (H, 1.0, 1.0), Zero_T), 0.0);
            Turned : constant Block :=
              Invert
                (P,
                 (((H, H, 0.0), (-H, H, 0.0), (0.0, 0.0, H)), Zero_T),
                 Default_Tolerance (P));
         begin
            Assert (Far.T = (-H, H, -H), P'Image & ": large translation");
            Assert
              (Big.L = Diagonal (1.0 / H, 1.0 / H, 1.0 / H),
               P'Image & ": large uniform scale");
            Assert
              (Mixed.L = Diagonal (1.0 / H, 1.0, 1.0),
               P'Image & ": large scale spread at tolerance zero");
            Assert
              (Turned.L (0, 0) = 0.5 / H and then Turned.L (0, 1) = -0.5 / H,
               P'Image & ": large scaled turn");
         end;
      end loop;
   end Extreme_Invertible;

   function Suite return AUnit.Test_Suites.Access_Test_Suite is
   begin
      Result.Add_Test
        (Caller.Create
           ("Affine exactly singular inverse", Exactly_Singular'Access));
      Result.Add_Test
        (Caller.Create ("Affine near-singular inverse", Near_Singular'Access));
      Result.Add_Test
        (Caller.Create
           ("Affine extreme invertible inverse", Extreme_Invertible'Access));
      return Result'Access;
   end Suite;

end Affine_Singularity_Tests;
