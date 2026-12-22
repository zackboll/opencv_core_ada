package body Stream_Test_Support is

   use type Ada.Streams.Stream_Element_Offset;

   overriding
   procedure Read
     (Stream : in out Memory_Stream;
      Item   : out Ada.Streams.Stream_Element_Array;
      Last   : out Ada.Streams.Stream_Element_Offset)
   is
      Count : constant Ada.Streams.Stream_Element_Count :=
        Ada.Streams.Stream_Element_Count'Min
          (Item'Length, Stream.Length - Stream.Position);
   begin
      Item := (others => 0);
      Item (Item'First .. Item'First + Count - 1) :=
        Stream.Data (Stream.Position + 1 .. Stream.Position + Count);
      Stream.Position := Stream.Position + Count;
      Last := Item'First + Count - 1;
   end Read;

   overriding
   procedure Write
     (Stream : in out Memory_Stream; Item : Ada.Streams.Stream_Element_Array)
   is
   begin
      Stream.Data (Stream.Length + 1 .. Stream.Length + Item'Length) := Item;
      Stream.Length := Stream.Length + Item'Length;
   end Write;

end Stream_Test_Support;
