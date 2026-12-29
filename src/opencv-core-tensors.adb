with OpenCV.Internal.C_API;

package body OpenCV.Core.Tensors is

   package C renames OpenCV.Internal.C_API;

   use type C.C_Int32;
   use type C.C_UInt8;
   use type C.Status;

   procedure Require (Condition : Boolean; Message : String) is
   begin
      if not Condition then
         raise OpenCV_Error with Message;
      end if;
   end Require;

   --  Takes ownership of Handle after a successful native call.
   function To_Mat
     (Status : C.Status; Handle : C.Mat_Handle; Operation : String) return Mat
   is
      Result : Mat;
   begin
      if Status /= C.Success then
         raise OpenCV_Error
           with Operation & " failed: " & C.Last_Error_Message;
      end if;

      C.Mat_Destroy (Result.Handle);
      Result.Handle := Handle;
      return Result;
   end To_Mat;

   function Is_Available (Feature : Capability) return Boolean
   is (C.Tensor_Available
         (case Feature is
            when Transposition         => C.Tensor_Transpose,
            when General_Transposition => C.Tensor_Transpose_Any_Layout,
            when Axis_Reversal         => C.Tensor_Flip,
            when Broadcasting          => C.Tensor_Broadcast)
       /= 0);

   function Transpose_ND
     (Self : Mat; Permutation : Axis_Permutation) return Mat
   is
      Rank   : constant Natural := Self.Dimension_Count;
      Handle : aliased C.Mat_Handle := C.Null_Mat_Handle;
      Status : C.Status;
   begin
      Require
        (Is_Available (Transposition),
         "Transpose_ND requires OpenCV 4.6 or newer");
      Require
        (not Self.Is_Empty and then Rank > 0,
         "Transpose_ND requires a nonempty Mat");
      Require
        (Is_Available (General_Transposition)
         or else (Self.Channels = 1 and then Self.Is_Continuous),
         "Transpose_ND requires a continuous single-channel Mat before"
         & " OpenCV 5.1");
      Require
        (Permutation'Length = Rank,
         "Transpose_ND requires one permutation entry per Mat axis");

      declare
         Seen     : array (1 .. Rank) of Boolean := (others => False);
         Order    : C.C_Int32_Array (0 .. Rank - 1);
         Position : Natural := 0;
      begin
         for Axis of Permutation loop
            Require
              (Natural (Axis) <= Rank,
               "Transpose_ND axis is outside the Mat dimension range");
            Require
              (not Seen (Positive (Axis)), "Transpose_ND axis is repeated");
            Seen (Positive (Axis)) := True;
            Order (Position) := C.C_Int32 (Axis) - 1;
            Position := Position + 1;
         end loop;

         Status :=
           C.Mat_Transpose_ND
             (Source          => Self.Handle,
              Dimension_Count => C.C_Int32 (Rank),
              Order           => Order (Order'First)'Access,
              Result          => Handle'Access);
      end;

      return To_Mat (Status, Handle, "Transpose_ND");
   end Transpose_ND;

   function Flip_ND (Self : Mat; Axis : Axis_Number) return Mat is
      Handle : aliased C.Mat_Handle := C.Null_Mat_Handle;
      Status : C.Status;
   begin
      Require
        (Is_Available (Axis_Reversal), "Flip_ND requires OpenCV 4.7 or newer");
      Require (not Self.Is_Empty, "Flip_ND requires a nonempty Mat");
      Require
        (Natural (Axis) <= Self.Dimension_Count,
         "Flip_ND axis is outside the Mat dimension range");

      Status :=
        C.Mat_Flip_ND
          (Source => Self.Handle,
           Axis   => C.C_Int32 (Axis) - 1,
           Result => Handle'Access);
      return To_Mat (Status, Handle, "Flip_ND");
   end Flip_ND;

   function Broadcast (Self : Mat; Target : Dimension_Array) return Mat is
      Handle : aliased C.Mat_Handle := C.Null_Mat_Handle;
      Status : C.Status;
   begin
      Require
        (Is_Available (Broadcasting),
         "Broadcast requires OpenCV 4.9 or newer");
      Require (not Self.Is_Empty, "Broadcast requires a nonempty Mat");
      Require
        (Self.Channels = 1 and then Self.Is_Continuous,
         "Broadcast requires a continuous single-channel Mat");
      Require
        (Target'Length in 2 .. Maximum_Rank,
         "Broadcast requires a target of 2 to 32 dimensions");

      declare
         Source   : constant Dimension_Array := Self.Shape;
         Added    : constant Integer := Target'Length - Source'Length;
         Sizes    : C.C_Int32_Array (0 .. Target'Length - 1);
         Position : Natural := 0;
      begin
         Require
           (Added >= 0, "Broadcast target has fewer dimensions than the Mat");

         for Extent_Value of Target loop
            Require (Extent_Value > 0, "Broadcast extents must be positive");
            if Position >= Added then
               declare
                  Original : constant Size_Coordinate :=
                    Source (Source'First + (Position - Added));
               begin
                  Require
                    (Original = 1 or else Original = Extent_Value,
                     "Broadcast target is incompatible with the Mat shape");
               end;
            end if;
            Sizes (Position) := C.C_Int32 (Extent_Value);
            Position := Position + 1;
         end loop;

         Status :=
           C.Mat_Broadcast
             (Source          => Self.Handle,
              Dimension_Count => C.C_Int32 (Target'Length),
              Sizes           => Sizes (Sizes'First)'Access,
              Result          => Handle'Access);
      end;

      return To_Mat (Status, Handle, "Broadcast");
   end Broadcast;

end OpenCV.Core.Tensors;
