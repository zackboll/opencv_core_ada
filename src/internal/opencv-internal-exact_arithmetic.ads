--  Exact decisions about stored floating-point values, evaluated with integer
--  arithmetic so that no rounding, overflow or underflow can occur.

package OpenCV.Internal.Exact_Arithmetic
  with SPARK_Mode => On
is

   type Matrix_3x3 is array (0 .. 2, 0 .. 2) of Long_Float;

   --  True when the determinant of Matrix is exactly zero. Every element must
   --  be finite. Binary32 values convert to Long_Float exactly, so this also
   --  decides single-precision matrices.
   function Is_Singular (Matrix : Matrix_3x3) return Boolean
   with
     Global => null,
     Pre    =>
       (for all Row in Matrix'Range (1) =>
          (for all Column in Matrix'Range (2) => Matrix (Row, Column)'Valid));

end OpenCV.Internal.Exact_Arithmetic;
