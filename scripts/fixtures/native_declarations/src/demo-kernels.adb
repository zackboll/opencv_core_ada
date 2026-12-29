package body Demo.Kernels is

   function "+" (Left, Right : Item) return Item
   is (Value => Left.Value + Right.Value);

   function Scale (Value : Item) return Item is
      Result : constant Item := (Value => Value.Value * Value.Value);
   begin
      if Result.Value > Tolerance then
         Report (Result.Value);
      end if;
      return Result;
   end Scale;

   function First
     (Value : Lengths.Vector; Other : Boxed.Vector) return Real
   is (if Other'Length > 0 then Value (0) else 0.0);

   package body Turns is

      function Scale (Value : Item) return Item
      is ((Value => Value.Value + Real (Hidden + Secret)));

      function "*"
        (Left  : Item;
         Right : Quantity.Vector) return Quantity.Vector is
      begin
         return Result : Quantity.Vector do
            for Index in Result'Range loop
               Result (Index) := Left.Value * Right (Index);
            end loop;
         end return;
      end "*";

   end Turns;

   package body Angles is

      function Scale (Value : Item) return Item
      is ((Value => Value.Value + Real (One)));

      function Turn (Value : Quantity.Vector) return Rotation
      is ((Value => Value (0) * One));

   end Angles;

   function Last (Value : Item) return Real
   is (Value.Value);

end Demo.Kernels;
