with Demo.Vectors;

--  Nested packages that are not generic.
package Demo.Groups is

   --  Ordinary nested package.
   package Inner is

      --  A flag.
      type Flag is (Off, On);

   end Inner;

   --  Nested instance.
   package Triples is new
     Demo.Vectors (Element_Type => Float, Length => 3);

   --  Follows both nested packages.
   --  @param Value A flag.
   --  @return Whether it is set.
   function Is_On (Value : Inner.Flag) return Boolean;

end Demo.Groups;
