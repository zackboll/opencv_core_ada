with Ada.Exceptions;
with AUnit.Assertions;
with AUnit.Test_Caller;
with Mat_Test_Support;
with Module_Bridge_Probe;
with OpenCV;
with OpenCV.Core;
with OpenCV.Core.Tensors;
with OpenCV.Core.UInt8_Access;
with Tensor_Checks;

package body Tensor_Tests is

   use AUnit.Assertions;
   use Mat_Test_Support;
   use OpenCV.Core;
   use OpenCV.Core.Tensors;
   use Tensor_Checks;
   use type OpenCV.UInt8_Value;

   type Capability_List is array (Positive range <>) of Capability;

   Box : constant Dimension_Array := (2, 3, 4);

   procedure Reject_Transpose
     (Source : Mat; Permutation : Axis_Permutation; Message : String)
   is
      procedure Attempt is
         Ignored : constant Mat := Transpose_ND (Source, Permutation);
      begin
         null;
      end Attempt;
   begin
      Assert_Raises_OpenCV_Error (Attempt'Access, Message);
   end Reject_Transpose;

   procedure Reject_Flip (Source : Mat; Axis : Axis_Number; Message : String)
   is
      procedure Attempt is
         Ignored : constant Mat := Flip_ND (Source, Axis);
      begin
         null;
      end Attempt;
   begin
      Assert_Raises_OpenCV_Error (Attempt'Access, Message);
   end Reject_Flip;

   procedure Reject_Broadcast
     (Source : Mat; Target : Dimension_Array; Message : String)
   is
      procedure Attempt is
         Ignored : constant Mat := Broadcast (Source, Target);
      begin
         null;
      end Attempt;
   begin
      Assert_Raises_OpenCV_Error (Attempt'Access, Message);
   end Reject_Broadcast;

   --  Reports whether Feature is available. When it is not, first checks that
   --  a valid call of its operation raises OpenCV_Error.
   function Usable (Feature : Capability) return Boolean is
      Source : constant Mat := Numbered (Box);
   begin
      if Is_Available (Feature) then
         return True;
      end if;

      case Feature is
         when Transposition         =>
            Reject_Transpose (Source, (1, 2, 3), "unavailable Transpose_ND");

         when General_Transposition =>
            Reject_Transpose
              (Numbered (Box, (UInt8, 2)), (3, 1, 2), "multi-channel Mat");
            Reject_Transpose
              (Numbered (Box, Strided => True), (3, 1, 2), "strided Mat");

         when Axis_Reversal         =>
            Reject_Flip (Source, 1, "unavailable Flip_ND");

         when Broadcasting          =>
            Reject_Broadcast (Source, Box, "unavailable Broadcast");
      end case;
      return False;
   end Usable;

   procedure Unavailable_Features_Raise (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
      Previous : Boolean := True;
      Current  : Boolean;
   begin
      --  Release order of the native features: 4.6, 4.7, 4.9, 5.1.
      for Feature of
        Capability_List'
          (Transposition, Axis_Reversal, Broadcasting, General_Transposition)
      loop
         Current := Usable (Feature);
         Assert (Previous or else not Current, "native release order");
         Previous := Current;
      end loop;
   end Unavailable_Features_Raise;

   procedure Transpose_All_Permutations (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
   begin
      if Usable (Transposition) then
         for Depth in Depth_Type loop
            Check_Transpose (Box, (1, 2, 3), (Depth, 1));
            Check_Transpose (Box, (1, 3, 2), (Depth, 1));
            Check_Transpose (Box, (2, 1, 3), (Depth, 1));
            Check_Transpose (Box, (2, 3, 1), (Depth, 1));
            Check_Transpose (Box, (3, 1, 2), (Depth, 1));
            Check_Transpose (Box, (3, 2, 1), (Depth, 1));
         end loop;
      end if;
   end Transpose_All_Permutations;

   procedure Transpose_Ranks (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
      --  Index bounds of array parameters must not matter.
      Order : constant Axis_Permutation (5 .. 7) := (3, 1, 2);
      Shape : constant Dimension_Array (8 .. 10) := (2, 3, 4);
   begin
      if Usable (Transposition) then
         Check_Transpose ((3, 5), (2, 1));
         Check_Transpose ((1, 3, 1, 2), (3, 2, 4, 1));
         Check_Transpose ((2, 1, 3, 2, 4), (5, 3, 1, 4, 2), (Float64, 1));
         Check_Transpose
           ((2, 1, 2, 1, 2, 1, 2, 1, 2, 3), (10, 9, 8, 7, 6, 5, 4, 3, 2, 1));
         Check_Transpose (Shape, Order);
         Assert_Equal
           (Transpose_ND (Numbered ((3, 5)), (2, 1)),
            Numbered ((3, 5)).Transpose,
            "2-D agreement with Transpose");
      end if;
   end Transpose_Ranks;

   procedure Transpose_Layouts (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
   begin
      if Usable (General_Transposition) then
         for Channels in Channel_Count range 1 .. 5 loop
            Check_Transpose (Box, (3, 1, 2), (Int16, Channels));
            Check_Transpose (Box, (3, 1, 2), (Float32, Channels), True);
         end loop;
      end if;
      if Usable (Transposition) then
         Assert_Equal
           (Transpose_ND (Numbered (Box, Strided => True).Clone, (3, 1, 2)),
            Transpose_ND (Numbered (Box), (3, 1, 2)),
            "cloned view");
      end if;
   end Transpose_Layouts;

   procedure Transpose_Rejects_Invalid (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
      Source : constant Mat := Numbered (Box);
      Empty  : Mat;
      None   : constant Axis_Permutation (1 .. 0) := (others => 1);
   begin
      Reject_Transpose (Source, (1, 2), "short permutation");
      Reject_Transpose (Source, (1, 2, 3, 4), "long permutation");
      Reject_Transpose (Source, None, "empty permutation");
      Reject_Transpose (Source, (1, 2, 2), "repeated axis");
      Reject_Transpose (Source, (1, 2, 4), "axis out of range");
      Reject_Transpose (Source, (32, 1, 2), "largest axis number");
      Reject_Transpose (Empty, None, "empty Mat");
      Reject_Transpose (Empty, (1, 2), "empty Mat with axes");
   end Transpose_Rejects_Invalid;

   procedure Flip_Every_Axis (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
   begin
      if Usable (Axis_Reversal) then
         for Axis in Axis_Number range 1 .. 3 loop
            for Depth in Depth_Type loop
               Check_Flip (Box, Axis, (Depth, 1));
            end loop;
            for Channels in Channel_Count range 2 .. 5 loop
               Check_Flip (Box, Axis, (Int16, Channels));
            end loop;
            Check_Flip (Box, Axis, (Float32, 1), Strided => True);
            Check_Flip (Box, Axis, (Float32, 3), Strided => True);
            Check_Flip ((1, 1, 3), Axis);
         end loop;
         for Axis in Axis_Number range 1 .. 5 loop
            Check_Flip ((2, 1, 3, 2, 5), Axis, (Float64, 1));
         end loop;
      end if;
   end Flip_Every_Axis;

   procedure Flip_Composition (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
      Source : constant Mat := Numbered (Box, (Int16, 3));
      Plane  : constant Mat := Numbered ((3, 5));
   begin
      if Usable (Axis_Reversal) then
         for Axis in Axis_Number range 1 .. 3 loop
            Assert_Equal
              (Flip_ND (Flip_ND (Source, Axis), Axis), Source, "flip twice");
         end loop;
         Assert_Equal
           (Flip_ND (Flip_ND (Source, 1), 3),
            Flip_ND (Flip_ND (Source, 3), 1),
            "flips of different axes commute");
         Assert_Equal (Flip_ND (Plane, 1), Plane.Flip (Vertical), "2-D rows");
         Assert_Equal
           (Flip_ND (Plane, 2), Plane.Flip (Horizontal), "2-D columns");
      end if;
   end Flip_Composition;

   procedure Flip_Rejects_Invalid (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
      Empty : Mat;
   begin
      Reject_Flip (Numbered (Box), 4, "axis above rank");
      Reject_Flip (Numbered (Box), Axis_Number'Last, "largest axis number");
      Reject_Flip (Empty, 1, "empty Mat");
      Reject_Flip (Create (0, 3, (UInt8, 1)), 1, "Mat without rows");
   end Flip_Rejects_Invalid;

   procedure Broadcast_Shapes (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
   begin
      if Usable (Broadcasting) then
         for Depth in Depth_Type loop
            Check_Broadcast ((2, 1, 4), Box, (Depth, 1));
            Check_Broadcast ((1, 1), Box, (Depth, 1));
         end loop;
         --  Every choice of singleton axes, from identity to one element.
         Check_Broadcast (Box, Box);
         Check_Broadcast ((1, 3, 4), Box);
         Check_Broadcast ((2, 3, 1), Box);
         Check_Broadcast ((1, 1, 4), Box);
         Check_Broadcast ((1, 3, 1), Box);
         Check_Broadcast ((2, 1, 1), Box);
         Check_Broadcast ((1, 1, 1), Box);
         --  Added leading axes.
         Check_Broadcast ((3, 4), Box);
         Check_Broadcast ((3, 1), Box);
         Check_Broadcast ((3, 4), (1, 1, 3, 4));
         Check_Broadcast ((2, 1, 3, 1, 2), (2, 4, 3, 2, 2), (Float64, 1));
      end if;
   end Broadcast_Shapes;

   --  OpenCV 4.x asserts when an expansion ends with extent 1; 5.x accepts.
   procedure Broadcast_Trailing_Singleton (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
      Major_4 : constant Boolean :=
        Native_Version_String
          (Native_Version_String'First .. Native_Version_String'First + 1)
        = "4.";
   begin
      if Usable (Broadcasting) then
         Check_Broadcast ((3, 1), (3, 1));
         if Major_4 then
            Reject_Broadcast (Numbered ((1, 1)), (3, 1), "trailing singleton");
         else
            Check_Broadcast ((1, 1), (3, 1));
            Check_Broadcast ((1, 3, 1), (2, 3, 1));
         end if;
      end if;
   end Broadcast_Trailing_Singleton;

   procedure Broadcast_Rejects_Invalid (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
      Source : constant Mat := Numbered (Box);
      One    : constant Mat := Numbered ((1, 1));
      Empty  : Mat;
      None   : constant Dimension_Array (1 .. 0) := (others => 1);
      Deep   : constant Dimension_Array (1 .. 33) := (others => 1);
      Last   : constant OpenCV.Size_Coordinate := OpenCV.Size_Coordinate'Last;
   begin
      Reject_Broadcast (Source, (2, 3, 5), "different extent");
      Reject_Broadcast (Source, (1, 3, 4), "smaller extent");
      Reject_Broadcast (Source, (3, 4), "fewer dimensions");
      Reject_Broadcast (Source, (2, 3, 4, 1), "aligned at the last axis");
      Reject_Broadcast (One, None, "no dimensions");
      Reject_Broadcast (One, (1 => 3), "one dimension");
      Reject_Broadcast (One, Deep, "33 dimensions");
      Reject_Broadcast (One, (0, 3), "zero extent");
      Reject_Broadcast (One, (Last, 2), "element count above 2**31 - 1");
      Reject_Broadcast (One, (Last, Last, Last), "element count overflow");
      Reject_Broadcast (Empty, (2, 3), "empty Mat");
      Reject_Broadcast (Numbered ((1, 1), (UInt8, 3)), (2, 3), "channels");
      Reject_Broadcast
        (Numbered ((2, 1, 4), Strided => True), Box, "strided Mat");
   end Broadcast_Rejects_Invalid;

   --  Ranks 10, 11 and 32, with two elements on the first axis and three on
   --  the last. OpenCV 5 stores at most 10 dimensions.
   procedure High_Ranks (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);

      function Long_Shape (Rank : Positive) return Dimension_Array is
         Result : Dimension_Array (1 .. Rank) := (others => 1);
      begin
         Result (1) := 2;
         Result (Rank) := 3;
         return Result;
      end Long_Shape;

      procedure Check (Rank : Positive) is
         Order : Axis_Permutation (1 .. Rank) := (others => 1);
      begin
         for Axis in Order'Range loop
            Order (Axis) := Axis_Number (Rank + 1 - Axis);
         end loop;
         if Usable (Transposition) then
            Check_Transpose (Long_Shape (Rank), Order);
         end if;
         if Usable (Axis_Reversal) then
            Check_Flip (Long_Shape (Rank), 1);
            Check_Flip (Long_Shape (Rank), Axis_Number (Rank));
         end if;
         if Usable (Broadcasting) then
            Check_Broadcast ((1, 3), Long_Shape (Rank));
         end if;
      end Check;
   begin
      Check (10);
      if Module_Bridge_Probe.OpenCV_Major_Version < 5 then
         Check (11);
         Check (32);
      else
         Reject_Broadcast
           (Numbered ((1, 3)), Long_Shape (11), "rank 11 on OpenCV 5");
         Reject_Broadcast
           (Numbered ((1, 3)), Long_Shape (32), "rank 32 on OpenCV 5");
      end if;
   end High_Ranks;

   --  A failure below the Ada checks must keep its diagnostic. These targets
   --  pass every Ada check and are refused by the shim or by OpenCV.
   procedure Failures_Keep_Diagnostic (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);
      Prefix : constant String := "Broadcast failed: ";
      Last   : constant OpenCV.Size_Coordinate := OpenCV.Size_Coordinate'Last;

      procedure Check (Target : Dimension_Array; Name : String) is
      begin
         declare
            Ignored : constant Mat := Broadcast (Numbered ((1, 1)), Target);
         begin
            Assert (False, Name & ": no exception");
         end;
      exception
         when Occurrence : OpenCV.OpenCV_Error =>
            declare
               Message : constant String :=
                 Ada.Exceptions.Exception_Message (Occurrence);
            begin
               Assert
                 (Message'Length > Prefix'Length
                  and then Message
                             (Message'First
                              .. Message'First + Prefix'Length - 1)
                           = Prefix,
                  Name & ": diagnostic lost in '" & Message & "'");
            end;
      end Check;
   begin
      if Usable (Broadcasting) then
         Check ((Last, 2), "element count");
         if Module_Bridge_Probe.OpenCV_Major_Version < 5 then
            Check ((3, 1), "native trailing singleton");
         end if;
      end if;
   end Failures_Keep_Diagnostic;

   procedure Results_Own_Their_Storage (Test : in out Mat_Test_Fixture) is
      pragma Unreferenced (Test);

      --  Writes to Result and to Source must not reach the other Mat.
      procedure Check (Source, Result : in out Mat; Name : String) is
         First : constant Index_Array := (0, 0, 0);
      begin
         UInt8_Access.Set (Result, First, 200);
         Assert (UInt8_Access.Get (Source, First) = 1, Name & ": source");
         Source.Set_To (OpenCV.Make_Scalar (0.0));
         Assert (UInt8_Access.Get (Result, First) = 200, Name & ": result");
      end Check;

      Source : Mat := Numbered (Box);
      Result : Mat;
   begin
      --  Identity requests are the cases that could plausibly share storage.
      if Usable (Transposition) then
         Result := Transpose_ND (Source, (1, 2, 3));
         Check (Source, Result, "Transpose_ND");
      end if;
      if Usable (Axis_Reversal) then
         Source := Numbered ((1, 3, 4));
         Result := Flip_ND (Source, 1);
         Check (Source, Result, "Flip_ND");
      end if;
      if Usable (Broadcasting) then
         Source := Numbered (Box);
         Result := Broadcast (Source, Box);
         Check (Source, Result, "Broadcast");
      end if;
   end Results_Own_Their_Storage;

   package Caller is new AUnit.Test_Caller (Mat_Test_Fixture);

   Result : aliased AUnit.Test_Suites.Test_Suite;

   function Suite return AUnit.Test_Suites.Access_Test_Suite is
   begin
      Result.Add_Test
        (Caller.Create
           ("Tensor unavailable features raise",
            Unavailable_Features_Raise'Access));
      Result.Add_Test
        (Caller.Create
           ("Tensor Transpose_ND all rank-3 permutations and depths",
            Transpose_All_Permutations'Access));
      Result.Add_Test
        (Caller.Create
           ("Tensor Transpose_ND ranks 2 to 10", Transpose_Ranks'Access));
      Result.Add_Test
        (Caller.Create
           ("Tensor Transpose_ND channels and strided views",
            Transpose_Layouts'Access));
      Result.Add_Test
        (Caller.Create
           ("Tensor Transpose_ND rejects invalid input",
            Transpose_Rejects_Invalid'Access));
      Result.Add_Test
        (Caller.Create
           ("Tensor Flip_ND every axis, depth and layout",
            Flip_Every_Axis'Access));
      Result.Add_Test
        (Caller.Create
           ("Tensor Flip_ND composition", Flip_Composition'Access));
      Result.Add_Test
        (Caller.Create
           ("Tensor Flip_ND rejects invalid input",
            Flip_Rejects_Invalid'Access));
      Result.Add_Test
        (Caller.Create
           ("Tensor Broadcast shapes and depths", Broadcast_Shapes'Access));
      Result.Add_Test
        (Caller.Create
           ("Tensor Broadcast trailing singleton target",
            Broadcast_Trailing_Singleton'Access));
      Result.Add_Test
        (Caller.Create
           ("Tensor Broadcast rejects invalid input",
            Broadcast_Rejects_Invalid'Access));
      Result.Add_Test
        (Caller.Create
           ("Tensor results own their storage",
            Results_Own_Their_Storage'Access));
      Result.Add_Test
        (Caller.Create ("Tensor ranks 10, 11 and 32", High_Ranks'Access));
      Result.Add_Test
        (Caller.Create
           ("Tensor failures keep the native diagnostic",
            Failures_Keep_Diagnostic'Access));
      return Result'Access;
   end Suite;

end Tensor_Tests;
