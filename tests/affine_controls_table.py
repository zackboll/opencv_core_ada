"""The CORE-AFFINE-001-R3 control table.

REJECTED maps a name to (intended diagnostic pattern, declarations,
statements);
ACCEPTED maps a name to (declarations, statements).
"""
from affine_controls_cases import (
    P, POSE, R, T, V, affine, declaration, homogeneous)

TYPE_V = r'expected type "(\w+\.)?Vector"'
AGGREGATE = "dimensions mismatch in array aggregate"
ASSIGNMENT = "dimensions mismatch in assignment"
BINARY = "both operands for operation"
FORMAL = "does not match"
ROWS = '"Row_Count"'
X_POSE = R + "   X : Poses.Transform;\n"

REJECTED = {
    # Incompatible translation units.
    "Unit_Of_Time": declaration(
        AGGREGATE, homogeneous("Matrix_4", "(others => Single_Second)")),
    "Unit_Without_Dimension": declaration(
        AGGREGATE, homogeneous("Matrix_4", "(others => 1.0)")),
    "Unit_Of_Speed": declaration(
        AGGREGATE, homogeneous("Matrix_4", "(others => Single_Meter_Rate)")),
    "Unit_Vector_Of_Time": declaration(
        TYPE_V, T + homogeneous("Matrix_4", "T")),
    "Translation_Of_Other_Instance": (
        TYPE_V,
        "   O : constant Other_Positions.Vector := "
        "(others => Single_Meter);\n" + X_POSE,
        "   X := Poses.From_Linear (R, O);"),
    "Translation_Without_Dimension": (
        AGGREGATE, X_POSE, "   X := Poses.From_Linear (R, (1.0, 2.0, 3.0));"),
    # Length and time confusion.
    "Translation_Of_Time": (
        AGGREGATE, X_POSE,
        "   X := Poses.From_Linear (R, (others => Single_Second));"),
    "Translation_Vector_Of_Time": (
        TYPE_V, T + X_POSE, "   X := Poses.From_Linear (R, T);"),
    "Point_Of_Time": (
        TYPE_V, POSE + T + "   X : Positions.Vector;\n",
        "   X := Poses.Transform_Point (Pose, T);"),
    "Translation_As_Time": (
        ASSIGNMENT, POSE + "   X : Single_Time;\n",
        "   X := Poses.Translation (Pose) (0);"),
    # Positions are not velocities.
    "Position_Into_Velocity_Vector": (
        TYPE_V, POSE + P + "   X : Velocities.Vector;\n",
        "   X := Poses.Transform_Point (Pose, P);"),
    "Position_Component_Into_Velocity": (
        ASSIGNMENT, P + "   X : Velocities.Vector;\n", "   X (0) := P (0);"),
    "Position_As_Free_Velocity": (
        TYPE_V, POSE + P + "   X : Velocities.Vector;\n",
        "   X := Pose_Velocities.Transform_Vector (Pose, P);"),
    # Translation is never added to a velocity.
    "Velocity_As_Point": (
        TYPE_V, POSE + V + "   X : Velocities.Vector;\n",
        "   X := Poses.Transform_Point (Pose, V);"),
    "Add_Translation_To_Velocity": (
        BINARY, POSE + V + "   X : Single_Speed;\n",
        "   X := V (0) + Poses.Translation (Pose) (0);"),
    # Matrix, vector and quaternion instances must agree.
    "Quaternions_Over_Other_Matrices": declaration(
        FORMAL,
        affine("Single, DCM, Axes, Other, Positions, PP",
               "   package Other is new\n"
               "     OpenCV.Core.Generic_Quaternions "
               "(Single, Other_DCM, Axes);\n")),
    "Quaternions_Over_Other_Vectors": declaration(
        FORMAL,
        affine("Single, DCM, Axes, Other, Positions, PP",
               "   package Other is new\n"
               "     OpenCV.Core.Generic_Quaternions "
               "(Single, DCM, Other_Axes);\n")),
    "Products_Over_Other_Matrices": declaration(
        FORMAL,
        affine("Single, DCM, Axes, Attitude, Positions, Other",
               "   package Other is new\n"
               "     OpenCV.Core.Generic_Matrix_Vector_Products\n"
               "       (Single, Other_DCM, Positions);\n")),
    "Products_Over_Other_Positions": declaration(
        FORMAL, affine("Single, DCM, Axes, Attitude, Positions, VP")),
    "Free_Vector_Products_Mismatch": declaration(
        FORMAL,
        "   package Bad is new Poses.Free_Vectors (Velocities, PP);\n"),
    "Quaternion_Of_Other_Instance": (
        r'expected type "(\w+\.)?Quaternion"',
        "   package Other is new\n"
        "     OpenCV.Core.Generic_Quaternions (Single, DCM, Axes);\n" + P
        + "   X : Poses.Transform;\n",
        "   X := Poses.From_Quaternion (Other.Identity, P);"),
    "Matrix_Of_Other_Instance": (
        r'expected type "(\w+\.)?Matrix"',
        "   O : constant Other_DCM.Matrix := (others => (others => 0.0));\n"
        + P + "   X : Poses.Transform;\n",
        "   X := Poses.From_Linear (O, P);"),
    # Incorrect matrix dimensions.
    "Linear_4x4": declaration(
        ROWS, affine("Single, Matrix_4, Axes, Attitude, Positions, PP")),
    "Homogeneous_3x3": declaration(
        ROWS, homogeneous("DCM", "(others => Single_Meter)")),
    "Homogeneous_4x3": declaration(
        '"Column_Count"',
        "   package M43 is new OpenCV.Core.Fixed_Matrices (Single, 4, 3);\n"
        + homogeneous("M43", "(others => Single_Meter)")),
    # A quantity is not a dimensionless direction or linear part.
    "Length_Aggregate_As_Direction": (
        AGGREGATE, POSE + "   X : Axes.Vector;\n",
        "   X := Poses.Transform_Vector (Pose, (others => Single_Meter));"),
    "Length_Aggregate_As_Linear_Part": (
        AGGREGATE, P + "   X : Poses.Transform;\n",
        "   X := Poses.From_Linear "
        "((others => (others => Single_Meter)), P);"),
    "Positions_As_Directions": (
        TYPE_V, POSE + P + "   X : Axes.Vector;\n",
        "   X := Poses.Transform_Vector (Pose, P);"),
    # The linear part, directions and homogeneous matrix are dimensionless.
    "Dimensioned_Real_Type": declaration(
        "dimensions mismatch",
        affine("Single_Length, DCM, Axes, Attitude, Positions, PP")),
    "Dimensioned_Homogeneous_Matrix": declaration(
        ASSIGNMENT,
        "   package LM is new\n"
        "     OpenCV.Core.Fixed_Matrices (Single_Length, 4, 4);\n"
        + homogeneous("LM", "(others => Single_Meter)")),
    "Dimensioned_Directions": declaration(
        ASSIGNMENT,
        "   package Bad is new\n"
        "     OpenCV.Core.Generic_Quaternions (Single, DCM, Positions);\n"),
}

ACCEPTED = {
    # Positive controls.
    "Exact_Caller_Types": (
        POSE + P + V
        + "   A : constant Positions.Vector := "
          "Poses.Transform_Point (Pose, P);\n"
        "   B : constant Velocities.Vector :=\n"
        "     Pose_Velocities.Transform_Vector (Pose, V);\n"
        "   C : constant Positions.Vector := Poses.Translation (Pose);\n"
        "   D : constant DCM.Matrix := Poses.Linear_Part (Pose);\n"
        "   E : constant Matrix_4.Matrix := Metres.To_Matrix (Pose);\n",
        "   null;"),
    "Scaled_Unit": (
        homogeneous("Matrix_4", "(others => 1.0E-3 * Single_Meter)"),
        "   null;"),
    # Documented limitation of GNAT dimension checking.
    "Gap_Array_Conversion_To_Point": (
        POSE + V + "   X : constant Positions.Vector :=\n"
        "     Poses.Transform_Point (Pose, Positions.Vector (V));\n",
        "   null;"),
}
