with Ada.Exceptions;

package body OpenCV.Core.Generic_Matrix_Vector_Products is

   --  Non-finite inputs are a documented OpenCV_Error, not Constraint_Error,
   --  so validity checks must not fire before 'Valid is tested explicitly.
   --  Likewise an overflowing result: a consumer building with -gnateF would
   --  otherwise get Constraint_Error before the finiteness test.
   pragma Suppress (Validity_Check);
   pragma Suppress (Overflow_Check);

   --  Bodies here use return statements, not expression functions: GNAT does
   --  not check the dimension of an expression function result.

   Rotation_Tolerance : constant Long_Float :=
     (if Real_Type'Machine_Mantissa <= 24 then 1.0E-4 else 1.0E-8);

   procedure Raise_Error (Operation, Message : String) is
   begin
      Ada.Exceptions.Raise_Exception
        (OpenCV_Error'Identity, Operation & " failed: " & Message);
   end Raise_Error;

   --  The formal is Real_Type, which is dimensionless, so GNAT accepts a
   --  dimensioned element without a conversion that would erase the dimension.
   function Is_Finite (Value : Real_Type) return Boolean is
   begin
      return Value'Valid and then Value = Value;
   end Is_Finite;

   procedure Require_Finite (Value : Matrices.Matrix; Operation : String) is
   begin
      for Row in Matrices.Row_Index loop
         for Column in Matrices.Column_Index loop
            if not Is_Finite (Value (Row, Column)) then
               Raise_Error (Operation, "input values must be finite");
            end if;
         end loop;
      end loop;
   end Require_Finite;

   function Product
     (Left : Matrices.Matrix; Right : Vectors.Vector; Operation : String)
      return Vectors.Vector
   is
      Result : Vectors.Vector;
   begin
      for Component of Right loop
         if not Is_Finite (Component) then
            Raise_Error (Operation, "input values must be finite");
         end if;
      end loop;
      for Row in Vectors.Component_Index loop
         --  Predefined arithmetic on the caller's elements keeps GNAT's
         --  dimension checking: a dimensioned matrix makes this assignment
         --  illegal in the instance. Generic formal operators would not.
         Result (Row) :=
           Left (Row, 0)
           * Right (0)
           + Left (Row, 1) * Right (1)
           + Left (Row, 2) * Right (2);
         if not Is_Finite (Result (Row)) then
            Raise_Error (Operation, "result is not finite");
         end if;
      end loop;
      return Result;
   end Product;

   function Multiply
     (Left : Matrices.Matrix; Right : Vectors.Vector) return Vectors.Vector
   is
      Operation : constant String := "Matrix-vector Multiply";
   begin
      Require_Finite (Left, Operation);
      return Product (Left, Right, Operation);
   end Multiply;

   --  Public semantic policy for Rotate, evaluated in Long_Float: every
   --  element of R * R^T - I within tolerance and det (R) positive.
   function Is_Rotation (Value : Matrices.Matrix) return Boolean is
      R : array (0 .. 2, 0 .. 2) of Long_Float;
   begin
      for Row in Matrices.Row_Index loop
         for Column in Matrices.Column_Index loop
            R (Row, Column) := Long_Float (Value (Row, Column));
         end loop;
      end loop;
      for I in 0 .. 2 loop
         for J in 0 .. 2 loop
            declare
               Sum : Long_Float := 0.0;
            begin
               for K in 0 .. 2 loop
                  Sum := Sum + R (I, K) * R (J, K);
               end loop;
               if abs (Sum - (if I = J then 1.0 else 0.0)) > Rotation_Tolerance
               then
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
   end Is_Rotation;

   function Rotate
     (Rotation : Matrices.Matrix; Vector : Vectors.Vector)
      return Vectors.Vector
   is
      Operation : constant String := "Matrix-vector Rotate";
   begin
      --  A NaN element would pass the orthonormality comparisons.
      Require_Finite (Rotation, Operation);
      if not Is_Rotation (Rotation) then
         Raise_Error
           (Operation, "matrix is not a proper orthonormal rotation matrix");
      end if;
      return Product (Rotation, Vector, Operation);
   end Rotate;

end OpenCV.Core.Generic_Matrix_Vector_Products;
