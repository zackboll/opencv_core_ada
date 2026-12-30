with Ada.Command_Line;
with Ada.Exceptions;
with Ada.Text_IO;
with Interfaces.C;
with OpenCV;
with OpenCV.Core;         use OpenCV.Core;
with OpenCV.Core.Tensors; use OpenCV.Core.Tensors;

--  CORE-TENSOR-001-R1: error propagation and handle ownership of the tensor
--  operations when the native call, or any single shim allocation, fails.
--  See tensor_fault_wrap.c for the injection.

procedure Tensor_Fault_Controls is

   use type Interfaces.C.unsigned;
   use type Interfaces.Integer_64;

   subtype Count is Interfaces.C.unsigned;

   procedure Arm (Failing : Count; Reject : Interfaces.C.int)
   with Import, Convention => C, External_Name => "tensor_fault_arm";
   procedure Disarm
   with Import, Convention => C, External_Name => "tensor_fault_disarm";
   function Live_Handles return Interfaces.Integer_64
   with Import, Convention => C, External_Name => "tensor_fault_live_handles";
   function Copies return Count
   with Import, Convention => C, External_Name => "tensor_fault_copies";
   function Allocations return Count
   with Import, Convention => C, External_Name => "tensor_fault_allocations";

   type Operation is (Transpose, Flip, Expand);
   type Outcome is (Completed, Failed_As_OpenCV_Error, Failed_Otherwise);

   Maximum_Allocations : constant := 64;

   Checks   : Natural := 0;
   Failures : Natural := 0;

   Source : constant Mat := Create (3, 4, (UInt8, 1));

   --  Observation of the latest armed call.
   Result  : Outcome;
   Message : String (1 .. 1024);
   Last    : Natural := 0;

   procedure Check (Condition : Boolean; Text : String) is
   begin
      Checks := Checks + 1;
      if not Condition then
         Failures := Failures + 1;
         Ada.Text_IO.Put_Line ("FAIL " & Text);
      end if;
   end Check;

   function Available (Item : Operation) return Boolean
   is (Is_Available
         (case Item is
            when Transpose => Transposition,
            when Flip      => Axis_Reversal,
            when Expand    => Broadcasting));

   --  The text each operation puts before a native diagnostic.
   function Prefix (Item : Operation) return String
   is (case Item is
         when Transpose => "Transpose_ND failed: ",
         when Flip      => "Flip_ND failed: ",
         when Expand    => "Broadcast failed: ");

   procedure Call (Item : Operation; Swap : Axis_Permutation) is
      Image : constant Mat :=
        (case Item is
           when Transpose => Transpose_ND (Source, Swap),
           when Flip      => Flip_ND (Source, 1),
           when Expand    => Broadcast (Source, Source.Shape));
   begin
      if Image.Total /= Source.Total then
         raise Program_Error with "wrong element count";
      end if;
   end Call;

   --  Runs one armed call. Every handle it took must have been given back.
   procedure Observe
     (Item : Operation; Failing : Count; Reject : Boolean; Name : String)
   is
      Before : constant Interfaces.Integer_64 := Live_Handles;
      Swap   : Axis_Permutation (1 .. 2) := (others => 1);

      procedure Keep (Occurrence : Ada.Exceptions.Exception_Occurrence) is
         Text : constant String :=
           Ada.Exceptions.Exception_Name (Occurrence)
           & ": "
           & Ada.Exceptions.Exception_Message (Occurrence);
      begin
         Last := Natural'Min (Text'Length, Message'Length);
         Message (1 .. Last) := Text (Text'First .. Text'First + Last - 1);
      end Keep;
   begin
      Swap (1) := 2;
      Last := 0;
      Arm (Failing, (if Reject then 1 else 0));
      begin
         Call (Item, Swap);
         Result := Completed;
      exception
         when Occurrence : OpenCV.OpenCV_Error =>
            Result := Failed_As_OpenCV_Error;
            Keep (Occurrence);
         when Occurrence : others =>
            Result := Failed_Otherwise;
            Keep (Occurrence);
      end;
      Disarm;
      Check
        (Live_Handles = Before,
         Name
         & " leaked handles:"
         & Interfaces.Integer_64'Image (Live_Handles - Before));
   end Observe;

   --  True when the native diagnostic follows the operation prefix.
   function Has_Diagnostic (Item : Operation) return Boolean is
      Marker : constant String := Prefix (Item);
   begin
      for First in 1 .. Last - Marker'Length loop
         if Message (First .. First + Marker'Length - 1) = Marker then
            return True;
         end if;
      end loop;
      return False;
   end Has_Diagnostic;

   procedure Exercise (Item : Operation) is
      Name   : constant String := Item'Image;
      Needed : Count;
   begin
      --  The first call may include one-time native initialization, such as
      --  the IPP setup of OpenCV 5. Only a count that repeats can be injected.
      Observe (Item, 0, False, Name & " first");
      Check (Result = Completed, Name & " completes at first");
      Observe (Item, 0, False, Name);
      Check (Result = Completed, Name & " completes uninjected");
      Needed := Allocations;
      Observe (Item, 0, False, Name & " repeated");
      Check
        (Result = Completed and then Allocations = Needed,
         Name & " allocation count is not stable:" & Allocations'Image);
      Ada.Text_IO.Put_Line
        (Name
         & ":"
         & Needed'Image
         & " shim allocations,"
         & Copies'Image
         & " handle copies");
      Check (Needed in 1 .. Maximum_Allocations, Name & " allocation count");

      --  A rejection by OpenCV keeps its class and its diagnostic.
      Observe (Item, 0, True, Name & " rejected");
      Check
        (Result = Failed_As_OpenCV_Error,
         Name & " rejection class: " & Message (1 .. Last));
      Check
        (Has_Diagnostic (Item),
         Name & " diagnostic lost: " & Message (1 .. Last));

      --  Each single allocation fails once.
      for Failing in 1 .. Count'Min (Needed, Maximum_Allocations) loop
         declare
            Step : constant String := Name & " allocation" & Failing'Image;
         begin
            Observe (Item, Failing, False, Step);
            Check (Allocations >= Failing, Step & " was never reached");
            Check
              (Result = Failed_As_OpenCV_Error,
               Step & " " & Result'Image & ": " & Message (1 .. Last));
         end;
      end loop;

      Observe (Item, 0, False, Name & " afterwards");
      Check (Result = Completed, Name & " completes afterwards");
   end Exercise;

begin
   for Item in Operation loop
      if Available (Item) then
         Exercise (Item);
      else
         Ada.Text_IO.Put_Line (Item'Image & " unavailable; not injected");
         Observe (Item, 0, False, Item'Image & " unavailable");
         Check
           (Result = Failed_As_OpenCV_Error,
            Item'Image & " unavailable class: " & Message (1 .. Last));
      end if;
   end loop;

   Ada.Text_IO.Put_Line
     ("tensor fault controls:"
      & Checks'Image
      & " checks,"
      & Failures'Image
      & " failures");
   if Failures /= 0 then
      Ada.Command_Line.Set_Exit_Status (Ada.Command_Line.Failure);
   end if;
end Tensor_Fault_Controls;

