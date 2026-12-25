with AUnit.Assertions;              use AUnit.Assertions;
with AUnit.Test_Caller;
with Ada.Containers.Vectors;
with Ada.IO_Exceptions;
with Ada.Streams;                   use Ada.Streams;
with Interfaces;                    use Interfaces;
with Mat_Test_Support;              use Mat_Test_Support;
with OpenCV;                        use OpenCV;
with OpenCV.Core.Affine_Transforms; use OpenCV.Core.Affine_Transforms;
with OpenCV.Core.Fixed_Matrices;
with OpenCV.Core.Float32_Matx4x4;
with OpenCV.Core.Float64_Matx4x4;
with Stream_Test_Support;           use Stream_Test_Support;

package body Affine_Stream_Tests is

   package Caller is new AUnit.Test_Caller (Mat_Test_Fixture);
   Result : aliased AUnit.Test_Suites.Test_Suite;

   --  Each attribute is used from one library-level subprogram.

   procedure Read_32
     (S : not null access Root_Stream_Type'Class; V : in out Float32_Affine3)
   is
   begin
      Float32_Affine3'Read (S, V);
   end Read_32;

   procedure Write_32
     (S : not null access Root_Stream_Type'Class; V : Float32_Affine3) is
   begin
      Float32_Affine3'Write (S, V);
   end Write_32;

   function Input_32
     (S : not null access Root_Stream_Type'Class) return Float32_Affine3 is
   begin
      return Float32_Affine3'Input (S);
   end Input_32;

   procedure Output_32
     (S : not null access Root_Stream_Type'Class; V : Float32_Affine3) is
   begin
      Float32_Affine3'Output (S, V);
   end Output_32;

   procedure Read_64
     (S : not null access Root_Stream_Type'Class; V : in out Float64_Affine3)
   is
   begin
      Float64_Affine3'Read (S, V);
   end Read_64;

   procedure Write_64
     (S : not null access Root_Stream_Type'Class; V : Float64_Affine3) is
   begin
      Float64_Affine3'Write (S, V);
   end Write_64;

   function Input_64
     (S : not null access Root_Stream_Type'Class) return Float64_Affine3 is
   begin
      return Float64_Affine3'Input (S);
   end Input_64;

   procedure Output_64
     (S : not null access Root_Stream_Type'Class; V : Float64_Affine3) is
   begin
      Float64_Affine3'Output (S, V);
   end Output_64;

   procedure Load (Target : in out Memory_Stream; Image : Stream_Element_Array)
   is
   begin
      Target.Data (1 .. Image'Length) := Image;
      Target.Length := Image'Length;
      Target.Position := 0;
   end Load;

   --  Non-finite values are injected as bit patterns, so the tests never hold
   --  a NaN or infinity in a floating-point object.
   generic
      Name : String;
      type Real is digits <>;
      type Bits is mod <>;
      type Affine is private;
      with package M4 is new
        OpenCV.Core.Fixed_Matrices
          (Element_Type => Real,
           Row_Count    => 4,
           Column_Count => 4);
      Quiet_NaN, Signalling_NaN, Infinity, Negative_Infinity : Bits;
      Negative_Zero : Bits;
      with function From_Matrix (Matrix : M4.Matrix) return Affine is <>;
      with function To_Matrix (Transform : Affine) return M4.Matrix is <>;
      with
        procedure Read_Value
          (S : not null access Root_Stream_Type'Class; V : in out Affine);
      with
        procedure Write_Value
          (S : not null access Root_Stream_Type'Class; V : Affine);
      with
        function Input_Value
          (S : not null access Root_Stream_Type'Class) return Affine;
      with
        procedure Output_Value
          (S : not null access Root_Stream_Type'Class; V : Affine);
   package Checks is
      procedure Representation;
      procedure Round_Trips;
      procedure Invalid_Last_Row;
      procedure Non_Finite;
      procedure Truncated;
      procedure Malformed;
   end Checks;

   package body Checks is
      use type M4.Matrix;

      Width : constant Stream_Element_Offset :=
        Real'Size / Stream_Element'Size;
      Size  : constant Stream_Element_Offset := 16 * Width;

      subtype Image is Stream_Element_Array (1 .. Size);

      function Block
        (A, B, C, D, E, F, G, H, I : Real; X, Y, Z : Real := 0.0)
         return M4.Matrix
      is ((A, B, C, X), (D, E, F, Y), (G, H, I, Z), (0.0, 0.0, 0.0, 1.0));

      Tiny : constant Real := Real'Succ (0.0);
      Huge : constant Real := Real'Last;

      --  Identity, rotation, translation, scale, shear, reflection, singular
      --  and extreme finite magnitudes.
      Samples : constant array (1 .. 10) of M4.Matrix :=
        (Block (1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 1.0),
         Block (0.0, -1.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0),
         Block (1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 1.0, 4.0, -5.0, 6.0),
         Block (2.0, 0.0, 0.0, 0.0, 0.5, 0.0, 0.0, 0.0, 7.0),
         Block (1.0, 3.0, -2.0, 0.0, 1.0, 4.0, 0.0, 0.0, 1.0, 1.0, 2.0, 3.0),
         Block (-1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 1.0),
         Block (0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 1.0, 1.0, 1.0),
         Block
           (1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 1.0, Huge, -Huge, Huge),
         Block
           (Huge, 0.0, 0.0, 0.0, -Huge, 0.0, 0.0, 0.0, Huge, Tiny, 0.0, 0.0),
         Block (Tiny, 0.0, 0.0, 0.0, Tiny, 0.0, 0.0, 0.0, -Tiny));

      --  A value no rejected stream below contains.
      Marker : constant M4.Matrix :=
        Block (3.0, 0.0, 0.0, 0.0, 5.0, 0.0, 0.0, 0.0, 9.0, 11.0, 13.0, 15.0);

      --  The 16 elements in row-major order: the representation written by the
      --  predefined attributes before this type had its own.
      function Elements (Matrix : M4.Matrix) return Image is
         Target : aliased Memory_Stream;
      begin
         for Row in Matrix'Range (1) loop
            for Column in Matrix'Range (2) loop
               Real'Write (Target'Access, Matrix (Row, Column));
            end loop;
         end loop;
         Assert (Target.Length = Size, Name & ": element image size");
         return Target.Data (1 .. Size);
      end Elements;

      procedure Patch (Target : in out Image; Index : Natural; Value : Real) is
         Scratch : aliased Memory_Stream;
         First   : constant Stream_Element_Offset :=
           Target'First + Stream_Element_Offset (Index) * Width;
      begin
         Real'Write (Scratch'Access, Value);
         Target (First .. First + Width - 1) := Scratch.Data (1 .. Width);
      end Patch;

      procedure Patch_Bits
        (Target : in out Image; Index : Natural; Value : Bits)
      is
         Scratch : aliased Memory_Stream;
         First   : constant Stream_Element_Offset :=
           Target'First + Stream_Element_Offset (Index) * Width;
      begin
         Bits'Write (Scratch'Access, Value);
         Assert (Scratch.Length = Width, Name & ": bit pattern size");
         Target (First .. First + Width - 1) := Scratch.Data (1 .. Width);
      end Patch_Bits;

      --  'Read and 'Input both raise Data_Error, and 'Read leaves its target
      --  unchanged.
      procedure Check_Rejected (Data : Image; Message : String) is
         Source : aliased Memory_Stream;
         Value  : Affine := From_Matrix (Marker);
      begin
         Load (Source, Data);
         begin
            Read_Value (Source'Access, Value);
            Assert (False, Name & ": 'Read accepted " & Message);
         exception
            when Ada.IO_Exceptions.Data_Error =>
               null;
         end;
         Assert
           (To_Matrix (Value) = Marker, Name & ": 'Read published " & Message);

         Load (Source, Data);
         begin
            Value := Input_Value (Source'Access);
            Assert (False, Name & ": 'Input accepted " & Message);
         exception
            when Ada.IO_Exceptions.Data_Error =>
               null;
         end;
         Assert
           (To_Matrix (Value) = Marker,
            Name & ": 'Input published " & Message);
      end Check_Rejected;

      procedure Representation is
      begin
         for Matrix of Samples loop
            declare
               Written, Output : aliased Memory_Stream;
               Value           : constant Affine := From_Matrix (Matrix);
            begin
               Write_Value (Written'Access, Value);
               Output_Value (Output'Access, Value);
               Assert
                 (Written.Data (1 .. Written.Length) = Elements (Matrix),
                  Name & ": 'Write is the 16 elements in row-major order");
               Assert
                 (Output.Data (1 .. Output.Length) = Elements (Matrix),
                  Name & ": 'Output adds no header");
            end;
         end loop;
      end Representation;

      procedure Round_Trips is
         Both    : aliased Memory_Stream;
         Default : Affine;
         pragma Warnings (Off, Default);
      begin
         Assert
           (To_Matrix (Default) = Samples (1), Name & ": default is identity");
         for Matrix of Samples loop
            declare
               Stream : aliased Memory_Stream;
               Value  : Affine := From_Matrix (Marker);
            begin
               Write_Value (Stream'Access, From_Matrix (Matrix));
               Output_Value (Stream'Access, From_Matrix (Matrix));
               Read_Value (Stream'Access, Value);
               Assert (To_Matrix (Value) = Matrix, Name & ": 'Write / 'Read");
               Assert
                 (To_Matrix (Input_Value (Stream'Access)) = Matrix,
                  Name & ": 'Output / 'Input");
               Assert (Stream.Position = 2 * Size, Name & ": consumed size");
            end;
         end loop;
         Write_Value (Both'Access, Default);
         Assert
           (Both.Data (1 .. Both.Length) = Elements (Samples (1)),
            Name & ": default object is written as the identity");
      end Round_Trips;

      procedure Invalid_Last_Row is
         Good : constant Image := Elements (Samples (5));

         procedure Reject (Index : Natural; Value : Real) is
            Data : Image := Good;
         begin
            Patch (Data, Index, Value);
            Check_Rejected
              (Data, "element" & Index'Image & " =" & Value'Image);
         end Reject;
      begin
         for Index in 12 .. 14 loop
            Reject (Index, 1.0);
            Reject (Index, -1.0);
            Reject (Index, Tiny);
         end loop;
         Reject (15, 0.0);
         Reject (15, 2.0);
         Reject (15, -1.0);
         Reject (15, Real'Succ (1.0));
         Reject (15, Real'Pred (1.0));
         --  Negative zero equals zero, as for From_Matrix. It is injected as
         --  a bit pattern because the static expression -0.0 is positive.
         declare
            Source : aliased Memory_Stream;
            Data   : Image := Good;
         begin
            Patch_Bits (Data, 12, Negative_Zero);
            Load (Source, Data);
            Assert
              (To_Matrix (Input_Value (Source'Access)) = Samples (5),
               Name & ": negative zero in row 3");
         end;
      end Invalid_Last_Row;

      procedure Non_Finite is
         Patterns : constant array (1 .. 4) of Bits :=
           (Quiet_NaN, Signalling_NaN, Infinity, Negative_Infinity);
      begin
         for Index in 0 .. 15 loop
            for Pattern of Patterns loop
               declare
                  Data : Image := Elements (Samples (5));
               begin
                  Patch_Bits (Data, Index, Pattern);
                  Check_Rejected
                    (Data, "non-finite element" & Index'Image & Pattern'Image);
               end;
            end loop;
         end loop;
      end Non_Finite;

      procedure Truncated is
         Data : constant Image := Elements (Samples (5));
      begin
         for Length in 0 .. Size - 1 loop
            declare
               Source : aliased Memory_Stream;
               Value  : Affine := From_Matrix (Marker);
            begin
               Load (Source, Data (1 .. Length));
               begin
                  Read_Value (Source'Access, Value);
                  Assert (False, Name & ": truncated 'Read" & Length'Image);
               exception
                  when Ada.IO_Exceptions.End_Error =>
                     null;
               end;
               Assert
                 (To_Matrix (Value) = Marker,
                  Name & ": truncated 'Read published" & Length'Image);
               Load (Source, Data (1 .. Length));
               begin
                  Value := Input_Value (Source'Access);
                  Assert (False, Name & ": truncated 'Input" & Length'Image);
               exception
                  when Ada.IO_Exceptions.End_Error =>
                     null;
               end;
            end;
         end loop;
      end Truncated;

      procedure Malformed is
         Good    : constant Image := Elements (Samples (5));
         Shifted : constant Image := 16#A5# & Good (1 .. Size - 1);
         Bad     : Image := Good;
         Both    : aliased Memory_Stream;
         Value   : Affine;
      begin
         Check_Rejected ((others => 0), "all zero bytes");
         Check_Rejected ((others => 16#FF#), "all one bits");
         Check_Rejected (Shifted, "data shifted by one byte");
         --  A rejected value is consumed whole, so the next one still reads.
         Patch (Bad, 15, 2.0);
         Load (Both, Bad & Good);
         begin
            Read_Value (Both'Access, Value);
            Assert (False, Name & ": invalid first value accepted");
         exception
            when Ada.IO_Exceptions.Data_Error =>
               null;
         end;
         Read_Value (Both'Access, Value);
         Assert
           (To_Matrix (Value) = Samples (5),
            Name & ": value after a rejected one");
      end Malformed;

   end Checks;

   package Single is new
     Checks
       (Name              => "Float32",
        Real              => Float32_Value,
        Bits              => Unsigned_32,
        Affine            => Float32_Affine3,
        M4                => OpenCV.Core.Float32_Matx4x4,
        Quiet_NaN         => 16#7FC0_0000#,
        Signalling_NaN    => 16#7F80_0001#,
        Infinity          => 16#7F80_0000#,
        Negative_Infinity => 16#FF80_0000#,
        Negative_Zero     => 16#8000_0000#,
        Read_Value        => Read_32,
        Write_Value       => Write_32,
        Input_Value       => Input_32,
        Output_Value      => Output_32);

   package Double is new
     Checks
       (Name              => "Float64",
        Real              => Float64_Value,
        Bits              => Unsigned_64,
        Affine            => Float64_Affine3,
        M4                => OpenCV.Core.Float64_Matx4x4,
        Quiet_NaN         => 16#7FF8_0000_0000_0000#,
        Signalling_NaN    => 16#7FF0_0000_0000_0001#,
        Infinity          => 16#7FF0_0000_0000_0000#,
        Negative_Infinity => 16#FFF0_0000_0000_0000#,
        Negative_Zero     => 16#8000_0000_0000_0000#,
        Read_Value        => Read_64,
        Write_Value       => Write_64,
        Input_Value       => Input_64,
        Output_Value      => Output_64);

   --  Composite, derived, generic-formal and container reads all go through
   --  the same attributes. Each case reads a valid value followed by one whose
   --  row 3 is (1, 0, 0, 1).

   generic
      type Item is private;
   procedure Generic_Read
     (S : not null access Root_Stream_Type'Class; V : in out Item);

   procedure Generic_Read
     (S : not null access Root_Stream_Type'Class; V : in out Item) is
   begin
      Item'Read (S, V);
   end Generic_Read;

   procedure Formal_Read_32 is new Generic_Read (Float32_Affine3);
   procedure Formal_Read_64 is new Generic_Read (Float64_Affine3);

   type Pair_32 is record
      First, Second : Float32_Affine3;
   end record;
   type Pair_64 is record
      First, Second : Float64_Affine3;
   end record;
   type Array_32 is array (1 .. 2) of Float32_Affine3;
   type Array_64 is array (1 .. 2) of Float64_Affine3;
   type Derived_32 is new Float32_Affine3;
   type Derived_64 is new Float64_Affine3;

   package Vectors_32 is new Ada.Containers.Vectors (Natural, Float32_Affine3);
   package Vectors_64 is new Ada.Containers.Vectors (Natural, Float64_Affine3);

   --  Writes the identity Count times and then corrupts element (3, 0) of
   --  value number Bad (from one).
   procedure Fill_32 (Target : in out Memory_Stream; Count, Bad : Positive) is
   begin
      for Index in 1 .. Count loop
         Write_32 (Target'Access, Float32_Affine3'(Identity));
      end loop;
      declare
         Scratch : aliased Memory_Stream;
         First   : constant Stream_Element_Offset :=
           Target.Length - Stream_Element_Offset (Count - Bad + 1) * 64 + 48;
      begin
         Float32_Value'Write (Scratch'Access, 1.0);
         Target.Data (First + 1 .. First + 4) := Scratch.Data (1 .. 4);
      end;
   end Fill_32;

   procedure Fill_64 (Target : in out Memory_Stream; Count, Bad : Positive) is
   begin
      for Index in 1 .. Count loop
         Write_64 (Target'Access, Float64_Affine3'(Identity));
      end loop;
      declare
         Scratch : aliased Memory_Stream;
         First   : constant Stream_Element_Offset :=
           Target.Length - Stream_Element_Offset (Count - Bad + 1) * 128 + 96;
      begin
         Float64_Value'Write (Scratch'Access, 1.0);
         Target.Data (First + 1 .. First + 8) := Scratch.Data (1 .. 8);
      end;
   end Fill_64;

   procedure Expect_Data_Error
     (Attempt : not null access procedure; Message : String) is
   begin
      Attempt.all;
      Assert (False, "accepted an invalid value: " & Message);
   exception
      when Ada.IO_Exceptions.Data_Error =>
         null;
   end Expect_Data_Error;

   procedure Composite_Reads (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
      Identity_32 : constant Float32_Affine3 := Identity;
      Identity_64 : constant Float64_Affine3 := Identity;
      Source      : aliased Memory_Stream;

      procedure Reset (Count, Bad : Positive; Single : Boolean) is
      begin
         Source.Length := 0;
         Source.Position := 0;
         if Single then
            Fill_32 (Source, Count, Bad);
         else
            Fill_64 (Source, Count, Bad);
         end if;
      end Reset;

      Record_32   : Pair_32;
      Record_64   : Pair_64;
      Elements_32 : Array_32;
      Elements_64 : Array_64;
      Other_32    : Derived_32;
      Other_64    : Derived_64;
      Plain_32    : Float32_Affine3;
      Plain_64    : Float64_Affine3;
      List_32     : Vectors_32.Vector;
      List_64     : Vectors_64.Vector;

      procedure Record_Single is
      begin
         Pair_32'Read (Source'Access, Record_32);
      end Record_Single;
      procedure Record_Double is
      begin
         Pair_64'Read (Source'Access, Record_64);
      end Record_Double;
      procedure Array_Single is
      begin
         Array_32'Read (Source'Access, Elements_32);
      end Array_Single;
      procedure Array_Double is
      begin
         Array_64'Read (Source'Access, Elements_64);
      end Array_Double;
      procedure Derived_Single is
      begin
         Derived_32'Read (Source'Access, Other_32);
      end Derived_Single;
      procedure Derived_Double is
      begin
         Derived_64'Read (Source'Access, Other_64);
      end Derived_Double;
      procedure Formal_Single is
      begin
         Formal_Read_32 (Source'Access, Plain_32);
      end Formal_Single;
      procedure Formal_Double is
      begin
         Formal_Read_64 (Source'Access, Plain_64);
      end Formal_Double;
      procedure List_Single is
      begin
         Vectors_32.Vector'Read (Source'Access, List_32);
      end List_Single;
      procedure List_Double is
      begin
         Vectors_64.Vector'Read (Source'Access, List_64);
      end List_Double;
   begin
      Reset (2, 2, Single => True);
      Expect_Data_Error (Record_Single'Access, "Float32 record");
      Assert (Record_32.Second = Identity_32, "Float32 record component");
      Reset (2, 2, Single => False);
      Expect_Data_Error (Record_Double'Access, "Float64 record");
      Assert (Record_64.Second = Identity_64, "Float64 record component");

      Reset (2, 2, Single => True);
      Expect_Data_Error (Array_Single'Access, "Float32 array");
      Assert (Elements_32 (2) = Identity_32, "Float32 array element");
      Reset (2, 2, Single => False);
      Expect_Data_Error (Array_Double'Access, "Float64 array");
      Assert (Elements_64 (2) = Identity_64, "Float64 array element");

      Reset (1, 1, Single => True);
      Expect_Data_Error (Derived_Single'Access, "Float32 derived type");
      Assert
        (Float32_Affine3 (Other_32) = Identity_32, "Float32 derived value");
      Reset (1, 1, Single => False);
      Expect_Data_Error (Derived_Double'Access, "Float64 derived type");
      Assert
        (Float64_Affine3 (Other_64) = Identity_64, "Float64 derived value");

      Reset (1, 1, Single => True);
      Expect_Data_Error (Formal_Single'Access, "Float32 generic formal");
      Assert (Plain_32 = Identity_32, "Float32 generic value");
      Reset (1, 1, Single => False);
      Expect_Data_Error (Formal_Double'Access, "Float64 generic formal");
      Assert (Plain_64 = Identity_64, "Float64 generic value");

      --  A container holds only the elements read before the failure.
      Source.Length := 0;
      Source.Position := 0;
      Ada.Containers.Count_Type'Write (Source'Access, 2);
      Fill_32 (Source, 2, 2);
      Expect_Data_Error (List_Single'Access, "Float32 vector");
      Assert
        (Natural (List_32.Length) = 1
         and then List_32.First_Element = Identity_32,
         "Float32 vector contents");
      Source.Length := 0;
      Source.Position := 0;
      Ada.Containers.Count_Type'Write (Source'Access, 2);
      Fill_64 (Source, 2, 2);
      Expect_Data_Error (List_Double'Access, "Float64 vector");
      Assert
        (Natural (List_64.Length) = 1
         and then List_64.First_Element = Identity_64,
         "Float64 vector contents");
   end Composite_Reads;

   --  The written identity of one precision is not accepted as the other.
   procedure Precision_Mismatch (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
      Narrow, Wide : aliased Memory_Stream;
      Value_32     : Float32_Affine3;
      Value_64     : Float64_Affine3;
   begin
      Write_32 (Narrow'Access, Float32_Affine3'(Identity));
      Write_64 (Wide'Access, Float64_Affine3'(Identity));
      begin
         Read_64 (Narrow'Access, Value_64);
         Assert (False, "Float32 data accepted as Float64");
      exception
         when Ada.IO_Exceptions.End_Error =>
            null;
      end;
      begin
         Read_32 (Wide'Access, Value_32);
         Assert (False, "Float64 data accepted as Float32");
      exception
         when Ada.IO_Exceptions.Data_Error =>
            null;
      end;
      Assert (Value_32 = Float32_Affine3'(Identity), "Float32 unchanged");
      Assert (Value_64 = Float64_Affine3'(Identity), "Float64 unchanged");
   end Precision_Mismatch;

   procedure Representation (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
   begin
      Single.Representation;
      Double.Representation;
   end Representation;

   procedure Round_Trips (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
   begin
      Single.Round_Trips;
      Double.Round_Trips;
   end Round_Trips;

   procedure Invalid_Last_Row (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
   begin
      Single.Invalid_Last_Row;
      Double.Invalid_Last_Row;
   end Invalid_Last_Row;

   procedure Non_Finite (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
   begin
      Single.Non_Finite;
      Double.Non_Finite;
   end Non_Finite;

   procedure Truncated (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
   begin
      Single.Truncated;
      Double.Truncated;
   end Truncated;

   procedure Malformed (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
   begin
      Single.Malformed;
      Double.Malformed;
   end Malformed;

   function Suite return AUnit.Test_Suites.Access_Test_Suite is
   begin
      Result.Add_Test
        (Caller.Create
           ("Affine stream representation", Representation'Access));
      Result.Add_Test
        (Caller.Create ("Affine stream round trips", Round_Trips'Access));
      Result.Add_Test
        (Caller.Create
           ("Affine stream invalid last row", Invalid_Last_Row'Access));
      Result.Add_Test
        (Caller.Create ("Affine stream non-finite", Non_Finite'Access));
      Result.Add_Test
        (Caller.Create ("Affine stream truncated", Truncated'Access));
      Result.Add_Test
        (Caller.Create ("Affine stream malformed", Malformed'Access));
      Result.Add_Test
        (Caller.Create
           ("Affine stream composite reads", Composite_Reads'Access));
      Result.Add_Test
        (Caller.Create
           ("Affine stream precision mismatch", Precision_Mismatch'Access));
      return Result'Access;
   end Suite;

end Affine_Stream_Tests;
