package body Demo.Groups is

   function Is_On (Value : Inner.Flag) return Boolean
   is (Inner."=" (Value, Inner.On));

end Demo.Groups;
