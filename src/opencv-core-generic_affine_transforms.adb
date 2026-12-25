with Ada.Exceptions;
with Ada.IO_Exceptions;
with Ada.Unchecked_Conversion;
with Interfaces;
with OpenCV.Core.Affine_Transforms;
with OpenCV.Core.Float32_Matx3x3;
with OpenCV.Core.Float64_Matx3x3;

package body OpenCV.Core.Generic_Affine_Transforms is

   --  Non-finite inputs are a documented OpenCV_Error, not Constraint_Error,
   --  so validity checks must not fire before 'Valid is tested explicitly.
   --  Likewise an overflowing result under -gnateF.
   pragma Suppress (Validity_Check);
   pragma Suppress (Overflow_Check);

   --  Bodies here use return statements, not expression functions: GNAT does
   --  not check the dimension of an expression function result.

   package Native renames OpenCV.Core.Affine_Transforms;

   use type Native.Float32_Affine3;
   use type Native.Float64_Affine3;

   --  The Quaternions instance admits exactly binary32 and binary64, so every
   --  conversion between Real_Type and the chosen native precision is exact.
   Single : constant Boolean := Real_Type'Machine_Mantissa = 24;

   package Direction_Products is new
     OpenCV.Core.Generic_Matrix_Vector_Products (Real_Type, Matrices, Vectors);

   procedure Raise_Error (Operation, Message : String) is
   begin
      Ada.Exceptions.Raise_Exception
        (OpenCV_Error'Identity, Operation & " failed: " & Message);
   end Raise_Error;

   --  The formals are Real_Type, which is dimensionless, so GNAT accepts a
   --  dimensioned element without a conversion that would erase the dimension.
   function Is_Finite (Value : Real_Type) return Boolean is
   begin
      return Value'Valid and then Value = Value;
   end Is_Finite;

   function Is_Positive (Value : Real_Type) return Boolean is
   begin
      return Value > 0.0;
   end Is_Positive;

   procedure Require_Finite (Value : Positions.Vector; Operation : String) is
   begin
      for Component of Value loop
         if not Is_Finite (Component) then
            Raise_Error (Operation, "input values must be finite");
         end if;
      end loop;
   end Require_Finite;

   --  Componentwise sum of two translations or positions.
   function Sum
     (Left, Right : Positions.Vector; Operation : String)
      return Positions.Vector
   is
      Result : Positions.Vector;
   begin
      for I in Positions.Component_Index loop
         Result (I) := Left (I) + Right (I);
         if not Is_Finite (Result (I)) then
            Raise_Error (Operation, "result is not finite");
         end if;
      end loop;
      return Result;
   end Sum;

   --  The native affine value holding Linear and no translation. From_Linear
   --  rejects non-finite elements with OpenCV_Error.
   function Native_32 (Linear : Matrices.Matrix) return Native.Float32_Affine3
   is
      Value : OpenCV.Core.Float32_Matx3x3.Matrix;
   begin
      for Row in Matrices.Row_Index loop
         for Column in Matrices.Column_Index loop
            Value (Row, Column) := Float32_Value (Linear (Row, Column));
         end loop;
      end loop;
      return Native.From_Linear (Value);
   end Native_32;

   function Native_64 (Linear : Matrices.Matrix) return Native.Float64_Affine3
   is
      Value : OpenCV.Core.Float64_Matx3x3.Matrix;
   begin
      for Row in Matrices.Row_Index loop
         for Column in Matrices.Column_Index loop
            Value (Row, Column) := Float64_Value (Linear (Row, Column));
         end loop;
      end loop;
      return Native.From_Linear (Value);
   end Native_64;

   function Linear_Of (Value : Native.Float32_Affine3) return Matrices.Matrix
   is
      Linear : constant OpenCV.Core.Float32_Matx3x3.Matrix :=
        Native.Linear_Part (Value);
      Result : Matrices.Matrix;
   begin
      for Row in Matrices.Row_Index loop
         for Column in Matrices.Column_Index loop
            Result (Row, Column) := Real_Type (Linear (Row, Column));
         end loop;
      end loop;
      return Result;
   end Linear_Of;

   function Linear_Of (Value : Native.Float64_Affine3) return Matrices.Matrix
   is
      Linear : constant OpenCV.Core.Float64_Matx3x3.Matrix :=
        Native.Linear_Part (Value);
      Result : Matrices.Matrix;
   begin
      for Row in Matrices.Row_Index loop
         for Column in Matrices.Column_Index loop
            Result (Row, Column) := Real_Type (Linear (Row, Column));
         end loop;
      end loop;
      return Result;
   end Linear_Of;

   function Identity return Transform is
      Result : Transform;
   begin
      return Result;
   end Identity;

   function From_Linear
     (Linear : Matrices.Matrix; Translation : Positions.Vector)
      return Transform
   is
      Operation : constant String := "Generic affine From_Linear";
   begin
      for Row in Matrices.Row_Index loop
         for Column in Matrices.Column_Index loop
            if not Is_Finite (Linear (Row, Column)) then
               Raise_Error (Operation, "input values must be finite");
            end if;
         end loop;
      end loop;
      Require_Finite (Translation, Operation);
      return (Linear => Linear, Offset => Translation);
   end From_Linear;

   function From_Rotation_Matrix
     (Rotation : Matrices.Matrix; Translation : Positions.Vector)
      return Transform
   is
      Result : constant Transform := From_Linear (Rotation, Translation);
   begin
      if not Is_Rigid (Result) then
         Raise_Error
           ("Generic affine From_Rotation_Matrix",
            "matrix is not a proper orthonormal rotation matrix");
      end if;
      return Result;
   end From_Rotation_Matrix;

   function From_Quaternion
     (Rotation : Quaternions.Quaternion; Translation : Positions.Vector)
      return Transform
   is
      --  To_Rotation_Matrix needs only the direction, so Norm, which reports
      --  an overflowing norm, is evaluated first.
      Unused_Norm : constant Real_Type := Quaternions.Norm (Rotation);
   begin
      return
        From_Linear (Quaternions.To_Rotation_Matrix (Rotation), Translation);
   end From_Quaternion;

   function Linear_Part (Value : Transform) return Matrices.Matrix is
   begin
      return Value.Linear;
   end Linear_Part;

   function Translation (Value : Transform) return Positions.Vector is
   begin
      return Value.Offset;
   end Translation;

   function "*" (Left, Right : Transform) return Transform is
      Linear : constant Matrices.Matrix :=
        (if Single
         then Linear_Of (Native_32 (Left.Linear) * Native_32 (Right.Linear))
         else Linear_Of (Native_64 (Left.Linear) * Native_64 (Right.Linear)));
   begin
      return
        (Linear => Linear,
         Offset =>
           Sum
             (Position_Products.Multiply (Left.Linear, Right.Offset),
              Left.Offset,
              "Generic affine multiply"));
   end "*";

   function Compose (First, Second : Transform) return Transform is
   begin
      return Second * First;
   end Compose;

   function Inverse
     (Value     : Transform;
      Tolerance : Quaternions.Tolerance_Value := Singular_Tolerance)
      return Transform
   is
      Result : Transform;
      Image  : Positions.Vector;
   begin
      if Single then
         Result.Linear :=
           Linear_Of
             (Native.Inverse
                (Native_32 (Value.Linear), Float32_Value (Tolerance)));
      else
         Result.Linear :=
           Linear_Of
             (Native.Inverse
                (Native_64 (Value.Linear), Float64_Value (Tolerance)));
      end if;
      Image := Position_Products.Multiply (Result.Linear, Value.Offset);
      for I in Positions.Component_Index loop
         --  Exact negation. GNAT 12 does not provide unary "-" for the
         --  element type of a formal package's array here.
         Result.Offset (I) := Image (I) * (-1.0);
      end loop;
      return Result;
   end Inverse;

   function Transform_Point
     (Value : Transform; Point : Positions.Vector) return Positions.Vector is
   begin
      return
        Sum
          (Position_Products.Multiply (Value.Linear, Point),
           Value.Offset,
           "Generic affine Transform_Point");
   end Transform_Point;

   function Transform_Vector
     (Value : Transform; Vector : Vectors.Vector) return Vectors.Vector is
   begin
      return Direction_Products.Multiply (Value.Linear, Vector);
   end Transform_Vector;

   function Is_Rigid
     (Value     : Transform;
      Tolerance : Quaternions.Tolerance_Value := Rigid_Tolerance)
      return Boolean is
   begin
      if Single then
         return
           Native.Is_Rigid
             (Native_32 (Value.Linear), Float32_Value (Tolerance));
      else
         return
           Native.Is_Rigid
             (Native_64 (Value.Linear), Float64_Value (Tolerance));
      end if;
   end Is_Rigid;

   function Rotation_Matrix (Value : Transform) return Matrices.Matrix is
   begin
      if not Is_Rigid (Value) then
         Raise_Error
           ("Generic affine rotation extraction",
            "transformation is not rigid");
      end if;
      return Value.Linear;
   end Rotation_Matrix;

   function To_Quaternion (Value : Transform) return Quaternions.Quaternion is
   begin
      return Quaternions.From_Rotation_Matrix (Rotation_Matrix (Value));
   end To_Quaternion;

   package body Free_Vectors is

      function Transform_Vector
        (Value : Transform; Vector : Quantities.Vector)
         return Quantities.Vector is
      begin
         return Quantity_Products.Multiply (Value.Linear, Vector);
      end Transform_Vector;

   end Free_Vectors;

   package body Homogeneous is

      --  Public semantic policy for the unit; see the specification.
      procedure Require_Unit (Operation : String) is
      begin
         for I in Positions.Component_Index loop
            if not Is_Finite (Translation_Unit (I))
              or else not Is_Positive (Translation_Unit (I))
              or else Translation_Unit (I) /= Translation_Unit (0)
            then
               Raise_Error
                 (Operation,
                  "translation unit components must be equal, positive and "
                  & "finite");
            end if;
         end loop;
      end Require_Unit;

      function To_Matrix (Value : Transform) return Homogeneous_Matrices.Matrix
      is
         Operation : constant String := "Generic affine To_Matrix";
         Result    : Homogeneous_Matrices.Matrix :=
           (others => (others => 0.0));
      begin
         Require_Unit (Operation);
         for Row in Matrices.Row_Index loop
            for Column in Matrices.Column_Index loop
               Result (Row, Column) := Value.Linear (Row, Column);
            end loop;
            --  A position divided by a position is a plain number.
            Result (Row, 3) := Value.Offset (Row) / Translation_Unit (Row);
            if not Is_Finite (Result (Row, 3)) then
               Raise_Error (Operation, "result is not finite");
            end if;
         end loop;
         Result (3, 3) := 1.0;
         return Result;
      end To_Matrix;

      function From_Matrix
        (Matrix : Homogeneous_Matrices.Matrix) return Transform
      is
         Operation : constant String := "Generic affine From_Matrix";
         Result    : Transform;
      begin
         Require_Unit (Operation);
         for Element of Matrix loop
            if not Is_Finite (Element) then
               Raise_Error (Operation, "input values must be finite");
            end if;
         end loop;
         if Matrix (3, 0) /= 0.0
           or else Matrix (3, 1) /= 0.0
           or else Matrix (3, 2) /= 0.0
           or else Matrix (3, 3) /= 1.0
         then
            Raise_Error (Operation, "matrix row 3 must be (0, 0, 0, 1)");
         end if;
         for Row in Matrices.Row_Index loop
            for Column in Matrices.Column_Index loop
               Result.Linear (Row, Column) := Matrix (Row, Column);
            end loop;
            Result.Offset (Row) := Matrix (Row, 3) * Translation_Unit (Row);
            if not Is_Finite (Result.Offset (Row)) then
               Raise_Error (Operation, "result is not finite");
            end if;
         end loop;
         return Result;
      end From_Matrix;

   end Homogeneous;

   --  Stream attributes, as in OpenCV.Core.Affine_Transforms: elements are
   --  read as unsigned integers of the same size, so that a non-finite element
   --  is rejected here rather than by a validity check in the runtime.

   function To_Real is new
     Ada.Unchecked_Conversion (Interfaces.Unsigned_32, Float32_Value);
   function To_Real is new
     Ada.Unchecked_Conversion (Interfaces.Unsigned_64, Float64_Value);

   function Next
     (Stream : not null access Ada.Streams.Root_Stream_Type'Class)
      return Real_Type is
   begin
      if Single then
         declare
            Bits : Interfaces.Unsigned_32;
         begin
            Interfaces.Unsigned_32'Read (Stream, Bits);
            return Real_Type (To_Real (Bits));
         end;
      else
         declare
            Bits : Interfaces.Unsigned_64;
         begin
            Interfaces.Unsigned_64'Read (Stream, Bits);
            return Real_Type (To_Real (Bits));
         end;
      end if;
   end Next;

   procedure Put
     (Stream : not null access Ada.Streams.Root_Stream_Type'Class;
      Value  : Real_Type) is
   begin
      if Single then
         Float32_Value'Write (Stream, Float32_Value (Value));
      else
         Float64_Value'Write (Stream, Float64_Value (Value));
      end if;
   end Put;

   procedure Read
     (Stream : not null access Ada.Streams.Root_Stream_Type'Class;
      Item   : out Transform)
   is
      Linear : Matrices.Matrix;
      Offset : Numbers;
   begin
      for Row in Matrices.Row_Index loop
         for Column in Matrices.Column_Index loop
            Linear (Row, Column) := Next (Stream);
         end loop;
         Offset (Row) := Next (Stream);
      end loop;
      if (for some Element of Linear => not Is_Finite (Element))
        or else (for some Element of Offset => not Is_Finite (Element))
      then
         raise Ada.IO_Exceptions.Data_Error
           with "Generic affine stream read failed: values must be finite";
      end if;
      Item := (Linear => Linear, Offset => Positions.Vector (Offset));
   end Read;

   procedure Write
     (Stream : not null access Ada.Streams.Root_Stream_Type'Class;
      Item   : Transform)
   is
      Offset : constant Numbers := Numbers (Item.Offset);
   begin
      for Row in Matrices.Row_Index loop
         for Column in Matrices.Column_Index loop
            Put (Stream, Item.Linear (Row, Column));
         end loop;
         Put (Stream, Offset (Row));
      end loop;
   end Write;

end OpenCV.Core.Generic_Affine_Transforms;
