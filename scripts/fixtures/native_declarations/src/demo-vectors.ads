--  Fixed-length vectors.
generic
   --  Element type.
   type Element_Type is private;
   --  Number of elements.
   Length : Positive;
package Demo.Vectors is

   pragma Pure;

   --  Component position.
   subtype Component_Index is Natural range 0 .. Length - 1;

   --  One vector.
   type Vector is array (Component_Index) of Element_Type;

end Demo.Vectors;
