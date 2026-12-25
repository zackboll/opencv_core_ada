with Ada.Exceptions;
with Ada.IO_Exceptions;
with Ada.Unchecked_Conversion;
with Interfaces;
with OpenCV.Core.Fixed_Matrices;
with OpenCV.Internal.C_API;
with OpenCV.Internal.Exact_Arithmetic;

package body OpenCV.Core.Affine_Transforms is

   --  Non-finite inputs are a documented OpenCV_Error, not Constraint_Error,
   --  so validity checks must not fire before 'Valid is tested explicitly.
   --  The same pattern is used by OpenCV.Core.Quaternions.
   pragma Suppress (Validity_Check);

   package C renames OpenCV.Internal.C_API;
   package Exact renames OpenCV.Internal.Exact_Arithmetic;
   package Q renames OpenCV.Core.Quaternions;

   use type C.Status;
   use type C.C_Float32;
   use type Float32_Value;
   use type Float64_Value;

   --  Rotation and singularity policy is evaluated in Long_Float for both
   --  precisions.
   subtype Real_Matrix is Exact.Matrix_3x3;

   --  What keeps a 4 x 4 matrix from being an affine transformation. This is
   --  the invariant of both private types, applied by From_Matrix and by the
   --  stream Read attributes.
   type Matrix_Defect is (No_Defect, Non_Finite_Element, Wrong_Last_Row);

   function Is_Finite (Value : Float32_Value) return Boolean
   is (Value'Valid and then Value = Value);

   function Is_Finite (Value : Float64_Value) return Boolean
   is (Value'Valid and then Value = Value);

   function Is_Finite (Value : C.C_Float32) return Boolean
   is (Value'Valid and then Value = Value);

   generic
      type Real is digits <>;
      with package M4 is new
        OpenCV.Core.Fixed_Matrices
          (Element_Type => Real,
           Row_Count    => 4,
           Column_Count => 4);
      with function Is_Finite (Value : Real) return Boolean is <>;
   function Generic_Defect (Matrix : M4.Matrix) return Matrix_Defect;

   function Generic_Defect (Matrix : M4.Matrix) return Matrix_Defect is
   begin
      for Element of Matrix loop
         if not Is_Finite (Element) then
            return Non_Finite_Element;
         end if;
      end loop;
      if Matrix (3, 0) /= 0.0
        or else Matrix (3, 1) /= 0.0
        or else Matrix (3, 2) /= 0.0
        or else Matrix (3, 3) /= 1.0
      then
         return Wrong_Last_Row;
      end if;
      return No_Defect;
   end Generic_Defect;

   function Defect_Of is new
     Generic_Defect (Float32_Value, OpenCV.Core.Float32_Matx4x4);
   function Defect_Of is new
     Generic_Defect (Float64_Value, OpenCV.Core.Float64_Matx4x4);

   function Description (Defect : Matrix_Defect) return String
   is (case Defect is
         when No_Defect          => "",
         when Non_Finite_Element => "input values must be finite",
         when Wrong_Last_Row     => "matrix row 3 must be (0, 0, 0, 1)");

   procedure Raise_Error (Operation, Message : String) is
   begin
      Ada.Exceptions.Raise_Exception
        (OpenCV_Error'Identity, Operation & " failed: " & Message);
   end Raise_Error;

   procedure Raise_On_Error (Result : C.Status; Operation : String) is
   begin
      if Result = C.Success then
         return;
      end if;

      declare
         Diagnostic : constant String := C.Last_Error_Message;
      begin
         if Diagnostic'Length = 0 then
            Raise_Error (Operation, "native status" & Result'Image);
         else
            Raise_Error (Operation, Diagnostic);
         end if;
      end;
   end Raise_On_Error;

   procedure Require_Finite (Value : Float32_Value; Operation : String) is
   begin
      if not Is_Finite (Value) then
         Raise_Error (Operation, "input values must be finite");
      end if;
   end Require_Finite;

   procedure Require_Finite (Value : Float64_Value; Operation : String) is
   begin
      if not Is_Finite (Value) then
         Raise_Error (Operation, "input values must be finite");
      end if;
   end Require_Finite;

   function Result_32
     (Value : C.C_Float32; Operation : String) return Float32_Value is
   begin
      if not Is_Finite (Value) then
         Raise_Error (Operation, "native result is not finite");
      end if;
      return Float32_Value (Value);
   end Result_32;

   function Result_64
     (Value : C.C_Float64; Operation : String) return Float64_Value is
   begin
      if not Is_Finite (Value) then
         Raise_Error (Operation, "native result is not finite");
      end if;
      return Value;
   end Result_64;

   --  Ada <-> C value conversions. Inputs are checked for finiteness before
   --  they cross the ABI; native outputs are checked before they become
   --  public Ada values. Matrices cross the ABI row-major.

   function To_C
     (Value : OpenCV.Core.Float32_Vec3.Vector; Operation : String)
      return C.Float32_Vec3 is
   begin
      for Component of Value loop
         Require_Finite (Component, Operation);
      end loop;
      return
        (Component_0 => C.C_Float32 (Value (0)),
         Component_1 => C.C_Float32 (Value (1)),
         Component_2 => C.C_Float32 (Value (2)));
   end To_C;

   function To_C
     (Value : OpenCV.Core.Float64_Vec3.Vector; Operation : String)
      return C.Float64_Vec3 is
   begin
      for Component of Value loop
         Require_Finite (Component, Operation);
      end loop;
      return
        (Component_0 => Value (0),
         Component_1 => Value (1),
         Component_2 => Value (2));
   end To_C;

   function From_C
     (Value : C.Float32_Vec3; Operation : String)
      return OpenCV.Core.Float32_Vec3.Vector
   is (Result_32 (Value.Component_0, Operation),
       Result_32 (Value.Component_1, Operation),
       Result_32 (Value.Component_2, Operation));

   function From_C
     (Value : C.Float64_Vec3; Operation : String)
      return OpenCV.Core.Float64_Vec3.Vector
   is (Result_64 (Value.Component_0, Operation),
       Result_64 (Value.Component_1, Operation),
       Result_64 (Value.Component_2, Operation));

   function To_C
     (Value : OpenCV.Core.Float32_Matx3x3.Matrix; Operation : String)
      return C.Float32_Matx33
   is
      Result : C.Float32_Matx33;
   begin
      for Row in Value'Range (1) loop
         for Column in Value'Range (2) loop
            Require_Finite (Value (Row, Column), Operation);
            Result.Values (Row * 3 + Column) :=
              C.C_Float32 (Value (Row, Column));
         end loop;
      end loop;
      return Result;
   end To_C;

   function To_C
     (Value : OpenCV.Core.Float64_Matx3x3.Matrix; Operation : String)
      return C.Float64_Matx33
   is
      Result : C.Float64_Matx33;
   begin
      for Row in Value'Range (1) loop
         for Column in Value'Range (2) loop
            Require_Finite (Value (Row, Column), Operation);
            Result.Values (Row * 3 + Column) := Value (Row, Column);
         end loop;
      end loop;
      return Result;
   end To_C;

   function From_C
     (Value : C.Float32_Matx33; Operation : String)
      return OpenCV.Core.Float32_Matx3x3.Matrix
   is
      Result : OpenCV.Core.Float32_Matx3x3.Matrix;
   begin
      for Row in Result'Range (1) loop
         for Column in Result'Range (2) loop
            Result (Row, Column) :=
              Result_32 (Value.Values (Row * 3 + Column), Operation);
         end loop;
      end loop;
      return Result;
   end From_C;

   function From_C
     (Value : C.Float64_Matx33; Operation : String)
      return OpenCV.Core.Float64_Matx3x3.Matrix
   is
      Result : OpenCV.Core.Float64_Matx3x3.Matrix;
   begin
      for Row in Result'Range (1) loop
         for Column in Result'Range (2) loop
            Result (Row, Column) :=
              Result_64 (Value.Values (Row * 3 + Column), Operation);
         end loop;
      end loop;
      return Result;
   end From_C;

   --  Stored transformations are already finite, so no check is repeated.
   function To_C (Transform : Float32_Affine3) return C.Float32_Matx44 is
      Result : C.Float32_Matx44;
   begin
      for Row in Transform.Matrix'Range (1) loop
         for Column in Transform.Matrix'Range (2) loop
            Result.Values (Row * 4 + Column) :=
              C.C_Float32 (Transform.Matrix (Row, Column));
         end loop;
      end loop;
      return Result;
   end To_C;

   function To_C (Transform : Float64_Affine3) return C.Float64_Matx44 is
      Result : C.Float64_Matx44;
   begin
      for Row in Transform.Matrix'Range (1) loop
         for Column in Transform.Matrix'Range (2) loop
            Result.Values (Row * 4 + Column) := Transform.Matrix (Row, Column);
         end loop;
      end loop;
      return Result;
   end To_C;

   function From_C
     (Value : C.Float32_Matx44; Operation : String) return Float32_Affine3
   is
      Result : Float32_Affine3;
   begin
      for Row in Result.Matrix'Range (1) loop
         for Column in Result.Matrix'Range (2) loop
            Result.Matrix (Row, Column) :=
              Result_32 (Value.Values (Row * 4 + Column), Operation);
         end loop;
      end loop;
      return Result;
   end From_C;

   function From_C
     (Value : C.Float64_Matx44; Operation : String) return Float64_Affine3
   is
      Result : Float64_Affine3;
   begin
      for Row in Result.Matrix'Range (1) loop
         for Column in Result.Matrix'Range (2) loop
            Result.Matrix (Row, Column) :=
              Result_64 (Value.Values (Row * 4 + Column), Operation);
         end loop;
      end loop;
      return Result;
   end From_C;

   --  True when R is orthonormal within Tolerance with a positive
   --  determinant. Tolerance is in 0.0 .. 1.0, so an element of magnitude
   --  above 2.0 can never qualify; rejecting it first avoids overflow.
   function Is_Proper_Rotation
     (R : Real_Matrix; Tolerance : Long_Float) return Boolean is
   begin
      if (for some Element of R => abs Element > 2.0) then
         return False;
      end if;
      for I in 0 .. 2 loop
         for J in 0 .. 2 loop
            declare
               Sum : Long_Float := 0.0;
            begin
               for K in 0 .. 2 loop
                  Sum := Sum + R (I, K) * R (J, K);
               end loop;
               if abs (Sum - (if I = J then 1.0 else 0.0)) > Tolerance then
                  return False;
               end if;
            end;
         end loop;
      end loop;
      return
        R (0, 0)
        * (R (1, 1) * R (2, 2) - R (1, 2) * R (2, 1))
        - R (0, 1) * (R (1, 0) * R (2, 2) - R (1, 2) * R (2, 0))
        + R (0, 2) * (R (1, 0) * R (2, 1) - R (1, 1) * R (2, 0))
        > 0.0;
   end Is_Proper_Rotation;

   function Real_Linear (Transform : Float32_Affine3) return Real_Matrix is
      Result : Real_Matrix;
   begin
      for Row in Result'Range (1) loop
         for Column in Result'Range (2) loop
            Result (Row, Column) :=
              Long_Float (Transform.Matrix (Row, Column));
         end loop;
      end loop;
      return Result;
   end Real_Linear;

   function Real_Linear (Transform : Float64_Affine3) return Real_Matrix is
      Result : Real_Matrix;
   begin
      for Row in Result'Range (1) loop
         for Column in Result'Range (2) loop
            Result (Row, Column) :=
              Long_Float (Transform.Matrix (Row, Column));
         end loop;
      end loop;
      return Result;
   end Real_Linear;

   procedure Require_Tolerance (Value : Long_Float; Operation : String) is
   begin
      if not (Value >= 0.0 and then Value <= 1.0) then
         Raise_Error (Operation, "tolerance must be in 0.0 .. 1.0");
      end if;
   end Require_Tolerance;

   --  Rejects an exactly singular linear part, and with a positive Tolerance
   --  an ill-conditioned one from its native singular values. For the latter
   --  the matrix is first divided by its largest element magnitude: the ratio
   --  is unchanged and the native decomposition cannot overflow for extreme
   --  but finite scales.
   procedure Require_Invertible
     (Linear : Real_Matrix; Tolerance : Long_Float; Operation : String)
   is
      Largest : Long_Float := 0.0;
      Scaled  : aliased C.Float64_Matx33;
      Values  : aliased C.Float64_Vec3;
   begin
      --  Rounding lets a rank-deficient matrix give a small nonzero singular
      --  value or LU pivot, so exact singularity is decided exactly first.
      if Exact.Is_Singular (Linear) then
         Raise_Error (Operation, "linear part is singular");
      end if;
      --  Rounding and underflow in the native singular values must not
      --  reject anything further when the caller disables this limit.
      if Tolerance = 0.0 then
         return;
      end if;
      for Element of Linear loop
         Largest := Long_Float'Max (Largest, abs Element);
      end loop;
      for Row in Linear'Range (1) loop
         for Column in Linear'Range (2) loop
            Scaled.Values (Row * 3 + Column) :=
              C.C_Float64 (Linear (Row, Column) / Largest);
         end loop;
      end loop;
      Raise_On_Error
        (C.Affine3_Linear_Singular_Values (Scaled'Access, Values'Access),
         Operation);
      --  Values are returned largest first.
      if not (Long_Float (Values.Component_2)
              > Tolerance * Long_Float (Values.Component_0))
      then
         Raise_Error
           (Operation, "linear part is ill-conditioned for the tolerance");
      end if;
   end Require_Invertible;

   --  From_Quaternion and Rotate_By_Quaternion document rejection of a norm
   --  that overflows. To_Rotation_Matrix needs only the direction and accepts
   --  such input, so Norm, which reports the overflow, is evaluated first.
   function Rotation_Of
     (Value : Q.Float32_Quaternion) return OpenCV.Core.Float32_Matx3x3.Matrix
   is
      Unused_Norm : constant Float32_Value := Q.Norm (Value);
   begin
      return Q.To_Rotation_Matrix (Value);
   end Rotation_Of;

   function Rotation_Of
     (Value : Q.Float64_Quaternion) return OpenCV.Core.Float64_Matx3x3.Matrix
   is
      Unused_Norm : constant Float64_Value := Q.Norm (Value);
   begin
      return Q.To_Rotation_Matrix (Value);
   end Rotation_Of;

   --  Single-precision operations.

   function Identity return Float32_Affine3 is
      Operation : constant String := "Float32 affine identity";
      Result    : aliased C.Float32_Matx44;
   begin
      Raise_On_Error (C.Float32_Affine3_Identity (Result'Access), Operation);
      return From_C (Result, Operation);
   end Identity;

   function From_Matrix
     (Matrix : OpenCV.Core.Float32_Matx4x4.Matrix) return Float32_Affine3
   is
      Operation : constant String := "Float32 affine from matrix";
      Defect    : constant Matrix_Defect := Defect_Of (Matrix);
      Source    : aliased C.Float32_Matx44;
      Result    : aliased C.Float32_Matx44;
   begin
      if Defect /= No_Defect then
         Raise_Error (Operation, Description (Defect));
      end if;
      for Row in Matrix'Range (1) loop
         for Column in Matrix'Range (2) loop
            Source.Values (Row * 4 + Column) :=
              C.C_Float32 (Matrix (Row, Column));
         end loop;
      end loop;
      Raise_On_Error
        (C.Float32_Affine3_From_Matrix (Source'Access, Result'Access),
         Operation);
      return From_C (Result, Operation);
   end From_Matrix;

   function From_Linear
     (Linear      : OpenCV.Core.Float32_Matx3x3.Matrix;
      Translation : OpenCV.Core.Float32_Vec3.Vector := (0.0, 0.0, 0.0))
      return Float32_Affine3
   is
      Operation : constant String := "Float32 affine from linear part";
      L         : aliased constant C.Float32_Matx33 :=
        To_C (Linear, Operation);
      T         : aliased constant C.Float32_Vec3 :=
        To_C (Translation, Operation);
      Result    : aliased C.Float32_Matx44;
   begin
      Raise_On_Error
        (C.Float32_Affine3_From_Linear (L'Access, T'Access, Result'Access),
         Operation);
      return From_C (Result, Operation);
   end From_Linear;

   function From_Rotation_Vector
     (Rotation    : OpenCV.Core.Float32_Vec3.Vector;
      Translation : OpenCV.Core.Float32_Vec3.Vector := (0.0, 0.0, 0.0))
      return Float32_Affine3
   is
      Operation : constant String := "Float32 affine from rotation vector";
      R         : aliased constant C.Float32_Vec3 :=
        To_C (Rotation, Operation);
      T         : aliased constant C.Float32_Vec3 :=
        To_C (Translation, Operation);
      Result    : aliased C.Float32_Matx44;
   begin
      Raise_On_Error
        (C.Float32_Affine3_From_Rotation_Vector
           (R'Access, T'Access, Result'Access),
         Operation);
      return From_C (Result, Operation);
   end From_Rotation_Vector;

   function From_Quaternion
     (Rotation    : Q.Float32_Quaternion;
      Translation : OpenCV.Core.Float32_Vec3.Vector := (0.0, 0.0, 0.0))
      return Float32_Affine3 is
   begin
      return From_Linear (Rotation_Of (Rotation), Translation);
   end From_Quaternion;

   function To_Matrix
     (Transform : Float32_Affine3) return OpenCV.Core.Float32_Matx4x4.Matrix is
   begin
      return Transform.Matrix;
   end To_Matrix;

   function Linear_Part
     (Transform : Float32_Affine3) return OpenCV.Core.Float32_Matx3x3.Matrix
   is
      Operation : constant String := "Float32 affine linear part";
      Source    : aliased constant C.Float32_Matx44 := To_C (Transform);
      Result    : aliased C.Float32_Matx33;
   begin
      Raise_On_Error
        (C.Float32_Affine3_Linear (Source'Access, Result'Access), Operation);
      return From_C (Result, Operation);
   end Linear_Part;

   function Translation
     (Transform : Float32_Affine3) return OpenCV.Core.Float32_Vec3.Vector
   is
      Operation : constant String := "Float32 affine translation";
      Source    : aliased constant C.Float32_Matx44 := To_C (Transform);
      Result    : aliased C.Float32_Vec3;
   begin
      Raise_On_Error
        (C.Float32_Affine3_Translation (Source'Access, Result'Access),
         Operation);
      return From_C (Result, Operation);
   end Translation;

   function "*" (Left, Right : Float32_Affine3) return Float32_Affine3 is
      Operation : constant String := "Float32 affine multiply";
      L         : aliased constant C.Float32_Matx44 := To_C (Left);
      R         : aliased constant C.Float32_Matx44 := To_C (Right);
      Result    : aliased C.Float32_Matx44;
   begin
      Raise_On_Error
        (C.Float32_Affine3_Multiply (L'Access, R'Access, Result'Access),
         Operation);
      return From_C (Result, Operation);
   end "*";

   function Compose (First, Second : Float32_Affine3) return Float32_Affine3 is
   begin
      return Second * First;
   end Compose;

   function Inverse
     (Transform : Float32_Affine3;
      Tolerance : Float32_Value := Float32_Singular_Tolerance)
      return Float32_Affine3
   is
      Operation : constant String := "Float32 affine inverse";
      Source    : aliased constant C.Float32_Matx44 := To_C (Transform);
      Result    : aliased C.Float32_Matx44;
   begin
      Require_Finite (Tolerance, Operation);
      Require_Tolerance (Long_Float (Tolerance), Operation);
      Require_Invertible
        (Real_Linear (Transform), Long_Float (Tolerance), Operation);
      Raise_On_Error
        (C.Float32_Affine3_Inverse (Source'Access, Result'Access), Operation);
      --  Native LU reports a rejected pivot as an all-zero matrix.
      if Result.Values (15) = 0.0 then
         Raise_Error (Operation, "native LU rejected the matrix as singular");
      end if;
      return From_C (Result, Operation);
   end Inverse;

   function Transform_Point
     (Transform : Float32_Affine3; Point : OpenCV.Core.Float32_Vec3.Vector)
      return OpenCV.Core.Float32_Vec3.Vector
   is
      Operation : constant String := "Float32 affine transform point";
      Source    : aliased constant C.Float32_Matx44 := To_C (Transform);
      P         : aliased constant C.Float32_Vec3 := To_C (Point, Operation);
      Result    : aliased C.Float32_Vec3;
   begin
      Raise_On_Error
        (C.Float32_Affine3_Transform_Point
           (Source'Access, P'Access, Result'Access),
         Operation);
      return From_C (Result, Operation);
   end Transform_Point;

   function Transform_Vector
     (Transform : Float32_Affine3; Vector : OpenCV.Core.Float32_Vec3.Vector)
      return OpenCV.Core.Float32_Vec3.Vector
   is
      Operation : constant String := "Float32 affine transform vector";
      Source    : aliased constant C.Float32_Matx44 := To_C (Transform);
      V         : aliased constant C.Float32_Vec3 := To_C (Vector, Operation);
      Result    : aliased C.Float32_Vec3;
   begin
      Raise_On_Error
        (C.Float32_Affine3_Transform_Vector
           (Source'Access, V'Access, Result'Access),
         Operation);
      return From_C (Result, Operation);
   end Transform_Vector;

   function Rotate
     (Transform : Float32_Affine3; Rotation : OpenCV.Core.Float32_Vec3.Vector)
      return Float32_Affine3
   is
      Operation : constant String := "Float32 affine rotate";
      Source    : aliased constant C.Float32_Matx44 := To_C (Transform);
      R         : aliased constant C.Float32_Vec3 :=
        To_C (Rotation, Operation);
      Result    : aliased C.Float32_Matx44;
   begin
      Raise_On_Error
        (C.Float32_Affine3_Rotate_Vector
           (Source'Access, R'Access, Result'Access),
         Operation);
      return From_C (Result, Operation);
   end Rotate;

   function Rotate_By_Matrix
     (Transform : Float32_Affine3;
      Rotation  : OpenCV.Core.Float32_Matx3x3.Matrix) return Float32_Affine3
   is
      Operation : constant String := "Float32 affine rotate by matrix";
      Source    : aliased constant C.Float32_Matx44 := To_C (Transform);
      R         : aliased constant C.Float32_Matx33 :=
        To_C (Rotation, Operation);
      Real      : Real_Matrix;
      Result    : aliased C.Float32_Matx44;
   begin
      for Row in Real'Range (1) loop
         for Column in Real'Range (2) loop
            Real (Row, Column) := Long_Float (Rotation (Row, Column));
         end loop;
      end loop;
      if not Is_Proper_Rotation (Real, Float32_Rigid_Tolerance) then
         Raise_Error
           (Operation, "matrix is not a proper orthonormal rotation matrix");
      end if;
      Raise_On_Error
        (C.Float32_Affine3_Rotate_Matrix
           (Source'Access, R'Access, Result'Access),
         Operation);
      return From_C (Result, Operation);
   end Rotate_By_Matrix;

   function Rotate_By_Quaternion
     (Transform : Float32_Affine3; Rotation : Q.Float32_Quaternion)
      return Float32_Affine3 is
   begin
      return Rotate_By_Matrix (Transform, Rotation_Of (Rotation));
   end Rotate_By_Quaternion;

   function Translate
     (Transform : Float32_Affine3; Offset : OpenCV.Core.Float32_Vec3.Vector)
      return Float32_Affine3
   is
      Operation : constant String := "Float32 affine translate";
      Source    : aliased constant C.Float32_Matx44 := To_C (Transform);
      O         : aliased constant C.Float32_Vec3 := To_C (Offset, Operation);
      Result    : aliased C.Float32_Matx44;
   begin
      Raise_On_Error
        (C.Float32_Affine3_Translate (Source'Access, O'Access, Result'Access),
         Operation);
      return From_C (Result, Operation);
   end Translate;

   function Is_Rigid
     (Transform : Float32_Affine3;
      Tolerance : Float32_Value := Float32_Rigid_Tolerance) return Boolean
   is
      Operation : constant String := "Float32 affine rigid test";
   begin
      Require_Finite (Tolerance, Operation);
      Require_Tolerance (Long_Float (Tolerance), Operation);
      return
        Is_Proper_Rotation (Real_Linear (Transform), Long_Float (Tolerance));
   end Is_Rigid;

   --  Double-precision operations.

   function Identity return Float64_Affine3 is
      Operation : constant String := "Float64 affine identity";
      Result    : aliased C.Float64_Matx44;
   begin
      Raise_On_Error (C.Float64_Affine3_Identity (Result'Access), Operation);
      return From_C (Result, Operation);
   end Identity;

   function From_Matrix
     (Matrix : OpenCV.Core.Float64_Matx4x4.Matrix) return Float64_Affine3
   is
      Operation : constant String := "Float64 affine from matrix";
      Defect    : constant Matrix_Defect := Defect_Of (Matrix);
      Source    : aliased C.Float64_Matx44;
      Result    : aliased C.Float64_Matx44;
   begin
      if Defect /= No_Defect then
         Raise_Error (Operation, Description (Defect));
      end if;
      for Row in Matrix'Range (1) loop
         for Column in Matrix'Range (2) loop
            Source.Values (Row * 4 + Column) := Matrix (Row, Column);
         end loop;
      end loop;
      Raise_On_Error
        (C.Float64_Affine3_From_Matrix (Source'Access, Result'Access),
         Operation);
      return From_C (Result, Operation);
   end From_Matrix;

   function From_Linear
     (Linear      : OpenCV.Core.Float64_Matx3x3.Matrix;
      Translation : OpenCV.Core.Float64_Vec3.Vector := (0.0, 0.0, 0.0))
      return Float64_Affine3
   is
      Operation : constant String := "Float64 affine from linear part";
      L         : aliased constant C.Float64_Matx33 :=
        To_C (Linear, Operation);
      T         : aliased constant C.Float64_Vec3 :=
        To_C (Translation, Operation);
      Result    : aliased C.Float64_Matx44;
   begin
      Raise_On_Error
        (C.Float64_Affine3_From_Linear (L'Access, T'Access, Result'Access),
         Operation);
      return From_C (Result, Operation);
   end From_Linear;

   function From_Rotation_Vector
     (Rotation    : OpenCV.Core.Float64_Vec3.Vector;
      Translation : OpenCV.Core.Float64_Vec3.Vector := (0.0, 0.0, 0.0))
      return Float64_Affine3
   is
      Operation : constant String := "Float64 affine from rotation vector";
      R         : aliased constant C.Float64_Vec3 :=
        To_C (Rotation, Operation);
      T         : aliased constant C.Float64_Vec3 :=
        To_C (Translation, Operation);
      Result    : aliased C.Float64_Matx44;
   begin
      Raise_On_Error
        (C.Float64_Affine3_From_Rotation_Vector
           (R'Access, T'Access, Result'Access),
         Operation);
      return From_C (Result, Operation);
   end From_Rotation_Vector;

   function From_Quaternion
     (Rotation    : Q.Float64_Quaternion;
      Translation : OpenCV.Core.Float64_Vec3.Vector := (0.0, 0.0, 0.0))
      return Float64_Affine3 is
   begin
      return From_Linear (Rotation_Of (Rotation), Translation);
   end From_Quaternion;

   function To_Matrix
     (Transform : Float64_Affine3) return OpenCV.Core.Float64_Matx4x4.Matrix is
   begin
      return Transform.Matrix;
   end To_Matrix;

   function Linear_Part
     (Transform : Float64_Affine3) return OpenCV.Core.Float64_Matx3x3.Matrix
   is
      Operation : constant String := "Float64 affine linear part";
      Source    : aliased constant C.Float64_Matx44 := To_C (Transform);
      Result    : aliased C.Float64_Matx33;
   begin
      Raise_On_Error
        (C.Float64_Affine3_Linear (Source'Access, Result'Access), Operation);
      return From_C (Result, Operation);
   end Linear_Part;

   function Translation
     (Transform : Float64_Affine3) return OpenCV.Core.Float64_Vec3.Vector
   is
      Operation : constant String := "Float64 affine translation";
      Source    : aliased constant C.Float64_Matx44 := To_C (Transform);
      Result    : aliased C.Float64_Vec3;
   begin
      Raise_On_Error
        (C.Float64_Affine3_Translation (Source'Access, Result'Access),
         Operation);
      return From_C (Result, Operation);
   end Translation;

   function "*" (Left, Right : Float64_Affine3) return Float64_Affine3 is
      Operation : constant String := "Float64 affine multiply";
      L         : aliased constant C.Float64_Matx44 := To_C (Left);
      R         : aliased constant C.Float64_Matx44 := To_C (Right);
      Result    : aliased C.Float64_Matx44;
   begin
      Raise_On_Error
        (C.Float64_Affine3_Multiply (L'Access, R'Access, Result'Access),
         Operation);
      return From_C (Result, Operation);
   end "*";

   function Compose (First, Second : Float64_Affine3) return Float64_Affine3 is
   begin
      return Second * First;
   end Compose;

   function Inverse
     (Transform : Float64_Affine3;
      Tolerance : Float64_Value := Float64_Singular_Tolerance)
      return Float64_Affine3
   is
      Operation : constant String := "Float64 affine inverse";
      Source    : aliased constant C.Float64_Matx44 := To_C (Transform);
      Result    : aliased C.Float64_Matx44;
   begin
      Require_Finite (Tolerance, Operation);
      Require_Tolerance (Long_Float (Tolerance), Operation);
      Require_Invertible
        (Real_Linear (Transform), Long_Float (Tolerance), Operation);
      Raise_On_Error
        (C.Float64_Affine3_Inverse (Source'Access, Result'Access), Operation);
      --  Native LU reports a rejected pivot as an all-zero matrix.
      if Result.Values (15) = 0.0 then
         Raise_Error (Operation, "native LU rejected the matrix as singular");
      end if;
      return From_C (Result, Operation);
   end Inverse;

   function Transform_Point
     (Transform : Float64_Affine3; Point : OpenCV.Core.Float64_Vec3.Vector)
      return OpenCV.Core.Float64_Vec3.Vector
   is
      Operation : constant String := "Float64 affine transform point";
      Source    : aliased constant C.Float64_Matx44 := To_C (Transform);
      P         : aliased constant C.Float64_Vec3 := To_C (Point, Operation);
      Result    : aliased C.Float64_Vec3;
   begin
      Raise_On_Error
        (C.Float64_Affine3_Transform_Point
           (Source'Access, P'Access, Result'Access),
         Operation);
      return From_C (Result, Operation);
   end Transform_Point;

   function Transform_Vector
     (Transform : Float64_Affine3; Vector : OpenCV.Core.Float64_Vec3.Vector)
      return OpenCV.Core.Float64_Vec3.Vector
   is
      Operation : constant String := "Float64 affine transform vector";
      Source    : aliased constant C.Float64_Matx44 := To_C (Transform);
      V         : aliased constant C.Float64_Vec3 := To_C (Vector, Operation);
      Result    : aliased C.Float64_Vec3;
   begin
      Raise_On_Error
        (C.Float64_Affine3_Transform_Vector
           (Source'Access, V'Access, Result'Access),
         Operation);
      return From_C (Result, Operation);
   end Transform_Vector;

   function Rotate
     (Transform : Float64_Affine3; Rotation : OpenCV.Core.Float64_Vec3.Vector)
      return Float64_Affine3
   is
      Operation : constant String := "Float64 affine rotate";
      Source    : aliased constant C.Float64_Matx44 := To_C (Transform);
      R         : aliased constant C.Float64_Vec3 :=
        To_C (Rotation, Operation);
      Result    : aliased C.Float64_Matx44;
   begin
      Raise_On_Error
        (C.Float64_Affine3_Rotate_Vector
           (Source'Access, R'Access, Result'Access),
         Operation);
      return From_C (Result, Operation);
   end Rotate;

   function Rotate_By_Matrix
     (Transform : Float64_Affine3;
      Rotation  : OpenCV.Core.Float64_Matx3x3.Matrix) return Float64_Affine3
   is
      Operation : constant String := "Float64 affine rotate by matrix";
      Source    : aliased constant C.Float64_Matx44 := To_C (Transform);
      R         : aliased constant C.Float64_Matx33 :=
        To_C (Rotation, Operation);
      Real      : Real_Matrix;
      Result    : aliased C.Float64_Matx44;
   begin
      for Row in Real'Range (1) loop
         for Column in Real'Range (2) loop
            Real (Row, Column) := Long_Float (Rotation (Row, Column));
         end loop;
      end loop;
      if not Is_Proper_Rotation (Real, Float64_Rigid_Tolerance) then
         Raise_Error
           (Operation, "matrix is not a proper orthonormal rotation matrix");
      end if;
      Raise_On_Error
        (C.Float64_Affine3_Rotate_Matrix
           (Source'Access, R'Access, Result'Access),
         Operation);
      return From_C (Result, Operation);
   end Rotate_By_Matrix;

   function Rotate_By_Quaternion
     (Transform : Float64_Affine3; Rotation : Q.Float64_Quaternion)
      return Float64_Affine3 is
   begin
      return Rotate_By_Matrix (Transform, Rotation_Of (Rotation));
   end Rotate_By_Quaternion;

   function Translate
     (Transform : Float64_Affine3; Offset : OpenCV.Core.Float64_Vec3.Vector)
      return Float64_Affine3
   is
      Operation : constant String := "Float64 affine translate";
      Source    : aliased constant C.Float64_Matx44 := To_C (Transform);
      O         : aliased constant C.Float64_Vec3 := To_C (Offset, Operation);
      Result    : aliased C.Float64_Matx44;
   begin
      Raise_On_Error
        (C.Float64_Affine3_Translate (Source'Access, O'Access, Result'Access),
         Operation);
      return From_C (Result, Operation);
   end Translate;

   function Is_Rigid
     (Transform : Float64_Affine3;
      Tolerance : Float64_Value := Float64_Rigid_Tolerance) return Boolean
   is
      Operation : constant String := "Float64 affine rigid test";
   begin
      Require_Finite (Tolerance, Operation);
      Require_Tolerance (Long_Float (Tolerance), Operation);
      return
        Is_Proper_Rotation (Real_Linear (Transform), Long_Float (Tolerance));
   end Is_Rigid;

   --  Stream attributes. The elements are read one at a time into a plain
   --  matrix, so Item is assigned only once the whole value is validated.
   --
   --  Each element is read as an unsigned integer of the same size, which has
   --  the same stream image. A floating-point 'Read can be inlined from the
   --  runtime with the build's validity checks, which would raise
   --  Constraint_Error for a non-finite element before it can be rejected.

   function To_Real is new
     Ada.Unchecked_Conversion (Interfaces.Unsigned_32, Float32_Value);
   function To_Real is new
     Ada.Unchecked_Conversion (Interfaces.Unsigned_64, Float64_Value);

   procedure Read
     (Stream : not null access Ada.Streams.Root_Stream_Type'Class;
      Item   : out Float32_Affine3)
   is
      Data : OpenCV.Core.Float32_Matx4x4.Matrix;
      Bits : Interfaces.Unsigned_32;
   begin
      for Row in Data'Range (1) loop
         for Column in Data'Range (2) loop
            Interfaces.Unsigned_32'Read (Stream, Bits);
            Data (Row, Column) := To_Real (Bits);
         end loop;
      end loop;
      declare
         Defect : constant Matrix_Defect := Defect_Of (Data);
      begin
         if Defect /= No_Defect then
            raise Ada.IO_Exceptions.Data_Error
              with
                "Float32 affine stream read failed: " & Description (Defect);
         end if;
      end;
      Item := (Matrix => Data);
   end Read;

   procedure Write
     (Stream : not null access Ada.Streams.Root_Stream_Type'Class;
      Item   : Float32_Affine3) is
   begin
      for Element of Item.Matrix loop
         Float32_Value'Write (Stream, Element);
      end loop;
   end Write;

   procedure Read
     (Stream : not null access Ada.Streams.Root_Stream_Type'Class;
      Item   : out Float64_Affine3)
   is
      Data : OpenCV.Core.Float64_Matx4x4.Matrix;
      Bits : Interfaces.Unsigned_64;
   begin
      for Row in Data'Range (1) loop
         for Column in Data'Range (2) loop
            Interfaces.Unsigned_64'Read (Stream, Bits);
            Data (Row, Column) := To_Real (Bits);
         end loop;
      end loop;
      declare
         Defect : constant Matrix_Defect := Defect_Of (Data);
      begin
         if Defect /= No_Defect then
            raise Ada.IO_Exceptions.Data_Error
              with
                "Float64 affine stream read failed: " & Description (Defect);
         end if;
      end;
      Item := (Matrix => Data);
   end Read;

   procedure Write
     (Stream : not null access Ada.Streams.Root_Stream_Type'Class;
      Item   : Float64_Affine3) is
   begin
      for Element of Item.Matrix loop
         Float64_Value'Write (Stream, Element);
      end loop;
   end Write;

end OpenCV.Core.Affine_Transforms;
