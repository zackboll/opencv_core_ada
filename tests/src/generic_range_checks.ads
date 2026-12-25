with Mat_Test_Support; use Mat_Test_Support;
with OpenCV.Core.Fixed_Matrices;
with OpenCV.Core.Generic_Quaternions;
with OpenCV.Core.Vectors;

--  CORE-QUAT-001-R3: the range and exception contracts of the generic
--  rotation packages for one precision, in instances compiled both with the
--  build's checks and under pragma Suppress (All_Checks). The latter shows a
--  contract lost to suppressed checks in an ordinary checked build too.

generic
   type Real is digits <>;
   --  Bound of the wide subtype: 1.5 * Wide_Bound is finite and
   --  4.0 * Wide_Bound is not.
   Wide_Bound : Real'Base;
   --  A value whose reciprocal is not finite.
   Tiny : Real'Base;
   Not_A_Number : Real'Base;
   with package M3 is new OpenCV.Core.Fixed_Matrices (Real, 3, 3);
   with package V3 is new OpenCV.Core.Vectors (Real, 3);
   with package Checked_Q is new
     OpenCV.Core.Generic_Quaternions (Real, M3, V3);
   --  An instance declared under pragma Suppress (All_Checks).
   with package Unchecked_Q is new
     OpenCV.Core.Generic_Quaternions (Real, M3, V3);
package Generic_Range_Checks is

   procedure Product_Ranges (Test : in out Mat_Test_Fixture);
   procedure Product_Wide_Ranges (Test : in out Mat_Test_Fixture);
   procedure Product_Operands (Test : in out Mat_Test_Fixture);
   procedure Rotation_Vector_Ranges (Test : in out Mat_Test_Fixture);
   procedure Normalize_And_Invert (Test : in out Mat_Test_Fixture);

end Generic_Range_Checks;
