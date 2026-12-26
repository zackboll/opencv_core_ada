package body Demo.Operators is

   function "+" (Left, Right : Metre) return Metre
   is (Value => Left.Value + Right.Value);

   function "-" (Left, Right : Metre) return Metre
   is (Value => Left.Value - Right.Value);

   function "-" (Right : Metre) return Metre is
   begin
      return (Value => -Right.Value);
   end "-";

   function "+" (Left, Right : Second) return Second
   is (Value => Left.Value + Right.Value);

   function "*"
     (Left  : Float;
      Right : Metre) return Metre is
   begin
      return (Value => Left * Right.Value);
   end "*";

   overriding
   function "=" (Left, Right : Second) return Boolean
   is (Left.Value = Right.Value);

   function "abs" (Right : Metre) return Metre
   is (Value => abs Right.Value);

   function Image
     (Value     : Metre;
      Separator : String := "; package Fake is") return String
   is (Value.Value'Image & Separator);

   function "/" (Left : Metre; Right : Float) return Metre
   is (Value => Left.Value / Right);

   overriding function "=" (Left, Right : Metre) return Boolean
   is (Left.Value = Right.Value);

end Demo.Operators;
