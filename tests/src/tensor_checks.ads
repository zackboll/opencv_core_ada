with OpenCV.Core;
with OpenCV.Core.Tensors;

--  Expected-value checks for Tensor_Tests. Source elements hold a code
--  derived from their row-major position, and each check recomputes the
--  source position of every result element with Ada arithmetic.

package Tensor_Checks is

   use OpenCV.Core;
   use OpenCV.Core.Tensors;

   --  A Mat whose element at row-major position P holds Code (P) in every
   --  channel. A strided Mat is the interior of a larger parent.
   function Numbered
     (Shape   : Dimension_Array;
      Element : Mat_Type := (UInt8, 1);
      Strided : Boolean := False) return Mat;

   --  Each check applies the operation to a Numbered Mat and asserts shape,
   --  type, continuity, independent storage and every element.
   procedure Check_Transpose
     (Shape       : Dimension_Array;
      Permutation : Axis_Permutation;
      Element     : Mat_Type := (UInt8, 1);
      Strided     : Boolean := False);

   procedure Check_Flip
     (Shape   : Dimension_Array;
      Axis    : Axis_Number;
      Element : Mat_Type := (UInt8, 1);
      Strided : Boolean := False);

   procedure Check_Broadcast
     (Shape, Target : Dimension_Array; Element : Mat_Type := (UInt8, 1));

   --  Asserts that Actual holds exactly the elements of Expected.
   procedure Assert_Equal (Actual, Expected : Mat; Message : String);

end Tensor_Checks;
