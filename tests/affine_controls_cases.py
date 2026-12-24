"""Ada sources of the CORE-AFFINE-001-R3 compile controls.

See test_gnat12_affine_controls.py for how they are checked.
"""

INSTANCES = """\
with OpenCV.Core.Fixed_Matrices;
with OpenCV.Core.Generic_Affine_Transforms;
with OpenCV.Core.Generic_Matrix_Vector_Products;
with OpenCV.Core.Generic_Quaternions;
with OpenCV.Core.Vectors;
with Rotation_Test_Units; use Rotation_Test_Units;

package Control_Instances is
   package DCM is new OpenCV.Core.Fixed_Matrices (Single, 3, 3);
   package Other_DCM is new OpenCV.Core.Fixed_Matrices (Single, 3, 3);
   package Matrix_4 is new OpenCV.Core.Fixed_Matrices (Single, 4, 4);
   package Axes is new OpenCV.Core.Vectors (Single, 3);
   package Other_Axes is new OpenCV.Core.Vectors (Single, 3);
   package Positions is new OpenCV.Core.Vectors (Single_Length, 3);
   package Other_Positions is new OpenCV.Core.Vectors (Single_Length, 3);
   package Velocities is new OpenCV.Core.Vectors (Single_Speed, 3);
   package Times is new OpenCV.Core.Vectors (Single_Time, 3);
   package PP is new
     OpenCV.Core.Generic_Matrix_Vector_Products (Single, DCM, Positions);
   package VP is new
     OpenCV.Core.Generic_Matrix_Vector_Products (Single, DCM, Velocities);
   package Attitude is new
     OpenCV.Core.Generic_Quaternions (Single, DCM, Axes);
   package Poses is new
     OpenCV.Core.Generic_Affine_Transforms
       (Single, DCM, Axes, Attitude, Positions, PP);
   package Pose_Velocities is new Poses.Free_Vectors (Velocities, VP);
   package Metres is new
     Poses.Homogeneous (Matrix_4, (others => Single_Meter));
end Control_Instances;
"""

PRELUDE = """\
with Control_Instances;    use Control_Instances;
with OpenCV.Core.Fixed_Matrices;
with OpenCV.Core.Generic_Affine_Transforms;
with OpenCV.Core.Generic_Matrix_Vector_Products;
with OpenCV.Core.Generic_Quaternions;
with OpenCV.Core.Vectors;
with Rotation_Test_Units;  use Rotation_Test_Units;

procedure {name} is
{declarations}
begin
{statements}
end {name};
"""

POSE = "   Pose : constant Poses.Transform := Poses.Identity;\n"
P = "   P : constant Positions.Vector := (others => Single_Meter);\n"
V = "   V : constant Velocities.Vector := (others => Single_Meter_Rate);\n"
T = "   T : constant Times.Vector := (others => Single_Second);\n"
R = "   R : constant DCM.Matrix := (others => (others => 0.0));\n"


def declaration(diagnostic, declarations):
    return (diagnostic, declarations, "   null;")


def affine(actuals, before=""):
    return (before + "   package Bad is new\n"
            "     OpenCV.Core.Generic_Affine_Transforms\n"
            "       (" + actuals + ");\n")


def homogeneous(matrices, unit):
    return ("   package Bad is new\n"
            "     Poses.Homogeneous (" + matrices + ", " + unit + ");\n")
