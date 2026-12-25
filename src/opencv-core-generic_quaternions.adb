with Ada.Exceptions;
with OpenCV.Core.Float32_Matx3x3;
with OpenCV.Core.Float32_Vec3;
with OpenCV.Core.Float64_Matx3x3;
with OpenCV.Core.Float64_Vec3;
with OpenCV.Core.Generic_Matrix_Vector_Products;
with OpenCV.Core.Quaternions;

package body OpenCV.Core.Generic_Quaternions is

   --  Non-finite inputs are a documented OpenCV_Error raised by
   --  OpenCV.Core.Quaternions, so validity checks must not fire first. The
   --  same applies to an overflowing angle scaling under -gnateF.
   pragma Suppress (Validity_Check);
   pragma Suppress (Overflow_Check);

   --  Bodies here use return statements, not expression functions: GNAT does
   --  not check the dimension of an expression function result.

   use type Quaternions.Float32_Quaternion;
   use type Quaternions.Float64_Quaternion;

   --  The instantiation checks admit exactly binary32 and binary64, so every
   --  conversion between Real_Type and the chosen native precision is exact.
   Single : constant Boolean := Real_Type'Machine_Mantissa = 24;

   package Direction_Products is new
     OpenCV.Core.Generic_Matrix_Vector_Products (Real_Type, Matrices, Vectors);

   --  Formal-package matching ignores dimensions. This statement makes an
   --  axis vector package of a physical quantity illegal.
   procedure Require_Dimensionless_Axis (Axis : in out Vectors.Vector) is
   begin
      Axis (0) := One;
   end Require_Dimensionless_Axis;
   pragma Unreferenced (Require_Dimensionless_Axis);

   function To_32 (Value : Quaternion) return Quaternions.Float32_Quaternion is
   begin
      return
        (W => Float32_Value (Value.W),
         X => Float32_Value (Value.X),
         Y => Float32_Value (Value.Y),
         Z => Float32_Value (Value.Z));
   end To_32;

   function To_64 (Value : Quaternion) return Quaternions.Float64_Quaternion is
   begin
      return
        (W => Float64_Value (Value.W),
         X => Float64_Value (Value.X),
         Y => Float64_Value (Value.Y),
         Z => Float64_Value (Value.Z));
   end To_64;

   function From_32 (Value : Quaternions.Float32_Quaternion) return Quaternion
   is
   begin
      return
        (W => Real_Type (Value.W),
         X => Real_Type (Value.X),
         Y => Real_Type (Value.Y),
         Z => Real_Type (Value.Z));
   end From_32;

   function From_64 (Value : Quaternions.Float64_Quaternion) return Quaternion
   is
   begin
      return
        (W => Real_Type (Value.W),
         X => Real_Type (Value.X),
         Y => Real_Type (Value.Y),
         Z => Real_Type (Value.Z));
   end From_64;

   function Is_Available return Boolean is
   begin
      return Quaternions.Is_Available;
   end Is_Available;

   function "+" (Left, Right : Quaternion) return Quaternion is
   begin
      if Single then
         return From_32 (To_32 (Left) + To_32 (Right));
      else
         return From_64 (To_64 (Left) + To_64 (Right));
      end if;
   end "+";

   function "-" (Left, Right : Quaternion) return Quaternion is
   begin
      if Single then
         return From_32 (To_32 (Left) - To_32 (Right));
      else
         return From_64 (To_64 (Left) - To_64 (Right));
      end if;
   end "-";

   function "-" (Right : Quaternion) return Quaternion is
   begin
      if Single then
         return From_32 (-To_32 (Right));
      else
         return From_64 (-To_64 (Right));
      end if;
   end "-";

   function "*" (Left, Right : Quaternion) return Quaternion is
   begin
      if Single then
         return From_32 (To_32 (Left) * To_32 (Right));
      else
         return From_64 (To_64 (Left) * To_64 (Right));
      end if;
   end "*";

   function Compose (First, Second : Quaternion) return Quaternion is
   begin
      if Single then
         return From_32 (Quaternions.Compose (To_32 (First), To_32 (Second)));
      else
         return From_64 (Quaternions.Compose (To_64 (First), To_64 (Second)));
      end if;
   end Compose;

   function Conjugate (Value : Quaternion) return Quaternion is
   begin
      if Single then
         return From_32 (Quaternions.Conjugate (To_32 (Value)));
      else
         return From_64 (Quaternions.Conjugate (To_64 (Value)));
      end if;
   end Conjugate;

   function Inverse (Value : Quaternion) return Quaternion is
   begin
      if Single then
         return From_32 (Quaternions.Inverse (To_32 (Value)));
      else
         return From_64 (Quaternions.Inverse (To_64 (Value)));
      end if;
   end Inverse;

   function Norm (Value : Quaternion) return Real_Type is
   begin
      if Single then
         return Real_Type (Quaternions.Norm (To_32 (Value)));
      else
         return Real_Type (Quaternions.Norm (To_64 (Value)));
      end if;
   end Norm;

   function Normalize (Value : Quaternion) return Quaternion is
   begin
      if Single then
         return From_32 (Quaternions.Normalize (To_32 (Value)));
      else
         return From_64 (Quaternions.Normalize (To_64 (Value)));
      end if;
   end Normalize;

   function Dot (Left, Right : Quaternion) return Real_Type is
   begin
      if Single then
         return Real_Type (Quaternions.Dot (To_32 (Left), To_32 (Right)));
      else
         return Real_Type (Quaternions.Dot (To_64 (Left), To_64 (Right)));
      end if;
   end Dot;

   function From_Rotation_Matrix (Matrix : Matrices.Matrix) return Quaternion
   is
   begin
      if Single then
         declare
            Native : OpenCV.Core.Float32_Matx3x3.Matrix;
         begin
            for Row in Matrices.Row_Index loop
               for Column in Matrices.Column_Index loop
                  Native (Row, Column) := Float32_Value (Matrix (Row, Column));
               end loop;
            end loop;
            return From_32 (Quaternions.From_Rotation_Matrix (Native));
         end;
      else
         declare
            Native : OpenCV.Core.Float64_Matx3x3.Matrix;
         begin
            for Row in Matrices.Row_Index loop
               for Column in Matrices.Column_Index loop
                  Native (Row, Column) := Float64_Value (Matrix (Row, Column));
               end loop;
            end loop;
            return From_64 (Quaternions.From_Rotation_Matrix (Native));
         end;
      end if;
   end From_Rotation_Matrix;

   function To_Rotation_Matrix (Value : Quaternion) return Matrices.Matrix is
      Result : Matrices.Matrix;
   begin
      --  Assigning a plain number to each element also makes a dimensioned
      --  matrix package illegal.
      if Single then
         declare
            Native : constant OpenCV.Core.Float32_Matx3x3.Matrix :=
              Quaternions.To_Rotation_Matrix (To_32 (Value));
         begin
            for Row in Matrices.Row_Index loop
               for Column in Matrices.Column_Index loop
                  Result (Row, Column) := Real_Type (Native (Row, Column));
               end loop;
            end loop;
         end;
      else
         declare
            Native : constant OpenCV.Core.Float64_Matx3x3.Matrix :=
              Quaternions.To_Rotation_Matrix (To_64 (Value));
         begin
            for Row in Matrices.Row_Index loop
               for Column in Matrices.Column_Index loop
                  Result (Row, Column) := Real_Type (Native (Row, Column));
               end loop;
            end loop;
         end;
      end if;
      return Result;
   end To_Rotation_Matrix;

   function Rotate
     (Value : Quaternion; Vector : Vectors.Vector) return Vectors.Vector is
   begin
      return Direction_Products.Multiply (To_Rotation_Matrix (Value), Vector);
   end Rotate;

   function Slerp (Start, Finish : Quaternion; T : Fraction) return Quaternion
   is
   begin
      if Single then
         return
           From_32
             (Quaternions.Slerp
                (To_32 (Start), To_32 (Finish), Float32_Value (T)));
      else
         return
           From_64
             (Quaternions.Slerp
                (To_64 (Start), To_64 (Finish), Float64_Value (T)));
      end if;
   end Slerp;

   function Nlerp (Start, Finish : Quaternion; T : Fraction) return Quaternion
   is
   begin
      if Single then
         return
           From_32
             (Quaternions.Nlerp
                (To_32 (Start), To_32 (Finish), Float32_Value (T)));
      else
         return
           From_64
             (Quaternions.Nlerp
                (To_64 (Start), To_64 (Finish), Float64_Value (T)));
      end if;
   end Nlerp;

   function Same_Rotation
     (Left, Right : Quaternion;
      Tolerance   : Tolerance_Value := Default_Tolerance) return Boolean is
   begin
      if Single then
         return
           Quaternions.Same_Rotation
             (To_32 (Left), To_32 (Right), Float32_Value (Tolerance));
      else
         return
           Quaternions.Same_Rotation
             (To_64 (Left), To_64 (Right), Float64_Value (Tolerance));
      end if;
   end Same_Rotation;

   package body Rotations is

      package Products is new
        OpenCV.Core.Generic_Matrix_Vector_Products
          (Real_Type,
           Matrices,
           Quantity_Vectors);

      function Rotate
        (Value : Quaternion; Vector : Quantity_Vectors.Vector)
         return Quantity_Vectors.Vector is
      begin
         return Products.Multiply (To_Rotation_Matrix (Value), Vector);
      end Rotate;

   end Rotations;

   package body Angles is

      --  Angles are divided by One_Radian before they reach native code.
      --  Dimension checks act on the assignment statements below. Native
      --  vectors are filled element by element: these bodies are compiled in
      --  the caller's language version, where either aggregate syntax can
      --  draw a warning or an error.

      --  The formal is Angle_Type'Base, so no range constraint takes part.
      function Is_Finite_Angle (Value : Angle_Type'Base) return Boolean is
      begin
         return Value'Valid and then Value = Value;
      end Is_Finite_Angle;

      procedure Require_Radian (Operation : String) is
      begin
         if not (One_Radian'Valid
                 and then Long_Float (One_Radian) > 0.0
                 and then Long_Float (One_Radian) <= Long_Float'Last)
         then
            Ada.Exceptions.Raise_Exception
              (OpenCV_Error'Identity,
               Operation & " failed: One_Radian must be positive and finite");
         end if;
      end Require_Radian;

      function From_Axis_Angle
        (Axis : Vectors.Vector; Angle : Rotation_Angle) return Quaternion
      is
         Radians : Angle_Type'Base;
      begin
         Require_Radian ("Quaternion From_Axis_Angle");
         Radians := Angle.Value / One_Radian;
         if Single then
            declare
               Native : OpenCV.Core.Float32_Vec3.Vector;
            begin
               for I in Native'Range loop
                  Native (I) := Float32_Value (Axis (I));
               end loop;
               return
                 From_32
                   (Quaternions.From_Axis_Angle
                      (Native, Float32_Value (Radians)));
            end;
         else
            declare
               Native : OpenCV.Core.Float64_Vec3.Vector;
            begin
               for I in Native'Range loop
                  Native (I) := Float64_Value (Axis (I));
               end loop;
               return
                 From_64
                   (Quaternions.From_Axis_Angle
                      (Native, Float64_Value (Radians)));
            end;
         end if;
      end From_Axis_Angle;

      function From_Rotation_Vector
        (Rotation : Angle_Vectors.Vector) return Quaternion
      is
         Radians : array (0 .. 2) of Angle_Type'Base;
      begin
         Require_Radian ("Quaternion From_Rotation_Vector");
         for I in Radians'Range loop
            Radians (I) := Rotation (I) / One_Radian;
         end loop;
         if Single then
            declare
               Native : OpenCV.Core.Float32_Vec3.Vector;
            begin
               for I in Native'Range loop
                  Native (I) := Float32_Value (Radians (I));
               end loop;
               return From_32 (Quaternions.From_Rotation_Vector (Native));
            end;
         else
            declare
               Native : OpenCV.Core.Float64_Vec3.Vector;
            begin
               for I in Native'Range loop
                  Native (I) := Float64_Value (Radians (I));
               end loop;
               return From_64 (Quaternions.From_Rotation_Vector (Native));
            end;
         end if;
      end From_Rotation_Vector;

      function To_Rotation_Vector
        (Value : Quaternion) return Angle_Vectors.Vector
      is
         Operation : constant String := "Quaternion To_Rotation_Vector";
         Radians   : array (0 .. 2) of Angle_Type'Base;
         Result    : Angle_Vectors.Vector;
      begin
         Require_Radian (Operation);
         if Single then
            declare
               Native : constant OpenCV.Core.Float32_Vec3.Vector :=
                 Quaternions.To_Rotation_Vector (To_32 (Value));
            begin
               for I in Radians'Range loop
                  Radians (I) := Angle_Type'Base (Native (I));
               end loop;
            end;
         else
            declare
               Native : constant OpenCV.Core.Float64_Vec3.Vector :=
                 Quaternions.To_Rotation_Vector (To_64 (Value));
            begin
               for I in Radians'Range loop
                  Radians (I) := Angle_Type'Base (Native (I));
               end loop;
            end;
         end if;
         for I in Radians'Range loop
            declare
               --  The constant takes the dimension of One_Radian.
               Scaled : constant Angle_Type'Base := Radians (I) * One_Radian;

               --  The documented Constraint_Error holds even when the
               --  application suppresses checks.
               pragma Unsuppress (Range_Check);
            begin
               --  Finiteness is decided before the value is stored, so that a
               --  range constraint of Angle_Type never disguises overflow.
               if not Is_Finite_Angle (Scaled) then
                  Ada.Exceptions.Raise_Exception
                    (OpenCV_Error'Identity,
                     Operation & " failed: result is not finite");
               end if;
               Result (I) := Scaled;
            end;
         end loop;
         return Result;
      end To_Rotation_Vector;

   end Angles;

end OpenCV.Core.Generic_Quaternions;
