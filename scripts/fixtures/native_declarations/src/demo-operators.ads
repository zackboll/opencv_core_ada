--  Operator functions, including overloads that differ only in designator,
--  operand type or number of operands.
package Demo.Operators is

   --  A length.
   --  @field Value Magnitude.
   type Metre is record
      Value : Float := 0.0;
   end record;

   --  A duration.
   --  @field Value Magnitude.
   type Second is record
      Value : Float := 0.0;
   end record;

   --  Sum of two lengths.
   --  @param Left First operand.
   --  @param Right Second operand.
   --  @return The sum.
   function "+" (Left, Right : Metre) return Metre;

   --  Difference of two lengths.
   --  @param Left First operand.
   --  @param Right Second operand.
   --  @return The difference.
   function "-" (Left, Right : Metre) return Metre;

   --  Negated length.
   --  @param Right Operand.
   --  @return The negation.
   function "-" (Right : Metre) return Metre;

   --  Sum of two durations.
   --  @param Left First operand.
   --  @param Right Second operand.
   --  @return The sum.
   function "+" (Left, Right : Second) return Second;

   --  Scaled length. The last parameter starts its own line.
   --  @param Left Factor.
   --  @param Right Operand.
   --  @return The product.
   function "*"
     (Left  : Float;
      Right : Metre) return Metre;

   --  Equality of durations.
   --  @param Left First operand.
   --  @param Right Second operand.
   --  @return Whether both are equal.
   overriding
   function "=" (Left, Right : Second) return Boolean;

   --  Absolute length.
   --  @param Right Operand.
   --  @return The magnitude.
   function "abs" (Right : Metre) return Metre;

   --  Text form. The default is a string, not a declaration.
   --  @param Value Operand.
   --  @param Separator Text placed after the number.
   --  @return The image.
   function Image
     (Value     : Metre;
      Separator : String := "; package Fake is") return String;

   function "/" (Left : Metre; Right : Float) return Metre;

   --  Named form of the product, renamed in the specification.
   --  @param Left Factor.
   --  @param Right Operand.
   --  @return The product.
   function Scaled (Left : Float; Right : Metre) return Metre renames "*";

   --  Equality of lengths, with the indicator on the same line.
   --  @param Left First operand.
   --  @param Right Second operand.
   --  @return Whether both are equal.
   overriding function "=" (Left, Right : Metre) return Boolean;

end Demo.Operators;
