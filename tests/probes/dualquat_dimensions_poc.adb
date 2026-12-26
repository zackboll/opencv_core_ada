with OpenCV.Core.Vectors;
with System.Dim.Generic_Mks;

--  This proof of concept deliberately does not depend on a public dual
--  quaternion API or on an OpenCV native unit. Compile with code generation:
--  GNAT's dimension checks in generic bodies do not run under -gnatc.

procedure Dualquat_Dimensions_POC is
   generic
      type Real is digits <>;
      with package Positions is new OpenCV.Core.Vectors (Real, 3);
      with package Coefficients is new OpenCV.Core.Vectors (Real, 4);
      Units : Positions.Vector;
   package Boundary is
      subtype Dual_Part is Coefficients.Vector;

      type Real_Part is record
         W, X, Y, Z : Real;
      end record;

      --  Dimensionless numbers only at the native boundary.
      function Encode (Value : Dual_Part) return Real_Part;
      function Decode (Value : Real_Part) return Dual_Part;
   end Boundary;

   package body Boundary is
      --  Assigning to dimensionless record fields and dimensioned vector
      --  components checks expressions in the caller's dimension system.
      function Encode (Value : Dual_Part) return Real_Part is
         Result : Real_Part;
      begin
         Result.W := Value (0) / Units (0);
         Result.X := Value (1) / Units (0);
         Result.Y := Value (2) / Units (0);
         Result.Z := Value (3) / Units (0);
         return Result;
      end Encode;

      function Decode (Value : Real_Part) return Dual_Part is
         Result : Dual_Part;
      begin
         Result (0) := Value.W * Units (0);
         Result (1) := Value.X * Units (0);
         Result (2) := Value.Y * Units (0);
         Result (3) := Value.Z * Units (0);
         return Result;
      end Decode;
   end Boundary;

   generic
      type Scalar is digits <>;
   procedure Check;

   procedure Check is
      package Units is new System.Dim.Generic_Mks (Scalar);
      use Units;
      package Positions is new OpenCV.Core.Vectors (Length, 3);
      package Coefficients is new OpenCV.Core.Vectors (Length, 4);
      Millimetre : constant Length := 0.001 * m;
      package P is new
        Boundary (Mks_Type, Positions, Coefficients, (others => Millimetre));
      Value      : constant P.Dual_Part := (m, 2.0 * m, 3.0 * m, 4.0 * m);
      Raw        : constant P.Real_Part := P.Encode (Value);
      Back       : constant P.Dual_Part := P.Decode (Raw);
   begin
      if abs (Raw.X - 2000.0) > 0.001
        or else abs (Back (1) - Value (1)) > 0.001 * m
      then
         raise Program_Error with "translation unit round trip";
      end if;
   end Check;

   procedure Binary32 is new Check (Float);
   procedure Binary64 is new Check (Long_Float);
begin
   Binary32;
   Binary64;
end Dualquat_Dimensions_POC;
