with Ada.Unchecked_Conversion;
with Interfaces;

package body OpenCV.Internal.Exact_Arithmetic
  with SPARK_Mode => On
is

   use type Interfaces.Unsigned_64;

   --  A finite binary64 value is an integer significand below 2**53 times
   --  2**(E - 1074), with E in 0 .. Highest_Exponent. A determinant term is a
   --  product of three elements, so scaled by 2**(3 * 1074) every term is a
   --  non-negative integer. The positive and negative terms are summed
   --  separately and the two sums compared.

   subtype Limb is Interfaces.Unsigned_32;
   subtype Double_Limb is Interfaces.Unsigned_64;

   Limb_Bits        : constant := 32;
   Fraction_Bits    : constant := 52;
   Highest_Exponent : constant := 2_045;

   --  Room for the largest shift, a six-limb product and the carries of six
   --  terms.
   Last_Limb : constant := 3 * Highest_Exponent / Limb_Bits + 7;

   --  Little-endian limbs.
   type Product is array (0 .. 5) of Limb;
   type Accumulator is array (0 .. Last_Limb) of Limb;

   type Element is record
      Significand : Double_Limb;
      Exponent    : Natural range 0 .. Highest_Exponent;
      Negative    : Boolean;
   end record;

   function To_Bits is new Ada.Unchecked_Conversion (Long_Float, Double_Limb);

   function Split (Value : Long_Float) return Element is
      Bits     : constant Double_Limb := To_Bits (Value);
      Field    : constant Double_Limb :=
        Interfaces.Shift_Right (Bits, Fraction_Bits) and 16#7FF#;
      Fraction : constant Double_Limb := Bits and (2**Fraction_Bits - 1);
   begin
      --  A zero exponent field holds zero or a subnormal value, without the
      --  implicit leading bit and with the scale of field one. Field 2047
      --  (infinity and NaN) is excluded by the precondition of Is_Singular;
      --  the minimum only keeps Exponent in range.
      return
        (Significand =>
           (if Field = 0 then Fraction else Fraction + 2**Fraction_Bits),
         Exponent    =>
           (if Field = 0
            then 0
            else Natural (Double_Limb'Min (Field - 1, Highest_Exponent))),
         Negative    => Interfaces.Shift_Right (Bits, 63) = 1);
   end Split;

   function Times (Left : Product; Right : Double_Limb) return Product is
      Result : Product := (others => 0);
   begin
      for Half in 0 .. 1 loop
         declare
            Factor : constant Double_Limb :=
              Double_Limb
                (Limb'Mod (Interfaces.Shift_Right (Right, Half * Limb_Bits)));
            Carry  : Double_Limb := 0;
         begin
            --  The sum is at most 2**64 - 1.
            for Index in 0 .. Result'Last - Half loop
               Carry :=
                 Carry
                 + Double_Limb (Result (Index + Half))
                 + Double_Limb (Left (Index)) * Factor;
               Result (Index + Half) := Limb'Mod (Carry);
               Carry := Interfaces.Shift_Right (Carry, Limb_Bits);
            end loop;
         end;
      end loop;
      return Result;
   end Times;

   --  Sum := Sum + Value * 2**Exponent.
   procedure Add
     (Sum : in out Accumulator; Value : Product; Exponent : Natural)
   is
      First    : constant Natural := Exponent / Limb_Bits;
      Shift    : constant Natural := Exponent mod Limb_Bits;
      Previous : Limb := 0;
      Carry    : Double_Limb := 0;
   begin
      for Index in First .. Sum'Last loop
         declare
            Current : constant Limb :=
              (if Index - First <= Value'Last
               then Value (Index - First)
               else 0);
            Shifted : constant Limb :=
              Limb'Mod
                (Interfaces.Shift_Right
                   (Interfaces.Shift_Left (Double_Limb (Current), Limb_Bits)
                    or Double_Limb (Previous),
                    Limb_Bits - Shift));
         begin
            Carry := Carry + Double_Limb (Sum (Index)) + Double_Limb (Shifted);
            Sum (Index) := Limb'Mod (Carry);
            Carry := Interfaces.Shift_Right (Carry, Limb_Bits);
            Previous := Current;
         end;
      end loop;
   end Add;

   function Is_Singular (Matrix : Matrix_3x3) return Boolean is
      type Permutation is record
         First, Second, Third : Natural range 0 .. 2;
         Odd                  : Boolean;
      end record;

      --  The column taken from rows 0, 1 and 2 in each Leibniz term.
      Terms : constant array (1 .. 6) of Permutation :=
        ((0, 1, 2, False),
         (1, 2, 0, False),
         (2, 0, 1, False),
         (0, 2, 1, True),
         (2, 1, 0, True),
         (1, 0, 2, True));

      Plus, Minus : Accumulator := (others => 0);
   begin
      for Term of Terms loop
         declare
            A     : constant Element := Split (Matrix (0, Term.First));
            B     : constant Element := Split (Matrix (1, Term.Second));
            C     : constant Element := Split (Matrix (2, Term.Third));
            Value : constant Product :=
              Times
                (Times
                   ((0      => Limb'Mod (A.Significand),
                     1      =>
                       Limb'Mod
                         (Interfaces.Shift_Right (A.Significand, Limb_Bits)),
                     others => 0),
                    B.Significand),
                 C.Significand);
         begin
            if Term.Odd xor A.Negative xor B.Negative xor C.Negative then
               Add (Minus, Value, A.Exponent + B.Exponent + C.Exponent);
            else
               Add (Plus, Value, A.Exponent + B.Exponent + C.Exponent);
            end if;
         end;
      end loop;
      return Plus = Minus;
   end Is_Singular;

end OpenCV.Internal.Exact_Arithmetic;
