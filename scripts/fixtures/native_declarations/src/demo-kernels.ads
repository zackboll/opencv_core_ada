with Demo.Vectors;

--  Generic unit with formal packages and nested generic packages.
--
--  package Example is new Demo.Kernels (Float, Lengths, Boxed);
generic
   --  Scalar type.
   type Real is digits <>;
   --  Three-component vectors.
   with package Lengths is new
     Demo.Vectors
       (Element_Type => Real,
        Length       => 3);
   with package Boxed is new Demo.Vectors (<>);
   --  Product used by Scale.
   with function "*" (Left, Right : Real) return Real is <>;
   --  Optional observer.
   with procedure Report (Value : Real) is null;
   --  Accepted deviation.
   Tolerance : Real := 0.0;
package Demo.Kernels is

   --  One value.
   --  @field Value Stored number.
   type Item is record
      Value : Real := 0.0;
   end record;

   --  Sum.
   --  @param Left First operand.
   --  @param Right Second operand.
   --  @return The sum.
   function "+" (Left, Right : Item) return Item;

   --  Outer operation. Nested packages declare the same profile.
   --  @param Value Operand.
   --  @return The result.
   function Scale (Value : Item) return Item;

   --  Uses both formal packages.
   --  @param Value A vector.
   --  @param Other Another vector.
   --  @return The first component.
   function First
     (Value : Lengths.Vector; Other : Boxed.Vector) return Real;

   --  First nested generic package.
   generic
      --  Vectors of one quantity.
      with package Quantity is new
        Demo.Vectors (Element_Type => Real, Length => 3);
   package Turns is

      --  Nested operation with the profile of the outer one.
      --  @param Value Operand.
      --  @return The result.
      function Scale (Value : Item) return Item;

      --  Scaled vector.
      --  @param Left Factor.
      --  @param Right Operand.
      --  @return The product.
      function "*"
        (Left  : Item;
         Right : Quantity.Vector) return Quantity.Vector;

   private

      Hidden : constant Integer := 1;

   end Turns;

   --  Second nested generic package; a formal repeats the name Quantity.
   generic
      --  Angle type.
      type Angle is digits <>;
      with package Quantity is new Demo.Vectors (Angle, 3);
      --  Unit angle.
      One : Angle;
   package Angles is

      --  A turn.
      --  @field Value Amount.
      type Rotation is record
         Value : Angle;
      end record;

      --  Same profile again.
      --  @param Value Operand.
      --  @return The result.
      function Scale (Value : Item) return Item;

      --  Rotation about a vector.
      --  @param Value A vector.
      --  @return The turn.
      function Turn (Value : Quantity.Vector) return Rotation;

   end Angles;

   --  Declared after the private part of a nested package.
   --  @param Value Operand.
   --  @return The number.
   function Last (Value : Item) return Real;

private

   Secret : constant Integer := 2;

end Demo.Kernels;
