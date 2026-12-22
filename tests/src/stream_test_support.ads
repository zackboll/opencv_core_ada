with Ada.Streams;

--  A bounded in-memory stream whose contents tests can truncate and patch.

package Stream_Test_Support is

   Capacity : constant := 1_024;

   type Memory_Stream is new Ada.Streams.Root_Stream_Type with record
      Data     : Ada.Streams.Stream_Element_Array (1 .. Capacity) :=
        (others => 0);
      Length   : Ada.Streams.Stream_Element_Count := 0;
      Position : Ada.Streams.Stream_Element_Count := 0;
   end record;

   overriding
   procedure Read
     (Stream : in out Memory_Stream;
      Item   : out Ada.Streams.Stream_Element_Array;
      Last   : out Ada.Streams.Stream_Element_Offset);

   overriding
   procedure Write
     (Stream : in out Memory_Stream; Item : Ada.Streams.Stream_Element_Array);

end Stream_Test_Support;
