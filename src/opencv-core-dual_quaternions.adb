package body OpenCV.Core.Dual_Quaternions is

   pragma Suppress (Validity_Check);

   function From_Rotation_Translation
     (Rotation : Quaternions.Float32_Quaternion; Translation : Vec32.Vector)
      return Float32.Rigid_Transform
   is (Float32.From_Rotation_Translation
         ((Rotation.W, Rotation.X, Rotation.Y, Rotation.Z), Translation));

   function From_Rotation_Translation
     (Rotation : Quaternions.Float64_Quaternion; Translation : Vec64.Vector)
      return Float64.Rigid_Transform
   is (Float64.From_Rotation_Translation
         ((Rotation.W, Rotation.X, Rotation.Y, Rotation.Z), Translation));

   function Rotation
     (Value : Float32.Rigid_Transform) return Quaternions.Float32_Quaternion
   is
      Q : constant Quat32.Quaternion := Float32.Rotation (Value);
   begin
      return (Q.W, Q.X, Q.Y, Q.Z);
   end Rotation;

   function Rotation
     (Value : Float64.Rigid_Transform) return Quaternions.Float64_Quaternion
   is
      Q : constant Quat64.Quaternion := Float64.Rotation (Value);
   begin
      return (Q.W, Q.X, Q.Y, Q.Z);
   end Rotation;

   function From_Affine
     (Value : Affine_Transforms.Float32_Affine3) return Float32.Rigid_Transform
   is (Float32.From_Rotation_Matrix
         (Affine_Transforms.Linear_Part (Value),
          Affine_Transforms.Translation (Value)));

   function From_Affine
     (Value : Affine_Transforms.Float64_Affine3) return Float64.Rigid_Transform
   is (Float64.From_Rotation_Matrix
         (Affine_Transforms.Linear_Part (Value),
          Affine_Transforms.Translation (Value)));

   function To_Affine
     (Value : Float32.Rigid_Transform) return Affine_Transforms.Float32_Affine3
   is (Affine_Transforms.From_Quaternion
         (Rotation (Value), Float32.Translation (Value)));

   function To_Affine
     (Value : Float64.Rigid_Transform) return Affine_Transforms.Float64_Affine3
   is (Affine_Transforms.From_Quaternion
         (Rotation (Value), Float64.Translation (Value)));

end OpenCV.Core.Dual_Quaternions;
