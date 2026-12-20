with Ada.Finalization;
with Ada.Unchecked_Conversion;
with AUnit.Assertions;
with AUnit.Test_Caller;
with Interfaces;
with Mat_Test_Support;
with OpenCV;
with OpenCV.Core;
with OpenCV.Core.Transfers;
with OpenCV.Core.Float16_Access;
with OpenCV.Core.Float32_Access;
with OpenCV.Core.Float64_Access;
with OpenCV.Core.UInt8_Access;

package body Compat_510_Tests is
   use OpenCV;
   use OpenCV.Core;
   use AUnit.Assertions;
   use type Interfaces.Unsigned_8;
   use type Interfaces.Unsigned_16;
   use type Interfaces.Unsigned_32;
   use type Interfaces.Unsigned_64;
   package T renames OpenCV.Core.Transfers;
   subtype Fixture is Mat_Test_Support.Mat_Test_Fixture;
   package Caller is new AUnit.Test_Caller (Fixture);
   Result : aliased AUnit.Test_Suites.Test_Suite;

   function Set_OpenCL
     (Enabled : Interfaces.Unsigned_8) return Interfaces.Unsigned_8
   with Import, Convention => C, External_Name => "umat_probe_set_opencl";
   function Use_OpenCL return Interfaces.Unsigned_8
   with Import, Convention => C, External_Name => "umat_probe_use_opencl";

   function Bits32 is new
     Ada.Unchecked_Conversion (Float32_Value, Interfaces.Unsigned_32);
   function From_Bits32 is new
     Ada.Unchecked_Conversion (Interfaces.Unsigned_32, Float32_Value);
   function Bits64 is new
     Ada.Unchecked_Conversion (Float64_Value, Interfaces.Unsigned_64);
   function From_Bits64 is new
     Ada.Unchecked_Conversion (Interfaces.Unsigned_64, Float64_Value);

   Negative_Zero_32 : constant Interfaces.Unsigned_32 := 16#8000_0000#;
   Negative_Zero_64 : constant Interfaces.Unsigned_64 :=
     16#8000_0000_0000_0000#;

   --  Widths cover the OpenCV 5.1 scalar-only rows (1, 8, 31) where the
   --  native probe observed -0, and a vector body plus tail (67).
   type Width_Array is array (Positive range <>) of Positive;
   Widths : constant Width_Array := (1, 8, 31, 67);

   --  Restores the caller's OpenCL state even when an assertion fails.
   type OpenCL_State is new Ada.Finalization.Limited_Controlled with record
      Previous : Interfaces.Unsigned_8 := 0;
   end record;
   overriding
   procedure Initialize (Self : in out OpenCL_State);
   overriding
   procedure Finalize (Self : in out OpenCL_State);

   overriding
   procedure Initialize (Self : in out OpenCL_State) is
   begin
      Self.Previous := Use_OpenCL;
   end Initialize;

   overriding
   procedure Finalize (Self : in out OpenCL_State) is
      Ignored : Interfaces.Unsigned_8;
   begin
      Ignored := Set_OpenCL (Self.Previous);
   end Finalize;

   --  Abs_Diff of +0/-0 operand pairs in both orders never yields -0;
   --  |a - b| has no negative zero. OpenCV 5.1's scalar kernel returned -0
   --  (native probe absdiff_half_*_w8; scratch probe for 32F/64F).
   procedure Abs_Diff_Signed_Zero (Test : in out Fixture) is
      pragma Unreferenced (Test);
   begin
      for Width of Widths loop
         declare
            L16, R16 : Mat := Create (1, Width, (Float16, 1));
            L32, R32 : Mat := Create (1, Width, (Float32, 1));
            L64, R64 : Mat := Create (1, Width, (Float64, 1));
            D32      : Mat := Create (1, Width, (Float32, 1));
         begin
            for C in 0 .. Width - 1 loop
               declare
                  Negative_Left : constant Boolean := C mod 2 = 0;
               begin
                  Float16_Access.Set
                    (L16,
                     0,
                     C,
                     Float16_From_Bits
                       (if Negative_Left then 16#8000# else 0));
                  Float16_Access.Set
                    (R16,
                     0,
                     C,
                     Float16_From_Bits
                       (if Negative_Left then 0 else 16#8000#));
                  Float32_Access.Set
                    (L32,
                     0,
                     C,
                     From_Bits32
                       (if Negative_Left then Negative_Zero_32 else 0));
                  Float32_Access.Set
                    (R32,
                     0,
                     C,
                     From_Bits32
                       (if Negative_Left then 0 else Negative_Zero_32));
                  Float64_Access.Set
                    (L64,
                     0,
                     C,
                     From_Bits64
                       (if Negative_Left then Negative_Zero_64 else 0));
                  Float64_Access.Set
                    (R64,
                     0,
                     C,
                     From_Bits64
                       (if Negative_Left then 0 else Negative_Zero_64));
               end;
            end loop;
            Abs_Diff (R32, L32, D32);
            declare
               F16 : constant Mat := Abs_Diff (L16, R16);
               B16 : constant Mat := Abs_Diff (R16, L16);
               F32 : constant Mat := Abs_Diff (L32, R32);
               B32 : constant Mat := Abs_Diff (R32, L32);
               F64 : constant Mat := Abs_Diff (L64, R64);
               B64 : constant Mat := Abs_Diff (R64, L64);
               U32 : constant Mat :=
                 T.To_Mat (Abs_Diff (T.To_UMat (L32), T.To_UMat (R32)));
            begin
               for C in 0 .. Width - 1 loop
                  Assert
                    (Float16_Bits (Float16_Access.Get (F16, 0, C)) = 0
                     and then Float16_Bits (Float16_Access.Get (B16, 0, C))
                              = 0,
                     "Float16 Abs_Diff of signed zeros is +0 in both orders");
                  Assert
                    (Bits32 (Float32_Access.Get (F32, 0, C)) = 0
                     and then Bits32 (Float32_Access.Get (B32, 0, C)) = 0
                     and then Bits32 (Float32_Access.Get (U32, 0, C)) = 0
                     and then Bits32 (Float32_Access.Get (D32, 0, C)) = 0,
                     "Float32 Mat, UMat and destination Abs_Diff are +0");
                  Assert
                    (Bits64 (Float64_Access.Get (F64, 0, C)) = 0
                     and then Bits64 (Float64_Access.Get (B64, 0, C)) = 0,
                     "Float64 Abs_Diff of signed zeros is +0");
               end loop;
            end;
         end;
      end loop;
   end Abs_Diff_Signed_Zero;

   --  The zero canonicalization leaves finite values bit-exact and keeps
   --  infinities, NaN and the smallest subnormal unchanged.
   procedure Abs_Diff_Values_Unchanged (Test : in out Fixture) is
      pragma Unreferenced (Test);
      pragma Suppress (Validity_Check);
      L      : Mat := Create (1, 5, (Float32, 1));
      R      : Mat := Create (1, 5, (Float32, 1));
      Output : Mat;
      V      : Float32_Value;
      use type Float32_Value;
   begin
      Float32_Access.Set (L, 0, 0, 3.5);
      Float32_Access.Set (R, 0, 0, -1.25);
      Float32_Access.Set (L, 0, 1, From_Bits32 (16#7F80_0000#));
      Float32_Access.Set (R, 0, 1, 1.0);
      Float32_Access.Set (L, 0, 2, From_Bits32 (16#7FC0_0000#));
      Float32_Access.Set (R, 0, 2, 1.0);
      Float32_Access.Set (L, 0, 3, From_Bits32 (16#0000_0001#));
      Float32_Access.Set (R, 0, 3, 0.0);
      Float32_Access.Set (L, 0, 4, -2.0);
      Float32_Access.Set (R, 0, 4, -2.0);
      Output := Abs_Diff (L, R);
      Assert (Float32_Access.Get (Output, 0, 0) = 4.75, "finite value exact");
      Assert
        (Bits32 (Float32_Access.Get (Output, 0, 1)) = 16#7F80_0000#,
         "+Infinity preserved");
      V := Float32_Access.Get (Output, 0, 2);
      Assert (V /= V, "NaN preserved");
      Assert
        (Bits32 (Float32_Access.Get (Output, 0, 3)) = 16#0000_0001#,
         "smallest subnormal preserved");
      Assert
        (Bits32 (Float32_Access.Get (Output, 0, 4)) = 0,
         "equal operands yield +0");
   end Abs_Diff_Values_Unchanged;

   --  R1: -0 Abs_Diff also comes from the ARM carotene HAL scalar remainder
   --  (OpenCV 4.x-5.1 Float32; pinned macOS 5.0.0_12 lane). Its NEON body
   --  covers 8 floats then 2-float chunks, so only an odd column count
   --  reaches the scalar (a >= b ? a - b : b - a) with a = -0, b = +0. Cover
   --  the remainder for noncontiguous operand and destination Regions, a
   --  reused destination and a UMat destination, for every float depth, and
   --  check the destination Region's neighbours are untouched.
   procedure Abs_Diff_Signed_Zero_Regions (Test : in out Fixture) is
      pragma Unreferenced (Test);
      Odd_Widths : constant Width_Array := (1, 3, 9, 11);
      Depths     : constant array (1 .. 3) of Depth_Type :=
        (Float16, Float32, Float64);
      function Is_Zero_Bits (Image : Mat; Column : Natural) return Boolean
      is (case Image.Depth is
            when Float16 =>
              Float16_Bits (Float16_Access.Get (Image, 0, Column)) = 0,
            when Float32 => Bits32 (Float32_Access.Get (Image, 0, Column)) = 0,
            when others  =>
              Bits64 (Float64_Access.Get (Image, 0, Column)) = 0);
      procedure Set_Zero
        (Image : in out Mat; Column : Natural; Negative : Boolean) is
      begin
         case Image.Depth is
            when Float16 =>
               Float16_Access.Set
                 (Image,
                  0,
                  Column,
                  Float16_From_Bits (if Negative then 16#8000# else 0));

            when Float32 =>
               Float32_Access.Set
                 (Image,
                  0,
                  Column,
                  From_Bits32 (if Negative then Negative_Zero_32 else 0));

            when others  =>
               Float64_Access.Set
                 (Image,
                  0,
                  Column,
                  From_Bits64 (if Negative then Negative_Zero_64 else 0));
         end case;
      end Set_Zero;
   begin
      for Depth of Depths loop
         for Width of Odd_Widths loop
            declare
               Left_Parent  : constant Mat :=
                 Create (3, Width + 4, (Depth, 1));
               Right_Parent : constant Mat :=
                 Create (3, Width + 2, (Depth, 1));
               Dest_Parent  : Mat := Create (3, Width + 6, (Depth, 1));
               Extent       : constant Size_Coordinate :=
                 Size_Coordinate (Width);
               Left         : Mat := Left_Parent.Region ((2, 1, Extent, 1));
               Right        : Mat := Right_Parent.Region ((1, 1, Extent, 1));
               Into         : Mat := Dest_Parent.Region ((3, 1, Extent, 1));
               Reused       : Mat := Create (1, Width, (Depth, 1));
               Into_U       : UMat := Create_UMat (1, Width, (Depth, 1));
            begin
               Dest_Parent.Set_To (Make_Scalar (1.0));
               for C in 0 .. Width - 1 loop
                  Set_Zero (Left, C, True);
                  Set_Zero (Right, C, False);
               end loop;
               Abs_Diff (Left, Right, Into);
               Abs_Diff (Left, Right, Reused);
               Abs_Diff (T.To_UMat (Left), T.To_UMat (Right), Into_U);
               declare
                  Returned : constant Mat := Abs_Diff (Left, Right);
                  From_U   : constant Mat := T.To_Mat (Into_U);
               begin
                  for C in 0 .. Width - 1 loop
                     Assert
                       (Is_Zero_Bits (Returned, C)
                        and then Is_Zero_Bits (Into, C)
                        and then Is_Zero_Bits (Reused, C)
                        and then Is_Zero_Bits (From_U, C),
                        "Abs_Diff (-0, +0) is +0 in every output form, "
                        & Depth'Image
                        & " width"
                        & Width'Image
                        & " column"
                        & C'Image);
                  end loop;
               end;
               Assert
                 (Into.Is_Submatrix and then Into.Columns = Width,
                  "Region destination storage reused");
               declare
                  Parent_64 : constant Mat := Dest_Parent.Convert_To (Float64);
                  use type Float64_Value;
               begin
                  for R in 0 .. 2 loop
                     for C in 0 .. Width + 5 loop
                        if R /= 1 or else C < 3 or else C >= 3 + Width then
                           Assert
                             (Float64_Access.Get (Parent_64, R, C) = 1.0,
                              "destination Region neighbours untouched");
                        end if;
                     end loop;
                  end loop;
               end;
            end;
         end loop;
      end loop;
   end Abs_Diff_Signed_Zero_Regions;

   --  R1: the public API rejects scalar arithmetic on more than four
   --  channels for every OpenCV version. OpenCV 5.1 natively broadcasts the
   --  4-element Scalar as a 4x1 array and accepts some such inputs with a
   --  changed shape; the Ada contract (independent Mat with Self's shape)
   --  must not follow that, so the Ada precondition stays authoritative.
   procedure Scalar_Wide_Channels_Rejected (Test : in out Fixture) is
      pragma Unreferenced (Test);
      Wide : constant Mat := Create (1, 10, (UInt8, 5));
      procedure Returned is
         Output : constant Mat := Wide.Add (Make_Scalar (1.0));
      begin
         pragma Unreferenced (Output);
      end Returned;
      procedure Into is
         Destination : Mat := Create (1, 10, (UInt8, 5));
      begin
         Wide.Subtract (Make_Scalar (1.0), Destination);
      end Into;
   begin
      Mat_Test_Support.Assert_Raises_OpenCV_Error
        (Returned'Access, "1-row five-channel scalar Add rejected");
      Mat_Test_Support.Assert_Raises_OpenCV_Error
        (Into'Access, "1-row five-channel scalar Subtract rejected");
   end Scalar_Wide_Channels_Rejected;

   --  Reduce of an empty Mat produces one row (Across_Rows) or one column
   --  (Across_Columns), as documented. OpenCV 5.1 returned the source shape
   --  (native probe reduce_empty_*).
   procedure Reduce_Empty_Shape (Test : in out Fixture) is
      pragma Unreferenced (Test);
      Default_Empty : Mat;
      Typed_Empty   : constant Mat := Create (0, 0, (UInt8, 1));
      Empty_Float   : constant Mat := Create (3, 0, (Float32, 2));
      Rows_Result   : Mat;
      Cols_Result   : Mat;
   begin
      for Source of Mat_Array'(Default_Empty, Typed_Empty) loop
         Rows_Result := Source.Reduce (Across_Rows, Average);
         Cols_Result := Source.Reduce (Across_Columns, Average);
         Assert
           (Rows_Result.Is_Empty
            and then Rows_Result.Rows = 1
            and then Rows_Result.Columns = 0
            and then Rows_Result.Depth = UInt8,
            "empty Across_Rows yields one empty row");
         Assert
           (Cols_Result.Is_Empty
            and then Cols_Result.Rows = 0
            and then Cols_Result.Columns = 1
            and then Cols_Result.Depth = UInt8,
            "empty Across_Columns yields one empty column");
      end loop;
      Rows_Result := Empty_Float.Reduce (Across_Rows, Sum, Float64);
      Assert
        (Rows_Result.Is_Empty
         and then Rows_Result.Rows = 1
         and then Rows_Result.Columns = 0
         and then Rows_Result.Depth = Float64
         and then Rows_Result.Channels = 2,
         "explicit output depth and channels on empty Across_Rows");
   end Reduce_Empty_Shape;

   --  Unsupported dtype combinations are still rejected for empty sources.
   procedure Reduce_Empty_Rejects_Unsupported (Test : in out Fixture) is
      pragma Unreferenced (Test);
      procedure Default_Sum is
         Empty  : constant Mat := Create (0, 0, (UInt8, 1));
         Output : constant Mat := Empty.Reduce (Across_Rows, Sum);
      begin
         pragma Unreferenced (Output);
      end Default_Sum;
   begin
      Mat_Test_Support.Assert_Raises_OpenCV_Error
        (Default_Sum'Access,
         "empty UInt8 Sum with default UInt8 output remains unsupported");
   end Reduce_Empty_Rejects_Unsupported;

   --  Empty Insert_Channel is a no-op and empty Extract_Channel yields an
   --  empty single-channel Mat. OpenCV 5.1 mixChannels rejects empty arrays
   --  (channels.cpp:118; native probes insertChannel_empty_*).
   procedure Empty_Channels (Test : in out Fixture) is
      pragma Unreferenced (Test);
      Typed_Source : constant Mat := Create (0, 0, (Float32, 1));
      Typed_Dest   : Mat := Create (0, 0, (Float32, 3));
      Default_Src  : Mat;
      Default_Dest : Mat;
      Extracted    : Mat;
   begin
      Typed_Dest.Insert_Channel (Typed_Source, 2);
      Assert
        (Typed_Dest.Is_Empty
         and then Typed_Dest.Depth = Float32
         and then Typed_Dest.Channels = 3,
         "typed empty Insert_Channel is a no-op preserving type");
      Default_Dest.Insert_Channel (Default_Src, 0);
      Assert (Default_Dest.Is_Empty, "default empty Insert_Channel no-op");
      Extracted := Create (0, 0, (Int16, 3)).Extract_Channel (1);
      Assert
        (Extracted.Is_Empty
         and then Extracted.Depth = Int16
         and then Extracted.Channels = 1
         and then Extracted.Rows = 0
         and then Extracted.Columns = 0,
         "typed empty Extract_Channel yields 0x0 single channel");
   end Empty_Channels;

   --  Out-of-range channels on empty Mats are still rejected.
   procedure Empty_Channels_Reject_Invalid (Test : in out Fixture) is
      pragma Unreferenced (Test);
      procedure Bad_Extract is
         Output : constant Mat :=
           Create (0, 0, (UInt8, 2)).Extract_Channel (2);
      begin
         pragma Unreferenced (Output);
      end Bad_Extract;
      procedure Bad_Insert is
         Destination : Mat := Create (0, 0, (UInt8, 2));
      begin
         Destination.Insert_Channel (Create (0, 0, (UInt8, 1)), 2);
      end Bad_Insert;
   begin
      Mat_Test_Support.Assert_Raises_OpenCV_Error
        (Bad_Extract'Access, "empty Extract_Channel channel out of range");
      Mat_Test_Support.Assert_Raises_OpenCV_Error
        (Bad_Insert'Access, "empty Insert_Channel channel out of range");
   end Empty_Channels_Reject_Invalid;

   --  An empty Mat with all borders zero yields an empty result. OpenCV 5.1
   --  copyMakeBorder asserts !_src.empty() (copy.cpp:1247).
   procedure Copy_Make_Border_Empty (Test : in out Fixture) is
      pragma Unreferenced (Test);
      Default_Empty : Mat;
      Typed_Empty   : constant Mat := Create (0, 0, (Int16, 2));
      A             : constant Mat :=
        Default_Empty.Copy_Make_Border (0, 0, 0, 0, Constant_Border);
      B             : constant Mat :=
        Typed_Empty.Copy_Make_Border (0, 0, 0, 0, Replicate);
   begin
      Assert (A.Is_Empty, "default empty with zero borders");
      Assert
        (B.Is_Empty
         and then B.Depth = Int16
         and then B.Channels = 2
         and then B.Rows = 0
         and then B.Columns = 0,
         "typed empty with zero borders preserves type");
   end Copy_Make_Border_Empty;

   --  UMat Sqrt returns NaN for negative inputs, including -Infinity, on
   --  the CPU route (OpenCL inactive), matching Mat Sqrt and the documented
   --  contract. OpenCV 5.1 returned +Infinity for sqrt(-Infinity) in small
   --  arrays (native probe sqrt_UMat_w3/w8).
   procedure UMat_Sqrt_Negative_CPU (Test : in out Fixture) is
      pragma Unreferenced (Test);
      pragma Suppress (Validity_Check);
      State   : OpenCL_State;
      Ignored : Interfaces.Unsigned_8;
      pragma Unreferenced (State);
   begin
      Ignored := Set_OpenCL (0);
      Assert (Use_OpenCL = 0, "OpenCL inactive for the CPU-route regression");
      for Width of Widths loop
         declare
            Host   : Mat := Create (1, Width, (Float32, 1));
            Into_R : UMat := Create_UMat (1, Width, (Float32, 1));
            V      : Float32_Value;
            use type Float32_Value;
         begin
            for C in 0 .. Width - 1 loop
               Float32_Access.Set
                 (Host,
                  0,
                  C,
                  (case C mod 4 is
                     when 0      => From_Bits32 (16#FF80_0000#),
                     when 1      => -4.0,
                     when 2      => From_Bits32 (16#7F80_0000#),
                     when others => 9.0));
            end loop;
            Sqrt (T.To_UMat (Host), Into_R);
            declare
               Results : constant Mat_Array :=
                 (Sqrt (Host),
                  T.To_Mat (Sqrt (T.To_UMat (Host))),
                  T.To_Mat (Into_R));
            begin
               for Observed of Results loop
                  for C in 0 .. Width - 1 loop
                     V := Float32_Access.Get (Observed, 0, C);
                     case C mod 4 is
                        when 0 | 1  =>
                           Assert (V /= V, "negative Sqrt input is NaN");

                        when 2      =>
                           Assert
                             (Bits32 (V) = 16#7F80_0000#, "+Infinity stays");

                        when others =>
                           Assert (V = 3.0, "finite square root");
                     end case;
                  end loop;
               end loop;
            end;
         end;
      end loop;
   end UMat_Sqrt_Negative_CPU;

   --  Masked UMat bitwise operations producing a new result zero the
   --  unselected elements whether OpenCL is active or not. OpenCV 5.1's
   --  OpenCL bitwise path left them uninitialized (native probe
   --  masked_fresh_and_*; fails only when OpenCL is genuinely active).
   procedure UMat_Masked_Bitwise_Fresh (Test : in out Fixture) is
      pragma Unreferenced (Test);
      State   : OpenCL_State;
      Ignored : Interfaces.Unsigned_8;
      pragma Unreferenced (State);
   begin
      for Enabled in Interfaces.Unsigned_8 range 0 .. 1 loop
         Ignored := Set_OpenCL (Enabled);
         for Attempt in 1 .. 4 loop
            declare
               A         : UMat := Create_UMat (3, 37, (UInt8, 1));
               B         : UMat := Create_UMat (3, 37, (UInt8, 1));
               Host_Mask : Mat := Create (3, 37, (UInt8, 1));
               Mask      : UMat;
            begin
               A.Set_To (Make_Scalar (204.0));
               B.Set_To (Make_Scalar (170.0));
               for R in 0 .. 2 loop
                  for C in 0 .. 36 loop
                     UInt8_Access.Set
                       (Host_Mask,
                        R,
                        C,
                        (if (R + C) mod 2 = 0 then 255 else 0));
                  end loop;
               end loop;
               Mask := T.To_UMat (Host_Mask);
               declare
                  And_R : constant Mat := T.To_Mat (Bitwise_And (A, B, Mask));
                  Not_R : constant Mat := T.To_Mat (Bitwise_Not (A, Mask));
               begin
                  for R in 0 .. 2 loop
                     for C in 0 .. 36 loop
                        if (R + C) mod 2 = 0 then
                           Assert
                             (UInt8_Access.Get (And_R, R, C) = 16#88#
                              and then UInt8_Access.Get (Not_R, R, C) = 16#33#,
                              "selected elements computed");
                        else
                           Assert
                             (UInt8_Access.Get (And_R, R, C) = 0
                              and then UInt8_Access.Get (Not_R, R, C) = 0,
                              "unselected elements of a new result are zero");
                        end if;
                     end loop;
                  end loop;
               end;
            end;
         end loop;
      end loop;
   end UMat_Masked_Bitwise_Fresh;

   --  A compatible masked destination keeps unselected values and remains
   --  attached to its alias: the zero fill applies only to reallocation.
   procedure UMat_Masked_Bitwise_Reuse (Test : in out Fixture) is
      pragma Unreferenced (Test);
      State   : OpenCL_State;
      Ignored : Interfaces.Unsigned_8;
      pragma Unreferenced (State);
   begin
      for Enabled in Interfaces.Unsigned_8 range 0 .. 1 loop
         Ignored := Set_OpenCL (Enabled);
         declare
            A           : UMat := Create_UMat (2, 9, (UInt8, 1));
            B           : UMat := Create_UMat (2, 9, (UInt8, 1));
            Host_Mask   : Mat := Create (2, 9, (UInt8, 1));
            Destination : UMat := Create_UMat (2, 9, (UInt8, 1));
            Alias       : constant UMat := Destination;
            Observed    : Mat;
         begin
            A.Set_To (Make_Scalar (204.0));
            B.Set_To (Make_Scalar (170.0));
            Destination.Set_To (Make_Scalar (7.0));
            for C in 0 .. 8 loop
               UInt8_Access.Set (Host_Mask, 0, C, 255);
               UInt8_Access.Set (Host_Mask, 1, C, 0);
            end loop;
            Bitwise_And (A, B, T.To_UMat (Host_Mask), Destination);
            Observed := T.To_Mat (Alias);
            for C in 0 .. 8 loop
               Assert
                 (UInt8_Access.Get (Observed, 0, C) = 16#88#
                  and then UInt8_Access.Get (Observed, 1, C) = 7,
                  "compatible destination reused; unselected values kept");
            end loop;
         end;
      end loop;
   end UMat_Masked_Bitwise_Reuse;

   function Suite return AUnit.Test_Suites.Access_Test_Suite is
   begin
      Result.Add_Test
        (Caller.Create
           ("Compat 5.1 Abs_Diff signed zero symmetry",
            Abs_Diff_Signed_Zero'Access));
      Result.Add_Test
        (Caller.Create
           ("Compat 5.1 Abs_Diff values unchanged",
            Abs_Diff_Values_Unchanged'Access));
      Result.Add_Test
        (Caller.Create
           ("Compat R1 Abs_Diff signed zero Regions and odd widths",
            Abs_Diff_Signed_Zero_Regions'Access));
      Result.Add_Test
        (Caller.Create
           ("Compat R1 scalar arithmetic rejects more than four channels",
            Scalar_Wide_Channels_Rejected'Access));
      Result.Add_Test
        (Caller.Create
           ("Compat 5.1 Reduce empty documented shape",
            Reduce_Empty_Shape'Access));
      Result.Add_Test
        (Caller.Create
           ("Compat 5.1 Reduce empty unsupported depth",
            Reduce_Empty_Rejects_Unsupported'Access));
      Result.Add_Test
        (Caller.Create
           ("Compat 5.1 empty Insert/Extract_Channel", Empty_Channels'Access));
      Result.Add_Test
        (Caller.Create
           ("Compat 5.1 empty channel validation",
            Empty_Channels_Reject_Invalid'Access));
      Result.Add_Test
        (Caller.Create
           ("Compat 5.1 empty Copy_Make_Border",
            Copy_Make_Border_Empty'Access));
      Result.Add_Test
        (Caller.Create
           ("Compat 5.1 UMat Sqrt negative CPU route",
            UMat_Sqrt_Negative_CPU'Access));
      Result.Add_Test
        (Caller.Create
           ("Compat 5.1 UMat masked bitwise fresh zero",
            UMat_Masked_Bitwise_Fresh'Access));
      Result.Add_Test
        (Caller.Create
           ("Compat 5.1 UMat masked bitwise reuse",
            UMat_Masked_Bitwise_Reuse'Access));
      return Result'Access;
   end Suite;

end Compat_510_Tests;
