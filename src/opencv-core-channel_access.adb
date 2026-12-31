with OpenCV.Core.Internal.Continuous_Data;
with OpenCV.Core.Internal.Row_Data;
with System.Storage_Elements;

package body OpenCV.Core.Channel_Access is
   use System.Storage_Elements;
   use type Interfaces.Unsigned_64;
   use type System.Address;

   Width : constant Positive := Channel_Bytes (Required_Depth);

   function Position (Row, Column : Integer) return Index_Array is
   begin
      if Row < 0 or else Column < 0 then
         raise OpenCV_Error with "negative Mat position";
      end if;
      return (Size_Coordinate (Row), Size_Coordinate (Column));
   end Position;

   --  No packed arrays or Ada Boolean objects overlay native storage. Copy
   --  one scalar as bytes in host order, including on unaligned rows.
   generic
      type Storage is (<>);
   procedure Move
     (Location : System.Address; Value : in out Value_Type; Writing : Boolean);

   procedure Move
     (Location : System.Address; Value : in out Value_Type; Writing : Boolean)
   is
      Data : Storage
      with Import, Address => Location, Alignment => 1;
   begin
      if Storage'Object_Size /= Width * System.Storage_Unit
        or else Value_Type'Pos (Value_Type'First)
                /= Storage'Pos (Storage'First)
        or else (if Required_Depth = Bool
                 then Value_Type'Pos (Value_Type'Last) /= 1
                 else
                   Value_Type'Pos (Value_Type'Last)
                   /= Storage'Pos (Storage'Last))
      then
         raise OpenCV_Error with "channel domain mismatch";
      end if;
      if Writing then
         Data := Storage'Val (Value_Type'Pos (Value));
      elsif Required_Depth = Bool and then Storage'Pos (Data) > 1 then
         raise OpenCV_Error with "invalid CV_Bool storage byte";
      else
         Value := Value_Type'Val (Storage'Pos (Data));
      end if;
   end Move;

   procedure Move_Byte is new Move (UInt8_Value);
   procedure Move_Half is new Move (UInt16_Value);
   procedure Move_Word is new Move (UInt32_Value);
   procedure Move_Unsigned is new Move (UInt64_Value);
   procedure Move_Signed is new Move (Int64_Value);

   procedure Transfer
     (Image   : Mat;
      Indices : Index_Array;
      Values  : in out Channel_Array;
      Writing : Boolean)
   is
      Size : constant UInt64_Value := UInt64_Value (Image.Element_Size);
      procedure Copy (Base : System.Address; Count, Offset : UInt64_Value) is
      begin
         if Base = System.Null_Address
           or else Offset > Count
           or else Size > Count - Offset
           or else Offset + Size > UInt64_Value (Storage_Offset'Last)
         then
            raise OpenCV_Error with "Mat element outside borrowed storage";
         end if;
         for I in Values'Range loop
            declare
               At_Byte : constant Storage_Offset :=
                 Storage_Offset (Offset)
                 + Storage_Offset ((I - Values'First) * Width);
               P       : constant System.Address := Base + At_Byte;
            begin
               case Required_Depth is
                  when Bool | Float8_E4M3FN | Float8_E4M3FNUZ =>
                     Move_Byte (P, Values (I), Writing);

                  when BFloat16                               =>
                     Move_Half (P, Values (I), Writing);

                  when UInt32                                 =>
                     Move_Word (P, Values (I), Writing);

                  when UInt64                                 =>
                     Move_Unsigned (P, Values (I), Writing);

                  when Int64                                  =>
                     Move_Signed (P, Values (I), Writing);

                  when others                                 =>
                     raise OpenCV_Error with "expected an extended depth";
               end case;
            end;
         end loop;
      end Copy;
   begin
      if Image.Depth /= Required_Depth
        or else Values'Length /= Natural (Image.Channels)
        or else Size /= UInt64_Value (Values'Length * Width)
        or else Indices'Length /= Image.Dimension_Count
        or else Indices'Length not in 2 .. 32
      then
         raise OpenCV_Error with "Mat depth, rank or channel count mismatch";
      end if;
      if Indices'Length = 2 then
         declare
            R : constant Natural := Natural (Indices (Indices'First));
            C : constant Natural := Natural (Indices (Indices'Last));
         begin
            if R >= Image.Rows or else C >= Image.Columns then
               raise OpenCV_Error with "Mat position out of bounds";
            end if;
            declare
               Row : constant Internal.Row_Data.Borrowed_Row :=
                 Internal.Row_Data.Borrow_Row (Image, R);
            begin
               Copy (Row.Address, Row.Byte_Count, UInt64_Value (C) * Size);
            end;
         end;
      else
         --  Delegate strides to OpenCV. A singleton slice is continuous
         --  even when the parent is not. Keep the header alive during Copy.
         declare
            Ranges : Index_Range_Array (Indices'Range);
         begin
            for I in Indices'Range loop
               if Indices (I) >= Image.Extent (I - Indices'First + 1) then
                  raise OpenCV_Error with "Mat position out of bounds";
               end if;
               Ranges (I) := (Indices (I), Indices (I) + 1);
            end loop;
            declare
               Element : constant Mat := Image.Slice (Ranges);
               Buffer  : constant Internal.Continuous_Data.Borrowed_Buffer :=
                 Internal.Continuous_Data.Borrow (Element);
            begin
               Copy (Buffer.Address, Buffer.Byte_Count, 0);
            end;
         end;
      end if;
   end Transfer;

   function Get (Image : Mat; Indices : Index_Array) return Channel_Array is
      Result : Channel_Array (0 .. Natural (Image.Channels) - 1) :=
        (others => Value_Type'First);
   begin
      Transfer (Image, Indices, Result, False);
      return Result;
   end Get;

   function Get (Image : Mat; Indices : Index_Array) return Value_Type is
      Result : Channel_Array (0 .. 0) := (others => Value_Type'First);
   begin
      Transfer (Image, Indices, Result, False);
      return Result (0);
   end Get;

   procedure Set
     (Image : in out Mat; Indices : Index_Array; Value : Channel_Array) is
   begin
      if Value'Length /= Natural (Image.Channels) then
         raise OpenCV_Error with "expected one value per channel";
      end if;
      declare
         Values : Channel_Array := Value;
      begin
         Transfer (Image, Indices, Values, True);
      end;
   end Set;

   procedure Set
     (Image : in out Mat; Indices : Index_Array; Value : Value_Type) is
   begin
      Set (Image, Indices, Channel_Array'(0 => Value));
   end Set;

   function Get (Image : Mat; Row, Column : Integer) return Value_Type
   is (Get (Image, Position (Row, Column)));
   function Get (Image : Mat; Row, Column : Integer) return Channel_Array
   is (Get (Image, Position (Row, Column)));
   procedure Set
     (Image : in out Mat; Row, Column : Integer; Value : Value_Type) is
   begin
      Set (Image, Position (Row, Column), Value);
   end Set;
   procedure Set
     (Image : in out Mat; Row, Column : Integer; Value : Channel_Array) is
   begin
      Set (Image, Position (Row, Column), Value);
   end Set;
end OpenCV.Core.Channel_Access;
