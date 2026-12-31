--  Checked access to one dense Mat element, without numerical conversion.
--  Prefer the predefined instances. Scalar operations require one channel;
--  arrays represent complete interleaved elements in native channel order.
--  Coordinates are zero-based. Wrong types, ranks, lengths, invalid Bool
--  bytes and out-of-bounds positions raise OpenCV_Error. Writes are visible
--  through shallow aliases. No reference to native storage escapes.
--  @formal Value_Type Discrete channel domain, including Boolean for Bool.
--  @formal Required_Depth Native storage corresponding to Value_Type.

generic
   --  Values correspond by position, not by Ada object representation.
   type Value_Type is (<>);
   --  Extended depth whose entire domain is represented by Value_Type.
   Required_Depth : Depth_Type;
package OpenCV.Core.Channel_Access is

   --  One element. Get returns bounds 0 .. Image.Channels - 1. Set accepts
   --  any lower bound and requires exactly Image.Channels components.
   type Channel_Array is array (Natural range <>) of Value_Type;

   --  Reads one scalar.
   --  @param Image Single-channel 2-D Mat.
   --  @param Row Row index.
   --  @param Column Column index.
   --  @return Exact stored value.
   function Get (Image : Mat; Row, Column : Integer) return Value_Type;

   --  Reads all channels.
   --  @param Image Two-dimensional Mat.
   --  @param Row Row index.
   --  @param Column Column index.
   --  @return Independent channel values.
   function Get (Image : Mat; Row, Column : Integer) return Channel_Array;

   --  Writes one scalar.
   --  @param Image Single-channel 2-D Mat.
   --  @param Row Row index.
   --  @param Column Column index.
   --  @param Value Exact value to store.
   procedure Set
     (Image : in out Mat; Row, Column : Integer; Value : Value_Type);

   --  Writes all channels.
   --  @param Image Two-dimensional Mat.
   --  @param Row Row index.
   --  @param Column Column index.
   --  @param Value One value per channel.
   procedure Set
     (Image : in out Mat; Row, Column : Integer; Value : Channel_Array);

   --  Reads one scalar by dimension.
   --  @param Image Single-channel Mat.
   --  @param Indices One index per dimension, in iteration order.
   --  @return Exact stored value.
   function Get (Image : Mat; Indices : Index_Array) return Value_Type;

   --  Reads all channels by dimension.
   --  @param Image Dense Mat.
   --  @param Indices One index per dimension, in iteration order.
   --  @return Independent channel values.
   function Get (Image : Mat; Indices : Index_Array) return Channel_Array;

   --  Writes one scalar by dimension.
   --  @param Image Single-channel Mat.
   --  @param Indices One index per dimension, in iteration order.
   --  @param Value Exact value to store.
   procedure Set
     (Image : in out Mat; Indices : Index_Array; Value : Value_Type);

   --  Writes all channels by dimension.
   --  @param Image Dense Mat.
   --  @param Indices One index per dimension, in iteration order.
   --  @param Value One value per channel.
   procedure Set
     (Image : in out Mat; Indices : Index_Array; Value : Channel_Array);
end OpenCV.Core.Channel_Access;
