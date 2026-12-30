with AUnit.Assertions;
with OpenCV;
with OpenCV.Core.Float16_Access;
with OpenCV.Core.Float32_Access;
with OpenCV.Core.Float64_Access;
with OpenCV.Core.Int16_Access;
with OpenCV.Core.Int32_Access;
with OpenCV.Core.Int8_Access;
with OpenCV.Core.UInt16_Access;
with OpenCV.Core.UInt8_Access;

package body Tensor_Checks is

   use AUnit.Assertions;
   use type OpenCV.Size_Coordinate;

   type Position_Array is array (Positive range <>) of Natural;

   function Count (Shape : Dimension_Array) return Natural is
      Result : Natural := 1;
   begin
      for Extent_Value of Shape loop
         Result := Result * Natural (Extent_Value);
      end loop;
      return Result;
   end Count;

   --  Zero-based index of the element at row-major Position.
   function Index_Of
     (Shape : Dimension_Array; Position : Natural) return Position_Array
   is
      Result : Position_Array (1 .. Shape'Length);
      Rest   : Natural := Position;
      Extent : Positive;
   begin
      for Axis in reverse Result'Range loop
         Extent := Positive (Shape (Shape'First + Axis - 1));
         Result (Axis) := Rest mod Extent;
         Rest := Rest / Extent;
      end loop;
      return Result;
   end Index_Of;

   function Position_Of
     (Shape : Dimension_Array; Index : Position_Array) return Natural
   is
      Result : Natural := 0;
   begin
      for Axis in Index'Range loop
         Result :=
           Result
           * Natural (Shape (Shape'First + Axis - Index'First))
           + Index (Axis);
      end loop;
      return Result;
   end Position_Of;

   --  Distinct for the first 127 stored channel values; exact in all depths.
   function Code
     (Position, Channel : Natural; Channels : Channel_Count) return Natural
   is ((Position * Natural (Channels) + Channel) mod 127 + 1);

   --  One row per element and one column per channel, sharing storage.
   function Flat (Image : Mat) return Mat
   is (Image.Reshape
         (Channels => 1,
          Shape    =>
            (OpenCV.Size_Coordinate (Image.Total),
             OpenCV.Size_Coordinate (Image.Channels))));

   procedure Put (Image : in out Mat; Row, Column, Value : Natural) is
   begin
      case Image.Depth is
         when UInt8   =>
            UInt8_Access.Set (Image, Row, Column, OpenCV.UInt8_Value (Value));

         when Int8    =>
            Int8_Access.Set (Image, Row, Column, OpenCV.Int8_Value (Value));

         when UInt16  =>
            UInt16_Access.Set
              (Image, Row, Column, OpenCV.UInt16_Value (Value));

         when Int16   =>
            Int16_Access.Set (Image, Row, Column, OpenCV.Int16_Value (Value));

         when Int32   =>
            Int32_Access.Set (Image, Row, Column, OpenCV.Int32_Value (Value));

         when Float32 =>
            Float32_Access.Set
              (Image, Row, Column, OpenCV.Float32_Value (Value));

         when Float64 =>
            Float64_Access.Set
              (Image, Row, Column, OpenCV.Float64_Value (Value));

         when Float16 =>
            Float16_Access.Set
              (Image, Row, Column, To_Float16 (OpenCV.Float32_Value (Value)));
      end case;
   end Put;

   function Value_At (Image : Mat; Row, Column : Natural) return Long_Float
   is (case Image.Depth is
         when UInt8   => Long_Float (UInt8_Access.Get (Image, Row, Column)),
         when Int8    => Long_Float (Int8_Access.Get (Image, Row, Column)),
         when UInt16  => Long_Float (UInt16_Access.Get (Image, Row, Column)),
         when Int16   => Long_Float (Int16_Access.Get (Image, Row, Column)),
         when Int32   => Long_Float (Int32_Access.Get (Image, Row, Column)),
         when Float32 => Long_Float (Float32_Access.Get (Image, Row, Column)),
         when Float64 => Long_Float (Float64_Access.Get (Image, Row, Column)),
         when Float16 =>
           Long_Float (To_Float32 (Float16_Access.Get (Image, Row, Column))));

   function Numbered
     (Shape   : Dimension_Array;
      Element : Mat_Type := (UInt8, 1);
      Strided : Boolean := False) return Mat
   is
      Result : constant Mat := Create (Shape, Element);
      Values : Mat := Flat (Result);
   begin
      for Position in 0 .. Count (Shape) - 1 loop
         for Channel in 0 .. Natural (Element.Channels) - 1 loop
            Put
              (Values,
               Position,
               Channel,
               Code (Position, Channel, Element.Channels));
         end loop;
      end loop;

      if not Strided then
         return Result;
      end if;

      declare
         Larger : Dimension_Array := Shape;
         Ranges : Index_Range_Array (Shape'Range);
      begin
         for Axis in Shape'Range loop
            Larger (Axis) := Shape (Axis) + 2;
            Ranges (Axis) := (Start => 1, Stop => Shape (Axis) + 1);
         end loop;

         declare
            View : Mat := Create (Larger, Element).Slice (Ranges);
         begin
            Result.Copy_To (View);
            Assert (not View.Is_Continuous, "test view must have gaps");
            return View;
         end;
      end;
   end Numbered;

   --  Checks Result against Numbered (Shape, Element). Origin maps a result
   --  index to the index of the source element expected there.
   procedure Check
     (Result  : Mat;
      Shape   : Dimension_Array;
      Target  : Dimension_Array;
      Element : Mat_Type;
      Origin  :
        not null access function
          (Index : Position_Array) return Position_Array) is
   begin
      Assert (Result.Shape = Target, "result shape");
      Assert (Result.Depth = Element.Depth, "result depth");
      Assert (Result.Channels = Element.Channels, "result channels");
      Assert (Result.Is_Continuous, "result is continuous");
      Assert (not Result.Is_Submatrix, "result is not a view");

      declare
         Values : constant Mat := Flat (Result);
         Source : Natural;
      begin
         for Position in 0 .. Count (Target) - 1 loop
            Source :=
              Position_Of (Shape, Origin (Index_Of (Target, Position)));
            for Channel in 0 .. Natural (Element.Channels) - 1 loop
               Assert
                 (Value_At (Values, Position, Channel)
                  = Long_Float (Code (Source, Channel, Element.Channels)),
                  "result element" & Position'Image);
            end loop;
         end loop;
      end;
   end Check;

   procedure Check_Transpose
     (Shape       : Dimension_Array;
      Permutation : Axis_Permutation;
      Element     : Mat_Type := (UInt8, 1);
      Strided     : Boolean := False)
   is
      Target : Dimension_Array (1 .. Shape'Length);

      function Origin (Index : Position_Array) return Position_Array is
         Result : Position_Array (Index'Range);
      begin
         for Axis in Index'Range loop
            Result (Positive (Permutation (Permutation'First + Axis - 1))) :=
              Index (Axis);
         end loop;
         return Result;
      end Origin;
   begin
      for Axis in Target'Range loop
         Target (Axis) :=
           Shape
             (Shape'First
              + Positive (Permutation (Permutation'First + Axis - 1))
              - 1);
      end loop;

      Check
        (Transpose_ND (Numbered (Shape, Element, Strided), Permutation),
         Shape,
         Target,
         Element,
         Origin'Access);
   end Check_Transpose;

   procedure Check_Flip
     (Shape   : Dimension_Array;
      Axis    : Axis_Number;
      Element : Mat_Type := (UInt8, 1);
      Strided : Boolean := False)
   is
      At_Axis : constant Positive := Positive (Axis);

      function Origin (Index : Position_Array) return Position_Array is
         Result : Position_Array := Index;
      begin
         Result (At_Axis) :=
           Natural (Shape (Shape'First + At_Axis - 1)) - 1 - Index (At_Axis);
         return Result;
      end Origin;
   begin
      Check
        (Flip_ND (Numbered (Shape, Element, Strided), Axis),
         Shape,
         Shape,
         Element,
         Origin'Access);
   end Check_Flip;

   procedure Check_Broadcast
     (Shape, Target : Dimension_Array; Element : Mat_Type := (UInt8, 1))
   is
      Added : constant Natural := Target'Length - Shape'Length;

      function Origin (Index : Position_Array) return Position_Array is
         Result : Position_Array (1 .. Shape'Length);
      begin
         for Axis in Result'Range loop
            Result (Axis) :=
              (if Shape (Shape'First + Axis - 1) = 1
               then 0
               else Index (Axis + Added));
         end loop;
         return Result;
      end Origin;
   begin
      Check
        (Broadcast (Numbered (Shape, Element), Target),
         Shape,
         Target,
         Element,
         Origin'Access);
   end Check_Broadcast;

   procedure Assert_Equal (Actual, Expected : Mat; Message : String) is
      Left  : constant Mat := Flat (Actual.Clone);
      Right : constant Mat := Flat (Expected.Clone);
   begin
      Assert (Actual.Shape = Expected.Shape, Message & ": shape");
      Assert (Actual.Depth = Expected.Depth, Message & ": depth");
      Assert (Left.Columns = Right.Columns, Message & ": channels");
      for Row in 0 .. Left.Rows - 1 loop
         for Column in 0 .. Left.Columns - 1 loop
            Assert
              (Value_At (Left, Row, Column) = Value_At (Right, Row, Column),
               Message & ": element" & Row'Image);
         end loop;
      end loop;
   end Assert_Equal;

end Tensor_Checks;
