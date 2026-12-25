"""Ada sources of the CORE-QUAT-001-R2 compile controls.

See test_gnat12_dimensional_controls.py for how they are checked.
"""

INSTANCES = """\
with OpenCV.Core.Fixed_Matrices;
with OpenCV.Core.Generic_Matrix_Vector_Products;
with OpenCV.Core.Generic_Quaternions;
with OpenCV.Core.Vectors;
with Rotation_Test_Units; use Rotation_Test_Units;

package Control_Instances is
   package DCM is new OpenCV.Core.Fixed_Matrices (Single, 3, 3);
   package Axes is new OpenCV.Core.Vectors (Single, 3);
   package Positions is new OpenCV.Core.Vectors (Single_Length, 3);
   package Velocities is new OpenCV.Core.Vectors (Single_Speed, 3);
   package Triples is new OpenCV.Core.Vectors (Single_Angle, 3);
   package Products is new
     OpenCV.Core.Generic_Matrix_Vector_Products (Single, DCM, Positions);
   package Attitude is new
     OpenCV.Core.Generic_Quaternions (Single, DCM, Axes);
   package Turns is new
     Attitude.Angles (Single_Angle, Triples, Single_Radian);

   package M_DCM is new
     OpenCV.Core.Fixed_Matrices (Mks_Double.Mks_Type, 3, 3);
   package M_Axes is new OpenCV.Core.Vectors (Mks_Double.Mks_Type, 3);
   package M_Positions is new OpenCV.Core.Vectors (Mks_Double.Length, 3);
   package M_Attitude is new
     OpenCV.Core.Generic_Quaternions (Mks_Double.Mks_Type, M_DCM, M_Axes);
   package M_Turns is new
     M_Attitude.Angles (Mks_Double.Angle, M_Axes, Mks_Double.rad);
end Control_Instances;
"""

PRELUDE = """\
with Control_Instances;    use Control_Instances;
with OpenCV.Core.Fixed_Matrices;
with OpenCV.Core.Generic_Matrix_Vector_Products;
with OpenCV.Core.Generic_Quaternions;
with OpenCV.Core.Vectors;
with Rotation_Test_Units;  use Rotation_Test_Units;

procedure {name} is
   use Mks_Double;
{declarations}
begin
{statements}
end {name};
"""

# Declarations shared by several controls.
AXIS = "   Axis : constant Axes.Vector := (0.0, 0.0, 1.0);\n"
M_AXIS = "   Axis : constant M_Axes.Vector := (0.0, 0.0, 1.0);\n"
MATRIX = "   R : constant DCM.Matrix := (others => (others => 0.0));\n"
POSITION = ("   P : constant Positions.Vector := "
            "(others => Single_Meter);\n")
QUATERNION = ("   Q : constant Attitude.Quaternion := Attitude.Identity;\n"
              "   package Turn is new Attitude.Rotations (Positions);\n")
M_TURN = M_AXIS + "   Q : M_Attitude.Quaternion;\n"
S_TURN = AXIS + "   Q : Attitude.Quaternion;\n"


def m_angle(value):
    return "   Q := M_Turns.From_Axis_Angle (Axis, (Value => %s));" % value


def s_angle(value):
    return "   Q := Turns.From_Axis_Angle (Axis, (Value => %s));" % value


AGGREGATE = "dimensions mismatch in record aggregate"
ASSIGNMENT = "dimensions mismatch in assignment"
DECLARATION = "dimensions mismatch in object declaration"

TIME = "   T : constant Single_Time := Single_Second;\n"


def fraction_call(value):
    return ("   Q := M_Attitude.Slerp (M_Attitude.Identity, "
            "M_Attitude.Identity, %s);" % value)
