with Ada.IO_Exceptions;
with Ada.Unchecked_Conversion;
with Interfaces;
with OpenCV.Internal.C_API;

package body OpenCV.Core.Generic_Dual_Quaternions is
   pragma Suppress (Validity_Check);
   pragma Suppress (Overflow_Check);

   package C renames OpenCV.Internal.C_API;
   use type C.Status;
   use type C.C_UInt8;
   use type C.Dualquat_Operation;
   use type Quaternions.Fraction;
   use type Float32_Value;
   use type Float64_Value;

   Single         : constant Boolean := Real_Type'Machine_Mantissa = 24;
   Unit_Tolerance : constant Long_Float :=
     (if Single then 2.0E-6 else 2.0E-13);

   subtype Rotation_Value is Quaternions.Quaternion;
   type Components is array (Natural range 0 .. 3) of Real_Type;
   type Raw_Vector is array (Positions.Component_Index) of Real_Type;
   type Native_Value is record
      Real, Dual : Rotation_Value;
   end record;
   Zero  : constant Rotation_Value := (others => 0.0);
   Empty : constant Native_Value := (Zero, Zero);

   procedure Fail (Message : String) is
   begin
      raise OpenCV_Error with "Dual quaternion: " & Message;
   end Fail;

   function Finite (X : Real_Type) return Boolean
   is (X'Valid and then X = X);

   procedure Check (Q : Rotation_Value; Message : String) is
   begin
      if not (Finite (Q.W)
              and then Finite (Q.X)
              and then Finite (Q.Y)
              and then Finite (Q.Z))
      then
         Fail (Message);
      end if;
   end Check;

   procedure Check_Status (Status : C.Status) is
   begin
      if Status /= C.Success then
         declare
            Message : constant String := C.Last_Error_Message;
         begin
            Fail (Message);
         end;
      end if;
   end Check_Status;

   function Is_Available return Boolean
   is (C.Dualquat_Available /= 0);

   procedure Need_Native is
   begin
      if not Is_Available then
         Fail ("cv::DualQuat is unavailable (requires OpenCV 4.5.2 or newer)");
      end if;
   end Need_Native;

   procedure Check_Unit is
   begin
      for Part of Translation_Unit loop
         if not Finite (Part)
           or else Part <= 0.0
           or else Part /= Translation_Unit (0)
         then
            Fail ("translation unit must repeat one positive finite value");
         end if;
      end loop;
   end Check_Unit;

   function Pack (Q : Rotation_Value) return Components
   is ((Q.W, Q.X, Q.Y, Q.Z));
   function Unpack (Q : Components) return Rotation_Value
   is ((Q (0), Q (1), Q (2), Q (3)));

   function To_Native (Value : Dual_Quaternion) return Native_Value is
      Dual : Components;
   begin
      Check_Unit;
      for I in Dual'Range loop
         if not Finite (Value.Dual (I)) then
            Fail ("input dual coefficient is not finite");
         end if;
         Dual (I) := Value.Dual (I) / Translation_Unit (0);
         if not Finite (Dual (I)) then
            Fail ("native-unit dual coefficient is not finite");
         end if;
      end loop;
      return (Value.Real, Unpack (Dual));
   end To_Native;

   function From_Native (Value : Native_Value) return Dual_Quaternion is
      Dual   : constant Components := Pack (Value.Dual);
      Result : Dual_Quaternion;
   begin
      Result.Real := Value.Real;
      for I in Dual'Range loop
         Result.Dual (I) := Dual (I) * Translation_Unit (0);
         if not Finite (Result.Dual (I)) then
            Fail ("application-unit dual coefficient is not finite");
         end if;
      end loop;
      return Result;
   end From_Native;

   function To_C (Value : Rotation_Value) return C.Float32_Quaternion
   is (C.C_Float32 (Value.W),
       C.C_Float32 (Value.X),
       C.C_Float32 (Value.Y),
       C.C_Float32 (Value.Z));
   function To_C (Value : Rotation_Value) return C.Float64_Quaternion
   is (Float64_Value (Value.W),
       Float64_Value (Value.X),
       Float64_Value (Value.Y),
       Float64_Value (Value.Z));
   function From_C (Value : C.Float32_Quaternion) return Rotation_Value
   is (Real_Type (Value.W),
       Real_Type (Value.X),
       Real_Type (Value.Y),
       Real_Type (Value.Z));
   function From_C (Value : C.Float64_Quaternion) return Rotation_Value
   is (Real_Type (Value.W),
       Real_Type (Value.X),
       Real_Type (Value.Y),
       Real_Type (Value.Z));

   function Evaluate
     (Op     : C.Dualquat_Operation;
      Left   : Native_Value;
      Right  : Native_Value := Empty;
      Scalar : Real_Type := 0.0) return Native_Value
   is
      Result : Native_Value;
   begin
      Check (Left.Real, "input real part is not finite");
      Check (Left.Dual, "input dual part is not finite");
      Check (Right.Real, "input real part is not finite");
      Check (Right.Dual, "input dual part is not finite");
      if not Finite (Scalar) then
         Fail ("factor is not finite");
      end if;
      if Op = C.DQ_Divide and then Scalar = 0.0 then
         Fail ("scalar divisor must not be zero");
      end if;
      if Single then
         declare
            L : aliased constant C.Float32_Dualquat :=
              (To_C (Left.Real), To_C (Left.Dual));
            R : aliased constant C.Float32_Dualquat :=
              (To_C (Right.Real), To_C (Right.Dual));
            V : aliased C.Float32_Dualquat;
         begin
            Check_Status
              (C.Float32_Dualquat_Evaluate
                 (Op, L'Access, R'Access, C.C_Float32 (Scalar), V'Access));
            Result := (From_C (V.Real), From_C (V.Dual));
         end;
      else
         declare
            L : aliased constant C.Float64_Dualquat :=
              (To_C (Left.Real), To_C (Left.Dual));
            R : aliased constant C.Float64_Dualquat :=
              (To_C (Right.Real), To_C (Right.Dual));
            V : aliased C.Float64_Dualquat;
         begin
            Check_Status
              (C.Float64_Dualquat_Evaluate
                 (Op, L'Access, R'Access, Float64_Value (Scalar), V'Access));
            Result := (From_C (V.Real), From_C (V.Dual));
         end;
      end if;
      Check (Result.Real, "native real result is not finite");
      Check (Result.Dual, "native dual result is not finite");
      return Result;
   end Evaluate;

   function "+" (Left, Right : Dual_Quaternion) return Dual_Quaternion
   is (From_Native (Evaluate (C.DQ_Add, To_Native (Left), To_Native (Right))));
   function "-" (Left, Right : Dual_Quaternion) return Dual_Quaternion
   is (From_Native
         (Evaluate (C.DQ_Subtract, To_Native (Left), To_Native (Right))));
   function "*" (Left, Right : Dual_Quaternion) return Dual_Quaternion
   is (From_Native
         (Evaluate (C.DQ_Multiply, To_Native (Left), To_Native (Right))));
   function "*"
     (Value : Dual_Quaternion; Scale : Factor) return Dual_Quaternion
   is (From_Native
         (Evaluate
            (C.DQ_Scale, To_Native (Value), Scalar => Real_Type (Scale))));
   function "/"
     (Value : Dual_Quaternion; Divisor : Factor) return Dual_Quaternion
   is (From_Native
         (Evaluate
            (C.DQ_Divide, To_Native (Value), Scalar => Real_Type (Divisor))));
   function Conjugate (Value : Dual_Quaternion) return Dual_Quaternion
   is (From_Native (Evaluate (C.DQ_Conjugate, To_Native (Value))));
   function Norm (Value : Dual_Quaternion) return Dual_Quaternion
   is (From_Native (Evaluate (C.DQ_Norm, To_Native (Value))));
   function Normalize (Value : Dual_Quaternion) return Dual_Quaternion
   is (From_Native (Evaluate (C.DQ_Normalize, To_Native (Value))));
   function Inverse (Value : Dual_Quaternion) return Dual_Quaternion
   is (From_Native (Evaluate (C.DQ_Inverse, To_Native (Value))));

   function Zero_Translation return Positions.Vector is
      Zeros : constant Raw_Vector := (others => 0.0);
   begin
      return Positions.Vector (Zeros);
   end Zero_Translation;

   function Identity return Rigid_Transform is
      Result : Rigid_Transform;
   begin
      return Result;
   end Identity;

   function Largest (Q : Components) return Real_Type is
      Result : Real_Type := 0.0;
   begin
      for X of Q loop
         Result := Real_Type'Max (Result, abs X);
      end loop;
      return Result;
   end Largest;

   function Dot (L, R : Components) return Long_Float is
      Sum : Long_Float := 0.0;
   begin
      for I in L'Range loop
         Sum := Sum + Long_Float (L (I)) * Long_Float (R (I));
      end loop;
      return Sum;
   end Dot;

   procedure Require_Unit (Q : Rotation_Value) is
      Parts : constant Components := Pack (Q);
   begin
      Check (Q, "rotation components must be finite");
      if Largest (Parts) > 2.0
        or else abs (Dot (Parts, Parts) - 1.0) > Unit_Tolerance
      then
         Fail ("rotation is not unit length");
      end if;
   end Require_Unit;

   function Make
     (Q : Rotation_Value; Offset : Positions.Vector) return Rigid_Transform
   is
      Parts : Components := Pack (Q);
      Max   : Real_Type;
      Unit  : Rotation_Value;
   begin
      for X of Offset loop
         if not Finite (X) then
            Fail ("translation components must be finite");
         end if;
      end loop;
      Check (Q, "rotation components must be finite");
      Max := Largest (Parts);
      if Max = 0.0 then
         Fail ("rotation is zero");
      end if;
      --  Bound the norm even when all components are subnormal or several
      --  are maximal. Use division to avoid an overflowing reciprocal.
      for X of Parts loop
         X := X / Max;
      end loop;
      Unit := Quaternions.Normalize (Unpack (Parts));
      Require_Unit (Unit);
      return (Unit, Offset);
   end Make;

   function From_Rotation_Translation
     (Rotation : Quaternions.Quaternion; Translation : Positions.Vector)
      return Rigid_Transform is
   begin
      Need_Native;
      return Make (Rotation, Translation);
   end From_Rotation_Translation;

   function Encode (Value : Rigid_Transform) return Native_Value is
      Parts : Components := (others => 0.0);
   begin
      Check_Unit;
      for I in Positions.Component_Index loop
         Parts (I + 1) := Value.Offset (I) / Translation_Unit (0);
      end loop;
      return Evaluate (C.DQ_Encode, (Value.Orientation, Unpack (Parts)));
   end Encode;

   function Coefficients (Value : Rigid_Transform) return Dual_Quaternion
   is (From_Native (Encode (Value)));

   procedure Require_Rigid (Value : Native_Value) is
      R   : constant Components := Pack (Value.Real);
      D   : Components := Pack (Value.Dual);
      Max : Real_Type;
   begin
      Require_Unit (Value.Real);
      Check (Value.Dual, "dual components must be finite");
      Max := Largest (D);
      if Max /= 0.0 then
         for X of D loop
            X := X / Max;
         end loop;
         if abs Dot (R, D) > Unit_Tolerance then
            Fail ("dual part is not orthogonal to the real part");
         end if;
      end if;
   end Require_Rigid;

   function Decode (Value : Native_Value) return Rigid_Transform is
      Result : Positions.Vector;
      Raw    : Components := (others => 0.0);
   begin
      Require_Rigid (Value);
      if Single then
         declare
            Q : aliased constant C.Float32_Dualquat :=
              (To_C (Value.Real), To_C (Value.Dual));
            T : aliased C.Float32_Vec3;
         begin
            Check_Status (C.Float32_Dualquat_Translation (Q'Access, T'Access));
            Raw :=
              (0.0,
               Real_Type (T.Component_0),
               Real_Type (T.Component_1),
               Real_Type (T.Component_2));
         end;
      else
         declare
            Q : aliased constant C.Float64_Dualquat :=
              (To_C (Value.Real), To_C (Value.Dual));
            T : aliased C.Float64_Vec3;
         begin
            Check_Status (C.Float64_Dualquat_Translation (Q'Access, T'Access));
            Raw :=
              (0.0,
               Real_Type (T.Component_0),
               Real_Type (T.Component_1),
               Real_Type (T.Component_2));
         end;
      end if;
      for I in Positions.Component_Index loop
         if not Finite (Raw (I + 1)) then
            Fail ("native translation is not finite");
         end if;
         Result (I) := Raw (I + 1) * Translation_Unit (0);
      end loop;
      return Make (Value.Real, Result);
   end Decode;

   function From_Coefficients (Value : Dual_Quaternion) return Rigid_Transform
   is (Decode (To_Native (Value)));
   function Rotation (Value : Rigid_Transform) return Rotation_Value
   is (Value.Orientation);
   function Translation (Value : Rigid_Transform) return Positions.Vector
   is (Value.Offset);
   function Rotation_Matrix (Value : Rigid_Transform) return Matrices.Matrix
   is (Quaternions.To_Rotation_Matrix (Value.Orientation));
   function From_Rotation_Matrix
     (Rotation : Matrices.Matrix; Translation : Positions.Vector)
      return Rigid_Transform
   is (From_Rotation_Translation
         (Quaternions.From_Rotation_Matrix (Rotation), Translation));
   function To_Affine (Value : Rigid_Transform) return Affines.Transform
   is (Affines.From_Quaternion (Value.Orientation, Value.Offset));
   function From_Affine (Value : Affines.Transform) return Rigid_Transform
   is (From_Rotation_Translation
         (Affines.To_Quaternion (Value), Affines.Translation (Value)));

   function Compose (First, Second : Rigid_Transform) return Rigid_Transform is
      use type Affines.Transform;
   begin
      --  Neither composition nor inversion needs to quantize the physical
      --  translation through dual coefficients.
      return
        Make
          (Quaternions.Compose (First.Orientation, Second.Orientation),
           Affines.Translation (To_Affine (Second) * To_Affine (First)));
   end Compose;

   function Inverse (Value : Rigid_Transform) return Rigid_Transform is
      Offset : Positions.Vector;
      Q      : constant Rotation_Value :=
        Quaternions.Conjugate (Value.Orientation);
   begin
      Offset :=
        Products.Multiply (Quaternions.To_Rotation_Matrix (Q), Value.Offset);
      for X of Offset loop
         X := X * (-1.0);
      end loop;
      return Make (Q, Offset);
   end Inverse;

   function Transform_Point
     (Value : Rigid_Transform; Point : Positions.Vector)
      return Positions.Vector
   is (Affines.Transform_Point (To_Affine (Value), Point));
   function Transform_Vector
     (Value : Rigid_Transform; Vector : Directions.Vector)
      return Directions.Vector
   is (Quaternions.Rotate (Value.Orientation, Vector));

   function Interpolate
     (Op            : C.Dualquat_Operation;
      Start, Finish : Rigid_Transform;
      T             : Quaternions.Fraction) return Rigid_Transform
   is
      Aligned : Rigid_Transform := Finish;
      Left    : constant Components := Pack (Start.Orientation);
      Right   : Components := Pack (Finish.Orientation);
   begin
      Need_Native;
      if not T'Valid or else not (T >= 0.0 and then T <= 1.0) then
         Fail ("interpolation parameter must be in 0.0 .. 1.0");
      end if;
      if T = 0.0 then
         return Start;
      end if;
      if Dot (Left, Right) < 0.0 then
         for X of Right loop
            X := -X;
         end loop;
         Aligned.Orientation := Unpack (Right);
      end if;
      if T = 1.0 then
         return Aligned;
      end if;
      return
        Decode
          (Evaluate (Op, Encode (Start), Encode (Aligned), Real_Type (T)));
   end Interpolate;

   function Sclerp
     (Start, Finish : Rigid_Transform; T : Quaternions.Fraction)
      return Rigid_Transform
   is (Interpolate (C.DQ_Sclerp, Start, Finish, T));
   function Blend
     (Start, Finish : Rigid_Transform; T : Quaternions.Fraction)
      return Rigid_Transform
   is (Interpolate (C.DQ_Blend, Start, Finish, T));

   package body Free_Vectors is
      package Rotations is new Quaternions.Rotations (Quantities);
      function Transform_Vector
        (Value : Rigid_Transform; Vector : Quantities.Vector)
         return Quantities.Vector
      is (Rotations.Rotate (Value.Orientation, Vector));
   end Free_Vectors;

   package body Homogeneous is
      package Representation is new
        Affines.Homogeneous (Matrix4, Translation_Unit);
      function To_Matrix (Value : Rigid_Transform) return Matrix4.Matrix
      is (Representation.To_Matrix (To_Affine (Value)));
      function From_Matrix (Value : Matrix4.Matrix) return Rigid_Transform
      is (From_Affine (Representation.From_Matrix (Value)));
   end Homogeneous;

   function From_Bits is new
     Ada.Unchecked_Conversion (Interfaces.Unsigned_32, Float32_Value);
   function From_Bits is new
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
            return Real_Type (From_Bits (Bits));
         end;
      else
         declare
            Bits : Interfaces.Unsigned_64;
         begin
            Interfaces.Unsigned_64'Read (Stream, Bits);
            return Real_Type (From_Bits (Bits));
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
      Item   : out Rigid_Transform)
   is
      WXYZ : Components;
      XYZ  : Raw_Vector;
      Q    : Rotation_Value;
   begin
      for X of WXYZ loop
         X := Next (Stream);
      end loop;
      for X of XYZ loop
         X := Next (Stream);
      end loop;
      Q := Unpack (WXYZ);
      Require_Unit (Q);
      for X of XYZ loop
         if not Finite (X) then
            Fail ("stream translation is not finite");
         end if;
      end loop;
      --  Like affine streams, the payload already uses the application's
      --  physical unit, independent of the unit used for OpenCV calls.
      Item := (Q, Positions.Vector (XYZ));
   exception
      when OpenCV_Error =>
         raise Ada.IO_Exceptions.Data_Error
           with "Invalid rigid transform stream";
   end Read;

   procedure Write
     (Stream : not null access Ada.Streams.Root_Stream_Type'Class;
      Item   : Rigid_Transform)
   is
      Raw : constant Raw_Vector := Raw_Vector (Item.Offset);
   begin
      for X of Pack (Item.Orientation) loop
         Put (Stream, X);
      end loop;
      for X of Raw loop
         Put (Stream, X);
      end loop;
   end Write;

end OpenCV.Core.Generic_Dual_Quaternions;
