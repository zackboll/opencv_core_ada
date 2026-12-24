with Interfaces;
with System.Dim.Generic_Mks;

--  CORE-QUAT-001-R2 application-side types for the generic rotation tests and
--  the compile controls: two dimension systems in which plane angle is a base
--  dimension, GNAT's MKS system at both native precisions, and ordinary
--  derived floating-point types.

package Rotation_Test_Units is

   --  Unit constants are written as plain literals, as System.Dim.Generic_Mks
   --  does.
   pragma Warnings (Off, "*assumed to be*");

   type Single is new Interfaces.IEEE_Float_32
   with
     Dimension_System =>
       ((Unit_Name => Meter, Unit_Symbol => 'm', Dim_Symbol => 'L'),
        (Unit_Name => Second, Unit_Symbol => 's', Dim_Symbol => 'T'),
        (Unit_Name => Radian, Unit_Symbol => "rad", Dim_Symbol => 'A'));

   subtype Single_Length is Single
   with Dimension => (Symbol => 'm', Meter => 1, others => 0);
   subtype Single_Time is Single
   with Dimension => (Symbol => 's', Second => 1, others => 0);
   subtype Single_Angle is Single
   with Dimension => (Symbol => "rad", Radian => 1, others => 0);
   subtype Single_Speed is Single
   with Dimension => (Meter => 1, Second => -1, others => 0);
   subtype Single_Acceleration is Single
   with Dimension => (Meter => 1, Second => -2, others => 0);
   subtype Single_Angular_Velocity is Single
   with Dimension => (Radian => 1, Second => -1, others => 0);

   Single_Meter      : constant Single_Length := 1.0;
   Single_Second     : constant Single_Time := 1.0;
   Single_Radian     : constant Single_Angle := 1.0;
   Single_Meter_Rate : constant Single_Speed := 1.0;
   Single_Meter_Acc  : constant Single_Acceleration := 1.0;
   Single_Turn_Rate  : constant Single_Angular_Velocity := 1.0;

   type Double is new Interfaces.IEEE_Float_64
   with
     Dimension_System =>
       ((Unit_Name => Metre, Unit_Symbol => 'm', Dim_Symbol => 'L'),
        (Unit_Name => Sec, Unit_Symbol => 's', Dim_Symbol => 'T'),
        (Unit_Name => Rad, Unit_Symbol => "rad", Dim_Symbol => 'A'));

   subtype Double_Length is Double
   with Dimension => (Symbol => 'm', Metre => 1, others => 0);
   subtype Double_Angle is Double
   with Dimension => (Symbol => "rad", Rad => 1, others => 0);

   Double_Metre  : constant Double_Length := 1.0;
   Double_Radian : constant Double_Angle := 1.0;

   pragma Warnings (On, "*assumed to be*");

   package Mks_Single is new System.Dim.Generic_Mks (Float);
   package Mks_Double is new System.Dim.Generic_Mks (Long_Float);

   --  MKS has no subtype for these quantities.
   subtype Mks_Acceleration is Mks_Single.Mks_Type
   with Dimension => (Meter => 1, Second => -2, others => 0);
   subtype Mks_Angular_Velocity is Mks_Single.Mks_Type
   with Dimension => (Second => -1, others => 0);

   --  Ordinary derived types without a dimension system.
   type Plain_Single is new Float;
   type Plain_Double is new Long_Float;
   type Degrees is new Float;

end Rotation_Test_Units;
