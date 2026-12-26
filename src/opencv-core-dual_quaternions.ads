with OpenCV.Core.Affine_Transforms;
with OpenCV.Core.Float32_Matx3x3;
with OpenCV.Core.Float32_Matx4x4;
with OpenCV.Core.Float32_Vec3;
with OpenCV.Core.Float64_Matx3x3;
with OpenCV.Core.Float64_Matx4x4;
with OpenCV.Core.Float64_Vec3;
with OpenCV.Core.Generic_Affine_Transforms;
with OpenCV.Core.Generic_Dual_Quaternions;
with OpenCV.Core.Generic_Matrix_Vector_Products;
with OpenCV.Core.Generic_Quaternions;
with OpenCV.Core.Quaternions;
with OpenCV.Core.Vectors;

--  Ready-to-use binary32 and binary64 dual quaternion instances. Each uses
--  the existing OpenCV fixed matrices and vectors; positions and translations
--  are numbers in a common caller-selected unit. The conversion factor is 1.
--  For physical units and application-specific types, instantiate
--  OpenCV.Core.Generic_Dual_Quaternions instead.

package OpenCV.Core.Dual_Quaternions is

   --  Existing OpenCV vector and matrix types at single precision.
   package Vec32 renames Float32_Vec3;
   package Mat32 renames Float32_Matx3x3;
   --  Existing OpenCV vector and matrix types at double precision.
   package Vec64 renames Float64_Vec3;
   package Mat64 renames Float64_Matx3x3;

   --  Rotation quaternion instance shared by Float32 and its affine instance.
   package Quat32 is new Generic_Quaternions (Float32_Value, Mat32, Vec32);
   --  Rotation quaternion instance shared by Float64 and its affine instance.
   package Quat64 is new Generic_Quaternions (Float64_Value, Mat64, Vec64);
   --  Position product instance at single precision.
   package Products32 is new
     Generic_Matrix_Vector_Products (Float32_Value, Mat32, Vec32);
   --  Position product instance at double precision.
   package Products64 is new
     Generic_Matrix_Vector_Products (Float64_Value, Mat64, Vec64);
   --  Affine instance shared by Float32.
   package Affine32 is new
     Generic_Affine_Transforms
       (Float32_Value,
        Mat32,
        Vec32,
        Quat32,
        Vec32,
        Products32);
   --  Affine instance shared by Float64.
   package Affine64 is new
     Generic_Affine_Transforms
       (Float64_Value,
        Mat64,
        Vec64,
        Quat64,
        Vec64,
        Products64);
   --  WXYZ dual coefficients at single precision.
   package Dual32 is new Vectors (Float32_Value, 4);
   --  WXYZ dual coefficients at double precision.
   package Dual64 is new Vectors (Float64_Value, 4);

   --  Native binary32 dual algebra and rigid transformations.
   package Float32 is new
     Generic_Dual_Quaternions
       (Float32_Value,
        Mat32,
        Vec32,
        Quat32,
        Vec32,
        Products32,
        Affine32,
        Dual32,
        (1.0, 1.0, 1.0));
   --  Native binary64 dual algebra and rigid transformations.
   package Float64 is new
     Generic_Dual_Quaternions
       (Float64_Value,
        Mat64,
        Vec64,
        Quat64,
        Vec64,
        Products64,
        Affine64,
        Dual64,
        (1.0, 1.0, 1.0));

   --  Homogeneous conversion using the existing Float32 4 x 4 type.
   package Homogeneous32 is new Float32.Homogeneous (Float32_Matx4x4);
   --  Homogeneous conversion using the existing Float64 4 x 4 type.
   package Homogeneous64 is new Float64.Homogeneous (Float64_Matx4x4);

   --  Construct directly with the predefined single-precision quaternion.
   --  @param Rotation Finite nonzero quaternion.
   --  @param Translation Image of the source origin.
   --  @return The corresponding single-precision rigid map.
   function From_Rotation_Translation
     (Rotation : Quaternions.Float32_Quaternion; Translation : Vec32.Vector)
      return Float32.Rigid_Transform;

   --  Construct directly with the predefined double-precision quaternion.
   --  @param Rotation Finite nonzero quaternion.
   --  @param Translation Image of the source origin.
   --  @return The corresponding double-precision rigid map.
   function From_Rotation_Translation
     (Rotation : Quaternions.Float64_Quaternion; Translation : Vec64.Vector)
      return Float64.Rigid_Transform;

   --  Extract the predefined single-precision quaternion.
   --  @param Value Rigid map.
   --  @return Its unit rotation.
   function Rotation
     (Value : Float32.Rigid_Transform) return Quaternions.Float32_Quaternion;

   --  Extract the predefined double-precision quaternion.
   --  @param Value Rigid map.
   --  @return Its unit rotation.
   function Rotation
     (Value : Float64.Rigid_Transform) return Quaternions.Float64_Quaternion;

   --  Convert from a predefined single-precision affine; it must be rigid.
   --  @param Value Candidate rigid affine.
   --  @return The corresponding rigid map.
   function From_Affine
     (Value : Affine_Transforms.Float32_Affine3)
      return Float32.Rigid_Transform;

   --  Convert from a predefined double-precision affine; it must be rigid.
   --  @param Value Candidate rigid affine.
   --  @return The corresponding rigid map.
   function From_Affine
     (Value : Affine_Transforms.Float64_Affine3)
      return Float64.Rigid_Transform;

   --  Convert to the predefined single-precision affine type.
   --  @param Value Rigid map.
   --  @return The equivalent affine transformation.
   function To_Affine
     (Value : Float32.Rigid_Transform)
      return Affine_Transforms.Float32_Affine3;

   --  Convert to the predefined double-precision affine type.
   --  @param Value Rigid map.
   --  @return The equivalent affine transformation.
   function To_Affine
     (Value : Float64.Rigid_Transform)
      return Affine_Transforms.Float64_Affine3;

end OpenCV.Core.Dual_Quaternions;
