with AUnit.Assertions; use AUnit.Assertions;
with AUnit.Test_Caller;
with Mat_Test_Support; use Mat_Test_Support;
with OpenCV;           use OpenCV;
with OpenCV.Core;      use OpenCV.Core;
with OpenCV.Core.Channel_Access;
with OpenCV.Core.Bool_Access;
with OpenCV.Core.BFloat16_Access;
with OpenCV.Core.UInt64_Access;
with OpenCV.Core.Int64_Access;
with OpenCV.Core.UInt32_Access;
with OpenCV.Core.Float8_E4M3FN_Access;
with OpenCV.Core.Float8_E4M3FNUZ_Access;
with OpenCV.Core.Float32_Access;
with OpenCV.Core.Internal.Row_Data;

package body Extended_Depth_Tests is
   package Caller is new AUnit.Test_Caller (Mat_Test_Fixture);
   Result : aliased AUnit.Test_Suites.Test_Suite;
   use type Int64_Value;
   use type UInt64_Value;
   use type UInt8_Value;
   use type Float32_Value;
   use type Float32_Access.Float32_Classification;

   procedure Availability (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
      Version     : constant String := Native_Version_String;
      Five        : constant Boolean := Version (Version'First) = '5';
      FP8         : constant Boolean :=
        Version (Version'First .. Version'First + 2) = "5.1";
      Source      : constant Mat := Create (1, 1, (UInt8, 1));
      Destination : Mat;
   begin
      for D in Depth_Type loop
         declare
            Expected : constant Boolean :=
              (if D <= Float16 then True elsif D <= UInt32 then Five else FP8);
            procedure Allocate is
            begin
               Destination := Create (2, 3, (D, 1));
            end Allocate;
            procedure Allocate_ND is
            begin
               Destination := Create (Dimension_Array'(2, 2, 3), (D, 2));
            end Allocate_ND;
            procedure Convert is
            begin
               Source.Convert_To (Destination, D);
            end Convert;
         begin
            Assert (Is_Depth_Available (D) = Expected, Version & D'Image);
            if Expected then
               Allocate;
               Assert (Destination.Depth = D, "depth round trip " & D'Image);
            else
               Assert_Raises_OpenCV_Error
                 (Allocate'Access, "unavailable 2-D " & D'Image);
               Assert_Raises_OpenCV_Error
                 (Allocate_ND'Access, "unavailable N-D " & D'Image);
               Assert_Raises_OpenCV_Error
                 (Convert'Access, "unavailable conversion " & D'Image);
            end if;
         end;
      end loop;
   end Availability;

   generic
      with package IO is new Channel_Access (<>);
      Bytes : Mat_Size;
      Zero, Sample : IO.Value_Type;
   procedure Check_Storage (Test : in out Mat_Test_Fixture);

   procedure Check_Storage (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
      use IO;
      D                                  : constant Depth_Type :=
        Required_Depth;
      Pixel                              : constant Channel_Array (5 .. 7) :=
        (Value_Type'First, Sample, Value_Type'Last);
      Image, Volume, Alias, Deep, Copied : Mat;
      procedure Bad_Shape is
      begin
         Image := Create (Dimension_Array'(2, 0, 1), (D, 1));
      end Bad_Shape;
      procedure Bad_Channels is
      begin
         Image := Create (2, 2, (D, 129));
      end Bad_Channels;
      procedure Bad_Index is
      begin
         Set (Volume, (1, 2, 4), Pixel);
      end Bad_Index;
      procedure Bad_Length is
      begin
         Set (Volume, (1, 2, 3), Pixel (5 .. 6));
      end Bad_Length;
      procedure Bad_Scalar is
      begin
         Set (Volume, (1, 2, 3), Sample);
      end Bad_Scalar;
      procedure Bad_Depth is
         Other : Mat := Create (1, 1, (UInt8, 1));
      begin
         Set (Other, 0, 0, Sample);
      end Bad_Depth;
   begin
      if not Is_Depth_Available (D) then
         return;
      end if;
      Image := Create (3, 5, (D, 1));
      Assert
        (Image.Channel_Size = Bytes and then Image.Element_Size = Bytes,
         "scalar width");
      Set (Image, 1, 2, Zero);
      Assert (Get (Image, 1, 2) = Zero, "zero");
      Alias := Image;
      Deep := Image.Clone;
      Set (Alias, (1, 2), Sample);
      Assert
        (Get (Image, (1, 2)) = Sample and then Get (Deep, 1, 2) = Zero,
         "shallow vs deep");
      Image := Create (3, 5, (D, 3));
      declare
         View : Mat := Image.Region ((1, 0, 3, 3));
      begin
         Assert
           (not View.Is_Continuous and then View.Element_Size = 3 * Bytes,
            "strided ROI");
         Set (Image, 2, 4, Channel_Array'(0 .. 2 => Zero));
         Set (View, 2, 2, Pixel);
         View.Copy_To (Copied);
         Assert
           (Get (Image, 2, 3) = Pixel
            and then Get (Copied, 2, 2) = Pixel
            and then Get (Image, 2, 4) = Channel_Array'(0 .. 2 => Zero),
            "ROI and guard");
         Deep := View.Convert_To (D);
         Assert (Get (Deep, 2, 2) = Pixel, "identity conversion bits");
      end;
      Volume := Create (Dimension_Array'(2, 3, 4), (D, 3));
      declare
         View    : Mat := Volume.Slice (((0, 2), (1, 3), (1, 4)));
         Indices : constant Index_Array (8 .. 10) := (1, 1, 2);
      begin
         Assert
           (View.Shape = Dimension_Array'(2, 2, 3)
            and then not View.Is_Continuous,
            "ND stride");
         Set (View, Indices, Pixel);
         Assert (Get (Volume, (1, 2, 3)) = Pixel, "ND channel sequence");
      end;
      Image := Create (Dimension_Array'(2, 3, 4), (D, 1));
      Set (Image, (1, 1, 3), Sample);
      Assert (Get (Image, (1, 1, 3)) = Sample, "ND scalar");
      Assert_Raises_OpenCV_Error (Bad_Shape'Access, "invalid shape");
      Assert_Raises_OpenCV_Error (Bad_Channels'Access, "channel truncation");
      Assert_Raises_OpenCV_Error (Bad_Index'Access, "bad index");
      Assert_Raises_OpenCV_Error (Bad_Depth'Access, "wrong depth");
      Assert_Raises_OpenCV_Error (Bad_Length'Access, "short vector");
      Assert_Raises_OpenCV_Error (Bad_Scalar'Access, "wrong scalar");
      Assert (Get (Volume, (1, 2, 3)) = Pixel, "rejected writes are atomic");
   end Check_Storage;

   procedure U64 is new Check_Storage (UInt64_Access, 8, 0, 2**63 + 1);
   procedure S64 is new Check_Storage (Int64_Access, 8, 0, -(2**53 + 1));
   procedure U32 is new Check_Storage (UInt32_Access, 4, 0, 16#8000_0001#);
   procedure Flags is new Check_Storage (Bool_Access, 1, False, True);
   procedure BF is new Check_Storage (BFloat16_Access, 2, 0, 16#7FC1#);
   procedure FN is new Check_Storage (Float8_E4M3FN_Access, 1, 0, 16#80#);
   procedure UZ is new Check_Storage (Float8_E4M3FNUZ_Access, 1, 0, 16#80#);

   procedure Boolean_Bytes (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
      Flags_Mat : Mat;
      procedure Read_Invalid is
      begin
         Assert (Bool_Access.Get (Flags_Mat, 0, 0), "invalid byte accepted");
      end Read_Invalid;
   begin
      if Is_Depth_Available (Bool) then
         Flags_Mat := Create (1, 1, (Bool, 1));
         declare
            Row  : constant Internal.Row_Data.Borrowed_Row :=
              Internal.Row_Data.Borrow_Row (Flags_Mat, 0);
            Byte : UInt8_Value
            with Import, Address => Row.Address, Volatile;
         begin
            Bool_Access.Set (Flags_Mat, 0, 0, True);
            Assert (Byte = 1, "True byte");
            Bool_Access.Set (Flags_Mat, 0, 0, False);
            Assert (Byte = 0, "False byte");
            Byte := 255;
            Assert_Raises_OpenCV_Error
              (Read_Invalid'Access, "invalid Boolean byte");
            Byte := 0;
         end;
      end if;
   end Boolean_Bytes;

   procedure Conversion (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
      X, Y, Z : Mat;
      procedure Unsupported is
      begin
         Z := Add (Y, Y);
      end Unsupported;
   begin
      if not Is_Depth_Available (BFloat16) then
         return;
      end if;
      X := Create (1, 1, (UInt64, 1));
      UInt64_Access.Set (X, 0, 0, 2**53 + 1);
      X.Convert_To (Y, Int64);
      Assert (Int64_Access.Get (Y, 0, 0) = 2**53 + 1, "exact 64U -> 64S");
      X := Create (1, 1, (Float32, 1));
      Float32_Access.Set (X, 0, 0, 1.00390625);
      Y := X.Convert_To (BFloat16);
      Assert (BFloat16_Access.Get (Y, 0, 0) = 16#3F81#, "native bfloat tie");
      BFloat16_Access.Set (Y, 0, 0, 1);
      Z := Y.Convert_To (Float32);
      Assert (Float32_Access.Get (Z, 0, 0) = 2.0**(-133), "subnormal");
      BFloat16_Access.Set (Y, 0, 0, 16#7F80#);
      Z := Y.Convert_To (Float32);
      Assert
        (Float32_Access.Classify (Z, 0, 0) = Float32_Access.Positive_Infinity,
         "infinity");
      BFloat16_Access.Set (Y, 0, 0, 16#7FC1#);
      Z := Y.Convert_To (Float32);
      Assert
        (Float32_Access.Classify (Z, 0, 0) = Float32_Access.Not_A_Number,
         "NaN");
      Float32_Access.Set (X, 0, 0, -0.0);
      Y := X.Convert_To (BFloat16);
      Assert (BFloat16_Access.Get (Y, 0, 0) = 16#8000#, "negative zero");
      for D in BFloat16 .. Depth_Type'Last loop
         if Is_Depth_Available (D) then
            Float32_Access.Set (X, 0, 0, 1.0);
            Y := X.Convert_To (D);
            Z := Y.Convert_To (Float32);
            Assert
              (Float32_Access.Get (Z, 0, 0) = 1.0,
               "native round trip " & D'Image);
            if D in Bool | Float8_E4M3FN | Float8_E4M3FNUZ then
               Assert_Raises_OpenCV_Error
                 (Unsupported'Access, "unsupported add");
            else
               Z := Add (Y, Y);
               Assert
                 (Float32_Access.Get (Z.Convert_To (Float32), 0, 0) = 2.0,
                  "ordinary add");
            end if;
         end if;
      end loop;
      if Is_Depth_Available (Float8_E4M3FN) then
         for I in 0 .. 255 loop
            Y := Create (1, 1, (Float8_E4M3FN, 1));
            Float8_E4M3FN_Access.Set (Y, 0, 0, Float8_E4M3FN_Value (I));
            Assert
              (Float8_E4M3FN_Access.Get (Y, 0, 0) = Float8_E4M3FN_Value (I),
               "FN bits");
            Z := Create (1, 1, (Float8_E4M3FNUZ, 1));
            Float8_E4M3FNUZ_Access.Set (Z, 0, 0, Float8_E4M3FNUZ_Value (I));
            Assert
              (Float8_E4M3FNUZ_Access.Get (Z, 0, 0)
               = Float8_E4M3FNUZ_Value (I),
               "FNUZ bits");
         end loop;
         Float32_Access.Set (X, 0, 0, 1.0625);
         Y := X.Convert_To (Float8_E4M3FN);
         Z := X.Convert_To (Float8_E4M3FNUZ);
         Assert
           (Float8_E4M3FN_Access.Get (Y, 0, 0) = 16#38#
            and then Float8_E4M3FNUZ_Access.Get (Z, 0, 0) = 16#40#,
            "FP8 ties to even");
      end if;
   end Conversion;

   function Suite return AUnit.Test_Suites.Access_Test_Suite is
   begin
      Result.Add_Test
        (Caller.Create
           ("Depth availability and rejection", Availability'Access));
      Result.Add_Test (Caller.Create ("UInt64 storage", U64'Access));
      Result.Add_Test (Caller.Create ("Int64 storage", S64'Access));
      Result.Add_Test (Caller.Create ("UInt32 storage", U32'Access));
      Result.Add_Test (Caller.Create ("Bool storage", Flags'Access));
      Result.Add_Test
        (Caller.Create ("Bool byte validity", Boolean_Bytes'Access));
      Result.Add_Test (Caller.Create ("BFloat16 storage", BF'Access));
      Result.Add_Test (Caller.Create ("FP8 FN storage", FN'Access));
      Result.Add_Test (Caller.Create ("FP8 FNUZ storage", UZ'Access));
      Result.Add_Test
        (Caller.Create ("Native depth conversions", Conversion'Access));
      return Result'Access;
   end Suite;
end Extended_Depth_Tests;
