--  Compilable example for OpenCV.Core.Tensors. Prepares a small image batch:
--  moves the color planes last, mirrors each image, and expands one offset
--  per plane to the shape of the batch.
with Ada.Text_IO;
with OpenCV;
with OpenCV.Core;
with OpenCV.Core.Float32_Access;
with OpenCV.Core.Tensors;

procedure Tensor_Example is
   use OpenCV.Core;
   use OpenCV.Core.Tensors;
   use type OpenCV.Float32_Value;

   procedure Require (Condition : Boolean; Message : String) is
   begin
      if not Condition then
         raise Program_Error with Message;
      end if;
   end Require;

   --  Two images, three planes, four rows, five columns.
   Batch   : Mat :=
     Create (Shape => (2, 3, 4, 5), Element_Type => (Float32, 1));
   Offsets : Mat := Create (Shape => (3, 1, 1), Element_Type => (Float32, 1));
begin
   Batch.Set_To (OpenCV.Make_Scalar (0.0));
   Offsets.Set_To (OpenCV.Make_Scalar (0.0));
   --  Element indices are zero-based; axis numbers start at 1.
   Float32_Access.Set (Batch, (1, 2, 3, 0), 7.0);
   Float32_Access.Set (Offsets, (2, 0, 0), 0.5);

   if Is_Available (Transposition) then
      declare
         Planes_Last : constant Mat := Transpose_ND (Batch, (1, 3, 4, 2));
      begin
         Require
           (Planes_Last.Shape = Dimension_Array'(2, 4, 5, 3), "shape");
         Require
           (Float32_Access.Get (Planes_Last, (1, 3, 0, 2)) = 7.0, "transpose");
      end;
   end if;

   if Is_Available (Axis_Reversal) then
      Require
        (Float32_Access.Get (Flip_ND (Batch, Axis => 4), (1, 2, 3, 4)) = 7.0,
         "mirror");
   end if;

   if Is_Available (Broadcasting) then
      Require
        (Float32_Access.Get (Broadcast (Offsets, Batch.Shape), (1, 2, 3, 4))
         = 0.5,
         "broadcast");
   end if;

   Ada.Text_IO.Put_Line
     ("PASS tensor example, OpenCV " & Native_Version_String);
end Tensor_Example;
