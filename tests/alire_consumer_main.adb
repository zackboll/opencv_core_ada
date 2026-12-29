--  CORE-COMPAT-510-001 clean external Alire consumer. Copied into a fresh
--  crate by scripts/qualify_alire_consumer.sh; uses only the public API.
with Ada.Text_IO;
with OpenCV;
with OpenCV.Core;
with OpenCV.Core.Float32_Access;
with OpenCV.Core.Tensors;
with OpenCV.Core.UInt8_Access;

procedure Core_Consumer is
   use OpenCV.Core;
   use type OpenCV.UInt8_Value;
   use type OpenCV.Float32_Value;

   procedure Require (Condition : Boolean; Message : String) is
   begin
      if not Condition then
         raise Program_Error with Message;
      end if;
   end Require;

   Image : Mat := Create (2, 3, (Depth => UInt8, Channels => 1));
   Empty : Mat;
begin
   Ada.Text_IO.Put_Line ("OpenCV " & Native_Version_String);
   Image.Set_To (OpenCV.Make_Scalar (7.0));
   UInt8_Access.Set (Image, 1, 2, 9);
   declare
      Copy    : constant Mat := Image.Clone;
      Reduced : constant Mat := Image.Reduce (Across_Rows, Maximum);
      Left    : Mat := Create (1, 2, (Depth => Float32, Channels => 1));
      Right   : Mat := Create (1, 2, (Depth => Float32, Channels => 1));
      Diff    : Mat;
   begin
      Require (UInt8_Access.Get (Copy, 1, 2) = 9, "clone");
      Require
        (Reduced.Rows = 1 and then UInt8_Access.Get (Reduced, 0, 2) = 9,
         "reduce");
      Float32_Access.Set (Left, 0, 0, 5.0);
      Float32_Access.Set (Right, 0, 0, 2.5);
      Float32_Access.Set (Left, 0, 1, 0.0);
      Float32_Access.Set (Right, 0, 1, -0.0);
      Diff := Abs_Diff (Left, Right);
      Require (Float32_Access.Get (Diff, 0, 0) = 2.5, "abs diff");
   end;
   --  OpenCV 5.1 compatibility contracts on empty Mats.
   Require
     (Empty.Reduce (Across_Rows, Average).Rows = 1, "empty reduce shape");
   Require
     (Empty.Copy_Make_Border (0, 0, 0, 0, OpenCV.Constant_Border).Is_Empty,
      "empty border");
   declare
      Destination : Mat := Create (0, 0, (Depth => UInt8, Channels => 3));
   begin
      Destination.Insert_Channel
        (Create (0, 0, (Depth => UInt8, Channels => 1)), 1);
      Require
        (Destination.Is_Empty and then Destination.Channels = 3,
         "empty insert channel");
   end;
   --  CORE-TENSOR-001: N-dimensional operations through the public package.
   declare
      use OpenCV.Core.Tensors;
      Row : Mat := Create (1, 3, (Depth => UInt8, Channels => 1));
   begin
      Row.Set_To (OpenCV.Make_Scalar (0.0));
      UInt8_Access.Set (Row, 0, 2, 9);
      if Is_Available (Transposition) then
         Require
           (UInt8_Access.Get (Transpose_ND (Row, (2, 1)), 2, 0) = 9,
            "transpose nd");
      end if;
      if Is_Available (Axis_Reversal) then
         Require (UInt8_Access.Get (Flip_ND (Row, 2), 0, 0) = 9, "flip nd");
      end if;
      if Is_Available (Broadcasting) then
         Require
           (UInt8_Access.Get (Broadcast (Row, (4, 3)), 3, 2) = 9, "broadcast");
      end if;
   end;
   Ada.Text_IO.Put_Line ("PASS core consumer");
end Core_Consumer;
