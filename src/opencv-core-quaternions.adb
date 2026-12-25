with Ada.Exceptions;
with OpenCV.Internal.C_API;

package body OpenCV.Core.Quaternions is

   --  Non-finite inputs are a documented OpenCV_Error, not Constraint_Error,
   --  so validity checks must not fire before 'Valid is tested explicitly.
   --  The same pattern is used by OpenCV.Core.Is_Finite_C_Double.
   pragma Suppress (Validity_Check);

   package C renames OpenCV.Internal.C_API;

   use type C.Status;
   use type C.C_UInt8;
   use type C.C_Float32;
   use type Float32_Value;
   use type Float64_Value;

   procedure Raise_Error (Operation, Message : String) is
   begin
      Ada.Exceptions.Raise_Exception
        (OpenCV_Error'Identity, Operation & " failed: " & Message);
   end Raise_Error;

   procedure Raise_On_Error (Result : C.Status; Operation : String) is
      Known_Error : constant Boolean :=
        Result = C.Error_OpenCV
        or else Result = C.Error_Standard_CPP
        or else Result = C.Error_Unknown
        or else Result = C.Error_Invalid_Argument;
   begin
      if Result = C.Success then
         return;
      end if;

      declare
         Diagnostic  : constant String := C.Last_Error_Message;
         Status_Note : constant String :=
           (if Known_Error
            then ""
            else " (unrecognized shim status" & Result'Image & ")");
      begin
         if Diagnostic'Length = 0 then
            Ada.Exceptions.Raise_Exception
              (OpenCV_Error'Identity, Operation & " failed" & Status_Note);
         else
            Ada.Exceptions.Raise_Exception
              (OpenCV_Error'Identity,
               Operation & " failed" & Status_Note & ": " & Diagnostic);
         end if;
      end;
   end Raise_On_Error;

   function Is_Finite (Value : Float32_Value) return Boolean
   is (Value'Valid and then Value = Value);

   function Is_Finite (Value : Float64_Value) return Boolean
   is (Value'Valid and then Value = Value);

   function Is_Finite (Value : C.C_Float32) return Boolean
   is (Value'Valid and then Value = Value);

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

   procedure Require_Unit_Interval (T : Long_Float; Operation : String) is
   begin
      if not (T >= 0.0 and then T <= 1.0) then
         Raise_Error (Operation, "parameter must be in 0.0 .. 1.0");
      end if;
   end Require_Unit_Interval;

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
   --  public Ada values.

   function To_C
     (Value : Float32_Quaternion; Operation : String)
      return C.Float32_Quaternion is
   begin
      Require_Finite (Value.W, Operation);
      Require_Finite (Value.X, Operation);
      Require_Finite (Value.Y, Operation);
      Require_Finite (Value.Z, Operation);
      return
        (W => C.C_Float32 (Value.W),
         X => C.C_Float32 (Value.X),
         Y => C.C_Float32 (Value.Y),
         Z => C.C_Float32 (Value.Z));
   end To_C;

   function To_C
     (Value : Float64_Quaternion; Operation : String)
      return C.Float64_Quaternion is
   begin
      Require_Finite (Value.W, Operation);
      Require_Finite (Value.X, Operation);
      Require_Finite (Value.Y, Operation);
      Require_Finite (Value.Z, Operation);
      return (W => Value.W, X => Value.X, Y => Value.Y, Z => Value.Z);
   end To_C;

   function From_C
     (Value : C.Float32_Quaternion; Operation : String)
      return Float32_Quaternion
   is (W => Result_32 (Value.W, Operation),
       X => Result_32 (Value.X, Operation),
       Y => Result_32 (Value.Y, Operation),
       Z => Result_32 (Value.Z, Operation));

   function From_C
     (Value : C.Float64_Quaternion; Operation : String)
      return Float64_Quaternion
   is (W => Result_64 (Value.W, Operation),
       X => Result_64 (Value.X, Operation),
       Y => Result_64 (Value.Y, Operation),
       Z => Result_64 (Value.Z, Operation));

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

   --  Rotation matrices cross the ABI row-major: Values (Row * 3 + Column).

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

   --  Public semantic policy for From_Rotation_Matrix: native
   --  createFromRotMat() accepts any 3 x 3 matrix and silently returns a
   --  meaningless quaternion for a non-rotation. Every element of
   --  R * R^T - I must lie within Tolerance and det (R) must be positive.
   --  This is input validation evaluated in Long_Float, not quaternion
   --  mathematics.
   type Real_Matrix is array (0 .. 2, 0 .. 2) of Long_Float;

   function Is_Rotation
     (R : Real_Matrix; Tolerance : Long_Float) return Boolean
   is
      Determinant : constant Long_Float :=
        R (0, 0)
        * (R (1, 1) * R (2, 2) - R (1, 2) * R (2, 1))
        - R (0, 1) * (R (1, 0) * R (2, 2) - R (1, 2) * R (2, 0))
        + R (0, 2) * (R (1, 0) * R (2, 1) - R (1, 1) * R (2, 0));
   begin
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
      return Determinant > 0.0;
   end Is_Rotation;

   function To_C
     (Value : OpenCV.Core.Float32_Matx3x3.Matrix; Operation : String)
      return C.Float32_Matx33
   is
      Result : C.Float32_Matx33;
      Real   : Real_Matrix;
   begin
      for Row in Value'Range (1) loop
         for Column in Value'Range (2) loop
            Require_Finite (Value (Row, Column), Operation);
            Result.Values (Row * 3 + Column) :=
              C.C_Float32 (Value (Row, Column));
            Real (Row, Column) := Long_Float (Value (Row, Column));
         end loop;
      end loop;
      if not Is_Rotation (Real, Float32_Rotation_Matrix_Tolerance) then
         Raise_Error
           (Operation, "matrix is not a proper orthonormal rotation matrix");
      end if;
      return Result;
   end To_C;

   function To_C
     (Value : OpenCV.Core.Float64_Matx3x3.Matrix; Operation : String)
      return C.Float64_Matx33
   is
      Result : C.Float64_Matx33;
      Real   : Real_Matrix;
   begin
      for Row in Value'Range (1) loop
         for Column in Value'Range (2) loop
            Require_Finite (Value (Row, Column), Operation);
            Result.Values (Row * 3 + Column) := Value (Row, Column);
            Real (Row, Column) := Long_Float (Value (Row, Column));
         end loop;
      end loop;
      if not Is_Rotation (Real, Float64_Rotation_Matrix_Tolerance) then
         Raise_Error
           (Operation, "matrix is not a proper orthonormal rotation matrix");
      end if;
      return Result;
   end To_C;

   function Is_Available return Boolean
   is (C.Quaternion_Available /= 0);

   ---------------------------------------------------------------------
   --  Single precision
   ---------------------------------------------------------------------

   type Q32_Binary is
     access function
       (Left, Right : access constant C.Float32_Quaternion;
        Result      : access C.Float32_Quaternion) return C.Status
   with Convention => C;

   type Q32_Unary is
     access function
       (Value  : access constant C.Float32_Quaternion;
        Result : access C.Float32_Quaternion) return C.Status
   with Convention => C;

   function Call
     (Operation   : String;
      Native      : Q32_Binary;
      Left, Right : Float32_Quaternion) return Float32_Quaternion
   is
      L      : aliased constant C.Float32_Quaternion := To_C (Left, Operation);
      R      : aliased constant C.Float32_Quaternion :=
        To_C (Right, Operation);
      Result : aliased C.Float32_Quaternion;
   begin
      Raise_On_Error (Native (L'Access, R'Access, Result'Access), Operation);
      return From_C (Result, Operation);
   end Call;

   function Call
     (Operation : String; Native : Q32_Unary; Value : Float32_Quaternion)
      return Float32_Quaternion
   is
      V      : aliased constant C.Float32_Quaternion :=
        To_C (Value, Operation);
      Result : aliased C.Float32_Quaternion;
   begin
      Raise_On_Error (Native (V'Access, Result'Access), Operation);
      return From_C (Result, Operation);
   end Call;

   function "+" (Left, Right : Float32_Quaternion) return Float32_Quaternion
   is (Call
         ("Quaternion addition",
          C.Float32_Quaternion_Add'Access,
          Left,
          Right));

   function "-" (Left, Right : Float32_Quaternion) return Float32_Quaternion
   is (Call
         ("Quaternion subtraction",
          C.Float32_Quaternion_Subtract'Access,
          Left,
          Right));

   function "-" (Right : Float32_Quaternion) return Float32_Quaternion
   is (Call
         ("Quaternion negation", C.Float32_Quaternion_Negate'Access, Right));

   function "*" (Left, Right : Float32_Quaternion) return Float32_Quaternion
   is (Call
         ("Quaternion multiplication",
          C.Float32_Quaternion_Multiply'Access,
          Left,
          Right));

   function Compose
     (First, Second : Float32_Quaternion) return Float32_Quaternion
   is (Call
         ("Quaternion Compose",
          C.Float32_Quaternion_Multiply'Access,
          Second,
          First));

   function Conjugate (Value : Float32_Quaternion) return Float32_Quaternion
   is (Call
         ("Quaternion Conjugate",
          C.Float32_Quaternion_Conjugate'Access,
          Value));

   function Inverse (Value : Float32_Quaternion) return Float32_Quaternion
   is (Call
         ("Quaternion Inverse", C.Float32_Quaternion_Inverse'Access, Value));

   function Normalize (Value : Float32_Quaternion) return Float32_Quaternion
   is (Call
         ("Quaternion Normalize",
          C.Float32_Quaternion_Normalize'Access,
          Value));

   function Norm (Value : Float32_Quaternion) return Float32_Value is
      Operation : constant String := "Quaternion Norm";
      V         : aliased constant C.Float32_Quaternion :=
        To_C (Value, Operation);
      Result    : aliased C.C_Float32;
   begin
      Raise_On_Error
        (C.Float32_Quaternion_Norm (V'Access, Result'Access), Operation);
      return Result_32 (Result, Operation);
   end Norm;

   function Dot (Left, Right : Float32_Quaternion) return Float32_Value is
      Operation : constant String := "Quaternion Dot";
      L         : aliased constant C.Float32_Quaternion :=
        To_C (Left, Operation);
      R         : aliased constant C.Float32_Quaternion :=
        To_C (Right, Operation);
      Result    : aliased C.C_Float32;
   begin
      Raise_On_Error
        (C.Float32_Quaternion_Dot (L'Access, R'Access, Result'Access),
         Operation);
      return Result_32 (Result, Operation);
   end Dot;

   function From_Axis_Angle
     (Axis : OpenCV.Core.Float32_Vec3.Vector; Angle : Float32_Value)
      return Float32_Quaternion
   is
      Operation : constant String := "Quaternion From_Axis_Angle";
      A         : aliased constant C.Float32_Vec3 := To_C (Axis, Operation);
      Result    : aliased C.Float32_Quaternion;
   begin
      Require_Finite (Angle, Operation);
      Raise_On_Error
        (C.Float32_Quaternion_From_Axis_Angle
           (C.C_Float32 (Angle), A'Access, Result'Access),
         Operation);
      return From_C (Result, Operation);
   end From_Axis_Angle;

   function From_Rotation_Vector
     (Rotation : OpenCV.Core.Float32_Vec3.Vector) return Float32_Quaternion
   is
      Operation : constant String := "Quaternion From_Rotation_Vector";
      R         : aliased constant C.Float32_Vec3 :=
        To_C (Rotation, Operation);
      Result    : aliased C.Float32_Quaternion;
   begin
      Raise_On_Error
        (C.Float32_Quaternion_From_Rotation_Vector (R'Access, Result'Access),
         Operation);
      return From_C (Result, Operation);
   end From_Rotation_Vector;

   function To_Rotation_Vector
     (Value : Float32_Quaternion) return OpenCV.Core.Float32_Vec3.Vector
   is
      Operation : constant String := "Quaternion To_Rotation_Vector";
      V         : aliased constant C.Float32_Quaternion :=
        To_C (Value, Operation);
      Result    : aliased C.Float32_Vec3;
   begin
      Raise_On_Error
        (C.Float32_Quaternion_To_Rotation_Vector (V'Access, Result'Access),
         Operation);
      return From_C (Result, Operation);
   end To_Rotation_Vector;

   function From_Rotation_Matrix
     (Matrix : OpenCV.Core.Float32_Matx3x3.Matrix) return Float32_Quaternion
   is
      Operation : constant String := "Quaternion From_Rotation_Matrix";
      M         : aliased constant C.Float32_Matx33 :=
        To_C (Matrix, Operation);
      Result    : aliased C.Float32_Quaternion;
   begin
      Raise_On_Error
        (C.Float32_Quaternion_From_Rotation_Matrix (M'Access, Result'Access),
         Operation);
      return From_C (Result, Operation);
   end From_Rotation_Matrix;

   function To_Rotation_Matrix
     (Value : Float32_Quaternion) return OpenCV.Core.Float32_Matx3x3.Matrix
   is
      Operation : constant String := "Quaternion To_Rotation_Matrix";
      V         : aliased constant C.Float32_Quaternion :=
        To_C (Value, Operation);
      Result    : aliased C.Float32_Matx33;
   begin
      Raise_On_Error
        (C.Float32_Quaternion_To_Rotation_Matrix (V'Access, Result'Access),
         Operation);
      return From_C (Result, Operation);
   end To_Rotation_Matrix;

   function Rotate
     (Value : Float32_Quaternion; Vector : OpenCV.Core.Float32_Vec3.Vector)
      return OpenCV.Core.Float32_Vec3.Vector
   is
      Operation : constant String := "Quaternion Rotate";
      Q         : aliased constant C.Float32_Quaternion :=
        To_C (Value, Operation);
      V         : aliased constant C.Float32_Vec3 := To_C (Vector, Operation);
      Result    : aliased C.Float32_Vec3;
   begin
      Raise_On_Error
        (C.Float32_Quaternion_Rotate (Q'Access, V'Access, Result'Access),
         Operation);
      return From_C (Result, Operation);
   end Rotate;

   type Q32_Interpolate is
     access function
       (Start, Finish : access constant C.Float32_Quaternion;
        T             : C.C_Float32;
        Result        : access C.Float32_Quaternion) return C.Status
   with Convention => C;

   function Interpolate
     (Operation     : String;
      Native        : Q32_Interpolate;
      Start, Finish : Float32_Quaternion;
      T             : Float32_Value) return Float32_Quaternion
   is
      S      : aliased constant C.Float32_Quaternion :=
        To_C (Start, Operation);
      F      : aliased constant C.Float32_Quaternion :=
        To_C (Finish, Operation);
      Result : aliased C.Float32_Quaternion;
   begin
      Require_Finite (T, Operation);
      Require_Unit_Interval (Long_Float (T), Operation);
      Raise_On_Error
        (Native (S'Access, F'Access, C.C_Float32 (T), Result'Access),
         Operation);
      return From_C (Result, Operation);
   end Interpolate;

   function Slerp
     (Start, Finish : Float32_Quaternion; T : Float32_Value)
      return Float32_Quaternion
   is (Interpolate
         ("Quaternion Slerp",
          C.Float32_Quaternion_Slerp'Access,
          Start,
          Finish,
          T));

   function Nlerp
     (Start, Finish : Float32_Quaternion; T : Float32_Value)
      return Float32_Quaternion
   is (Interpolate
         ("Quaternion Nlerp",
          C.Float32_Quaternion_Nlerp'Access,
          Start,
          Finish,
          T));

   function Same_Rotation
     (Left, Right : Float32_Quaternion; Tolerance : Float32_Value := 1.0E-5)
      return Boolean
   is
      Operation : constant String := "Quaternion Same_Rotation";
   begin
      Require_Finite (Tolerance, Operation);
      Require_Unit_Interval (Long_Float (Tolerance), Operation);
      return abs Dot (Normalize (Left), Normalize (Right)) >= 1.0 - Tolerance;
   end Same_Rotation;

   ---------------------------------------------------------------------
   --  Double precision
   ---------------------------------------------------------------------

   type Q64_Binary is
     access function
       (Left, Right : access constant C.Float64_Quaternion;
        Result      : access C.Float64_Quaternion) return C.Status
   with Convention => C;

   type Q64_Unary is
     access function
       (Value  : access constant C.Float64_Quaternion;
        Result : access C.Float64_Quaternion) return C.Status
   with Convention => C;

   function Call
     (Operation   : String;
      Native      : Q64_Binary;
      Left, Right : Float64_Quaternion) return Float64_Quaternion
   is
      L      : aliased constant C.Float64_Quaternion := To_C (Left, Operation);
      R      : aliased constant C.Float64_Quaternion :=
        To_C (Right, Operation);
      Result : aliased C.Float64_Quaternion;
   begin
      Raise_On_Error (Native (L'Access, R'Access, Result'Access), Operation);
      return From_C (Result, Operation);
   end Call;

   function Call
     (Operation : String; Native : Q64_Unary; Value : Float64_Quaternion)
      return Float64_Quaternion
   is
      V      : aliased constant C.Float64_Quaternion :=
        To_C (Value, Operation);
      Result : aliased C.Float64_Quaternion;
   begin
      Raise_On_Error (Native (V'Access, Result'Access), Operation);
      return From_C (Result, Operation);
   end Call;

   function "+" (Left, Right : Float64_Quaternion) return Float64_Quaternion
   is (Call
         ("Quaternion addition",
          C.Float64_Quaternion_Add'Access,
          Left,
          Right));

   function "-" (Left, Right : Float64_Quaternion) return Float64_Quaternion
   is (Call
         ("Quaternion subtraction",
          C.Float64_Quaternion_Subtract'Access,
          Left,
          Right));

   function "-" (Right : Float64_Quaternion) return Float64_Quaternion
   is (Call
         ("Quaternion negation", C.Float64_Quaternion_Negate'Access, Right));

   function "*" (Left, Right : Float64_Quaternion) return Float64_Quaternion
   is (Call
         ("Quaternion multiplication",
          C.Float64_Quaternion_Multiply'Access,
          Left,
          Right));

   function Compose
     (First, Second : Float64_Quaternion) return Float64_Quaternion
   is (Call
         ("Quaternion Compose",
          C.Float64_Quaternion_Multiply'Access,
          Second,
          First));

   function Conjugate (Value : Float64_Quaternion) return Float64_Quaternion
   is (Call
         ("Quaternion Conjugate",
          C.Float64_Quaternion_Conjugate'Access,
          Value));

   function Inverse (Value : Float64_Quaternion) return Float64_Quaternion
   is (Call
         ("Quaternion Inverse", C.Float64_Quaternion_Inverse'Access, Value));

   function Normalize (Value : Float64_Quaternion) return Float64_Quaternion
   is (Call
         ("Quaternion Normalize",
          C.Float64_Quaternion_Normalize'Access,
          Value));

   function Norm (Value : Float64_Quaternion) return Float64_Value is
      Operation : constant String := "Quaternion Norm";
      V         : aliased constant C.Float64_Quaternion :=
        To_C (Value, Operation);
      Result    : aliased C.C_Float64;
   begin
      Raise_On_Error
        (C.Float64_Quaternion_Norm (V'Access, Result'Access), Operation);
      return Result_64 (Result, Operation);
   end Norm;

   function Dot (Left, Right : Float64_Quaternion) return Float64_Value is
      Operation : constant String := "Quaternion Dot";
      L         : aliased constant C.Float64_Quaternion :=
        To_C (Left, Operation);
      R         : aliased constant C.Float64_Quaternion :=
        To_C (Right, Operation);
      Result    : aliased C.C_Float64;
   begin
      Raise_On_Error
        (C.Float64_Quaternion_Dot (L'Access, R'Access, Result'Access),
         Operation);
      return Result_64 (Result, Operation);
   end Dot;

   function From_Axis_Angle
     (Axis : OpenCV.Core.Float64_Vec3.Vector; Angle : Float64_Value)
      return Float64_Quaternion
   is
      Operation : constant String := "Quaternion From_Axis_Angle";
      A         : aliased constant C.Float64_Vec3 := To_C (Axis, Operation);
      Result    : aliased C.Float64_Quaternion;
   begin
      Require_Finite (Angle, Operation);
      Raise_On_Error
        (C.Float64_Quaternion_From_Axis_Angle (Angle, A'Access, Result'Access),
         Operation);
      return From_C (Result, Operation);
   end From_Axis_Angle;

   function From_Rotation_Vector
     (Rotation : OpenCV.Core.Float64_Vec3.Vector) return Float64_Quaternion
   is
      Operation : constant String := "Quaternion From_Rotation_Vector";
      R         : aliased constant C.Float64_Vec3 :=
        To_C (Rotation, Operation);
      Result    : aliased C.Float64_Quaternion;
   begin
      Raise_On_Error
        (C.Float64_Quaternion_From_Rotation_Vector (R'Access, Result'Access),
         Operation);
      return From_C (Result, Operation);
   end From_Rotation_Vector;

   function To_Rotation_Vector
     (Value : Float64_Quaternion) return OpenCV.Core.Float64_Vec3.Vector
   is
      Operation : constant String := "Quaternion To_Rotation_Vector";
      V         : aliased constant C.Float64_Quaternion :=
        To_C (Value, Operation);
      Result    : aliased C.Float64_Vec3;
   begin
      Raise_On_Error
        (C.Float64_Quaternion_To_Rotation_Vector (V'Access, Result'Access),
         Operation);
      return From_C (Result, Operation);
   end To_Rotation_Vector;

   function From_Rotation_Matrix
     (Matrix : OpenCV.Core.Float64_Matx3x3.Matrix) return Float64_Quaternion
   is
      Operation : constant String := "Quaternion From_Rotation_Matrix";
      M         : aliased constant C.Float64_Matx33 :=
        To_C (Matrix, Operation);
      Result    : aliased C.Float64_Quaternion;
   begin
      Raise_On_Error
        (C.Float64_Quaternion_From_Rotation_Matrix (M'Access, Result'Access),
         Operation);
      return From_C (Result, Operation);
   end From_Rotation_Matrix;

   function To_Rotation_Matrix
     (Value : Float64_Quaternion) return OpenCV.Core.Float64_Matx3x3.Matrix
   is
      Operation : constant String := "Quaternion To_Rotation_Matrix";
      V         : aliased constant C.Float64_Quaternion :=
        To_C (Value, Operation);
      Result    : aliased C.Float64_Matx33;
   begin
      Raise_On_Error
        (C.Float64_Quaternion_To_Rotation_Matrix (V'Access, Result'Access),
         Operation);
      return From_C (Result, Operation);
   end To_Rotation_Matrix;

   function Rotate
     (Value : Float64_Quaternion; Vector : OpenCV.Core.Float64_Vec3.Vector)
      return OpenCV.Core.Float64_Vec3.Vector
   is
      Operation : constant String := "Quaternion Rotate";
      Q         : aliased constant C.Float64_Quaternion :=
        To_C (Value, Operation);
      V         : aliased constant C.Float64_Vec3 := To_C (Vector, Operation);
      Result    : aliased C.Float64_Vec3;
   begin
      Raise_On_Error
        (C.Float64_Quaternion_Rotate (Q'Access, V'Access, Result'Access),
         Operation);
      return From_C (Result, Operation);
   end Rotate;

   type Q64_Interpolate is
     access function
       (Start, Finish : access constant C.Float64_Quaternion;
        T             : C.C_Float64;
        Result        : access C.Float64_Quaternion) return C.Status
   with Convention => C;

   function Interpolate
     (Operation     : String;
      Native        : Q64_Interpolate;
      Start, Finish : Float64_Quaternion;
      T             : Float64_Value) return Float64_Quaternion
   is
      S      : aliased constant C.Float64_Quaternion :=
        To_C (Start, Operation);
      F      : aliased constant C.Float64_Quaternion :=
        To_C (Finish, Operation);
      Result : aliased C.Float64_Quaternion;
   begin
      Require_Finite (T, Operation);
      Require_Unit_Interval (Long_Float (T), Operation);
      Raise_On_Error
        (Native (S'Access, F'Access, T, Result'Access), Operation);
      return From_C (Result, Operation);
   end Interpolate;

   function Slerp
     (Start, Finish : Float64_Quaternion; T : Float64_Value)
      return Float64_Quaternion
   is (Interpolate
         ("Quaternion Slerp",
          C.Float64_Quaternion_Slerp'Access,
          Start,
          Finish,
          T));

   function Nlerp
     (Start, Finish : Float64_Quaternion; T : Float64_Value)
      return Float64_Quaternion
   is (Interpolate
         ("Quaternion Nlerp",
          C.Float64_Quaternion_Nlerp'Access,
          Start,
          Finish,
          T));

   function Same_Rotation
     (Left, Right : Float64_Quaternion; Tolerance : Float64_Value := 1.0E-12)
      return Boolean
   is
      Operation : constant String := "Quaternion Same_Rotation";
   begin
      Require_Finite (Tolerance, Operation);
      Require_Unit_Interval (Long_Float (Tolerance), Operation);
      return abs Dot (Normalize (Left), Normalize (Right)) >= 1.0 - Tolerance;
   end Same_Rotation;

end OpenCV.Core.Quaternions;
