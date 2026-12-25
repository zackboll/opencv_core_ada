with OpenCV.Core.Fixed_Matrices;
with OpenCV.Core.Vectors;

--  Precision-independent affine checks; see Affine_Tests.

generic
   type Real is digits <>;
   type Affine is private;
   type Quaternion is private;
   with package V is new
     OpenCV.Core.Vectors (Element_Type => Real, Length => 3);
   with package M3 is new
     OpenCV.Core.Fixed_Matrices
       (Element_Type => Real,
        Row_Count    => 3,
        Column_Count => 3);
   with package M4 is new
     OpenCV.Core.Fixed_Matrices
       (Element_Type => Real,
        Row_Count    => 4,
        Column_Count => 4);

   --  Comparison tolerance for results of single operations.
   Tolerance : Long_Float;
   Singular_Tolerance : Real;
   Rigid_Tolerance : Real;
   NaN : Real;
   Infinity : Real;
   Big : Real;
   --  A quarter turn about Z whose squared norm overflows the precision.
   Huge_Quaternion : Quaternion;
   --  Finite components whose norm itself is not representable.
   Excessive_Quaternion : Quaternion;

   with function Identity return Affine is <>;
   with function From_Matrix (Matrix : M4.Matrix) return Affine is <>;
   with
     function From_Linear (Linear : M3.Matrix; Offset : V.Vector) return Affine
     is <>;
   with
     function From_Rotation_Vector
       (Rotation : V.Vector; Offset : V.Vector) return Affine is <>;
   with
     function From_Quaternion
       (Rotation : Quaternion; Offset : V.Vector) return Affine is <>;
   with function To_Matrix (Transform : Affine) return M4.Matrix is <>;
   with function Linear_Part (Transform : Affine) return M3.Matrix is <>;
   with function Translation (Transform : Affine) return V.Vector is <>;
   with function "*" (Left, Right : Affine) return Affine is <>;
   with function Compose (First, Second : Affine) return Affine is <>;
   with
     function Inverse (Transform : Affine; Limit : Real) return Affine is <>;
   with
     function Transform_Point
       (Transform : Affine; Point : V.Vector) return V.Vector is <>;
   with
     function Transform_Vector
       (Transform : Affine; Vector : V.Vector) return V.Vector is <>;
   with
     function Rotate (Transform : Affine; Rotation : V.Vector) return Affine
     is <>;
   with
     function Rotate_By_Matrix
       (Transform : Affine; Rotation : M3.Matrix) return Affine is <>;
   with
     function Rotate_By_Quaternion
       (Transform : Affine; Rotation : Quaternion) return Affine is <>;
   with
     function Translate (Transform : Affine; Offset : V.Vector) return Affine
     is <>;
   with
     function Is_Rigid (Transform : Affine; Limit : Real) return Boolean is <>;

   with
     function From_Axis_Angle (Axis : V.Vector; Angle : Real) return Quaternion
     is <>;
   with function "-" (Right : Quaternion) return Quaternion is <>;
   with
     function From_Rotation_Matrix (Matrix : M3.Matrix) return Quaternion
     is <>;
   with function Same_Rotation (Left, Right : Quaternion) return Boolean;
   with
     function Quaternion_Rotate
       (Value : Quaternion; Vector : V.Vector) return V.Vector;

package Affine_Tests.Checks
is

   procedure Identity_And_Defaults;
   procedure Matrix_Layout_And_Extraction;
   procedure Pure_Translation;
   procedure Pure_Rotation;
   procedure Combined_And_Operations;
   procedure Composition_Order;
   procedure Inverse_Round_Trips;
   procedure Scaling_And_Shear;
   procedure Singular_Transforms;
   procedure Near_Singular;
   procedure Quaternion_Consistency (Available : Boolean);
   procedure Non_Finite_And_Invalid;

end Affine_Tests.Checks;
