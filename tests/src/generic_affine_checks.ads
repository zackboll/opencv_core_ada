with Mat_Test_Support; use Mat_Test_Support;
with OpenCV.Core.Fixed_Matrices;
with OpenCV.Core.Vectors;

--  Numerical, error and stream contracts of the generic affine package, run
--  once per native precision over the binding's own matrix and vector types,
--  so that results can be compared with OpenCV.Core.Affine_Transforms.

generic
   Label : String;
   type Real is digits <>;
   type Bits is mod <>;
   with package M3 is new OpenCV.Core.Fixed_Matrices (Real, 3, 3);
   with package V3 is new OpenCV.Core.Vectors (Real, 3);
   Quiet_NaN, Signalling_NaN, Infinity, Negative_Infinity : Bits;

   --  The existing non-generic API of the same precision.
   type Native_Affine is private;
   with
     function Native_From_Linear
       (Linear : M3.Matrix; Offset : V3.Vector) return Native_Affine;
   with
     function Native_Multiply
       (Left, Right : Native_Affine) return Native_Affine;
   with function Native_Inverse (Value : Native_Affine) return Native_Affine;
   with
     function Native_Point
       (Value : Native_Affine; Point : V3.Vector) return V3.Vector;
   with
     function Native_Direction
       (Value : Native_Affine; Vector : V3.Vector) return V3.Vector;
   with function Native_Linear (Value : Native_Affine) return M3.Matrix;
   with function Native_Translation (Value : Native_Affine) return V3.Vector;
package Generic_Affine_Checks is

   procedure Existing_API_Parity (Test : in out Mat_Test_Fixture);
   procedure Compositions_And_Inverses (Test : in out Mat_Test_Fixture);
   procedure Quaternion_Interoperation (Test : in out Mat_Test_Fixture);
   procedure Extreme_Magnitudes (Test : in out Mat_Test_Fixture);
   procedure Invalid_Inputs (Test : in out Mat_Test_Fixture);
   procedure Homogeneous_Conversion (Test : in out Mat_Test_Fixture);
   procedure Stream_Round_Trips (Test : in out Mat_Test_Fixture);
   procedure Stream_Rejections (Test : in out Mat_Test_Fixture);

end Generic_Affine_Checks;
