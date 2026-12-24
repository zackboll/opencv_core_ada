with Interfaces;

--  Application-defined dimension system for dimensional_example.adb.

package Example_Units is

   pragma Warnings (Off, "*assumed to be*");

   type Real is new Interfaces.IEEE_Float_32
   with
     Dimension_System =>
       ((Unit_Name => Meter, Unit_Symbol => 'm', Dim_Symbol => 'L'),
        (Unit_Name => Second, Unit_Symbol => 's', Dim_Symbol => 'T'),
        (Unit_Name => Radian, Unit_Symbol => "rad", Dim_Symbol => 'A'));

   subtype Length is Real
   with Dimension => (Symbol => 'm', Meter => 1, others => 0);

   subtype Angle is Real
   with Dimension => (Symbol => "rad", Radian => 1, others => 0);

   subtype Speed is Real
   with Dimension => (Meter => 1, Second => -1, others => 0);

   subtype Acceleration is Real
   with Dimension => (Meter => 1, Second => -2, others => 0);

   subtype Angular_Velocity is Real
   with Dimension => (Radian => 1, Second => -1, others => 0);

   Meter                   : constant Length := 1.0;
   Radian                  : constant Angle := 1.0;
   Meter_Per_Second        : constant Speed := 1.0;
   Meter_Per_Second_Square : constant Acceleration := 1.0;
   Radian_Per_Second       : constant Angular_Velocity := 1.0;

   pragma Warnings (On, "*assumed to be*");

end Example_Units;
