"""The CORE-QUAT-001-R2 control table.

REJECTED maps a name to (intended diagnostic, declarations, statements);
ACCEPTED maps a name to (declarations, statements).
"""
from dimensional_controls_cases import (
    AGGREGATE, ASSIGNMENT, AXIS, DECLARATION, M_TURN, MATRIX, POSITION,
    QUATERNION, S_TURN, TIME, fraction_call, m_angle, s_angle)

REJECTED = {
    # MKS: angle aggregates are checked although angles are dimensionless.
    "Mks_Angle_Length": (
        AGGREGATE, M_TURN + "   L : constant Length := 3.0 * m;\n",
        m_angle("L")),
    "Mks_Angle_Rate": (
        AGGREGATE, M_TURN + "   W : constant Mks_Type := 2.0 * rad / s;\n",
        m_angle("W")),
    "Mks_Angle_Time": (
        AGGREGATE, M_TURN + "   T : constant Time := 0.5 * s;\n",
        m_angle("T")),
    # Custom system with angle as a base dimension.
    "Custom_Angle_Length": (AGGREGATE, S_TURN, s_angle("Single_Meter")),
    "Custom_Angle_Time": (AGGREGATE, S_TURN, s_angle("Single_Second")),
    "Custom_Angle_Rate": (AGGREGATE, S_TURN, s_angle("Single_Turn_Rate")),
    "Custom_Angle_Number": (AGGREGATE, S_TURN, s_angle("1.0")),
    # Interpolation parameters and tolerances have their own types.
    "Mks_Fraction_Time": (
        'expected type "Fraction"',
        "   Q : M_Attitude.Quaternion;\n"
        "   T : constant Time := 0.5 * s;\n", fraction_call("T")),
    "Custom_Fraction_Time": (
        'expected type "Fraction"',
        "   Q : Attitude.Quaternion;\n" + TIME,
        "   Q := Attitude.Nlerp (Attitude.Identity, Attitude.Identity, T);"),
    "Fraction_Plain_Value": (
        'expected type "Fraction"',
        "   Q : M_Attitude.Quaternion;\n"
        "   H : constant Mks_Type := 0.5;\n", fraction_call("H")),
    "Tolerance_Length": (
        'expected type "Tolerance_Value"',
        "   B : Boolean;\n",
        "   B := Attitude.Same_Rotation\n"
        "     (Attitude.Identity, Attitude.Identity, Single_Meter);"),
    # Results keep their quantity.
    "Position_Element_To_Time": (
        DECLARATION,
        MATRIX + POSITION
        + "   T : constant Single_Time := Products.Multiply (R, P) (0);\n",
        "   null;"),
    "Position_To_Velocity_Vector": (
        'expected type "Velocities.Vector"',
        MATRIX + POSITION
        + "   V : constant Velocities.Vector := Products.Multiply (R, P);\n",
        "   null;"),
    "Quaternion_Position_To_Velocity": (
        'expected type "Velocities.Vector"',
        POSITION + QUATERNION
        + "   V : constant Velocities.Vector := Turn.Rotate (Q, P);\n",
        "   null;"),
    "Dimensioned_Component": (
        AGGREGATE,
        "   Q : constant Attitude.Quaternion :=\n"
        "     (Single_Meter, Single_Meter, Single_Meter, Single_Meter);\n",
        "   null;"),
}

# Instances, shapes and representations.
_PACKAGE = "   package Bad is new OpenCV.Core."
_LENGTH_MATRIX = ("   package LM is new OpenCV.Core.Fixed_Matrices "
                  "(Single_Length, 3, 3);\n")


def _instance(diagnostic, generic_name, actuals, before=""):
    return (diagnostic,
            before + _PACKAGE + generic_name + "\n     (" + actuals + ");\n",
            "   null;")


_PRODUCTS = "Generic_Matrix_Vector_Products"
_QUATERNIONS = "Generic_Quaternions"

REJECTED.update({
    "Dimensioned_Matrix": _instance(
        ASSIGNMENT, _PRODUCTS, "Single, LM, Positions", _LENGTH_MATRIX),
    "Dimensioned_Real_Type": _instance(
        DECLARATION, _QUATERNIONS, "Single_Length, LM, Positions",
        _LENGTH_MATRIX),
    "Dimensioned_Rotation_Matrix_Package": _instance(
        ASSIGNMENT, _QUATERNIONS, "Single, LM, Axes", _LENGTH_MATRIX),
    "Dimensioned_Axis_Vectors": _instance(
        ASSIGNMENT, _QUATERNIONS, "Single, DCM, Positions"),
    "Foreign_Float_Matrix": _instance(
        'actual for "Element_Type" in actual instance does not match formal',
        _QUATERNIONS, "Single, FM, Axes",
        "   package FM is new OpenCV.Core.Fixed_Matrices (Float, 3, 3);\n"),
    "Matrix_4x4": _instance(
        'actual for "Row_Count" in actual instance does not match formal',
        _QUATERNIONS, "Single, M4, Axes",
        "   package M4 is new OpenCV.Core.Fixed_Matrices (Single, 4, 4);\n"),
    "Vector_4": _instance(
        'actual for "Length" in actual instance does not match formal',
        _PRODUCTS, "Single, DCM, V4",
        "   package V4 is new OpenCV.Core.Vectors (Single_Length, 4);\n"),
    "Ranged_Real_Type": _instance(
        "Real_Type must not have a range constraint",
        _QUATERNIONS, "Ranged, RM, RV",
        "   type Ranged is digits 6 range -10.0 .. 10.0;\n"
        "   package RM is new OpenCV.Core.Fixed_Matrices (Ranged, 3, 3);\n"
        "   package RV is new OpenCV.Core.Vectors (Ranged, 3);\n"),
    "Length_As_Angle_Vectors": (
        ASSIGNMENT,
        "   package Bad is new Attitude.Angles\n"
        "     (Single_Angle, Positions, Single_Radian);\n", "   null;"),
    "Wrong_Radian_Unit": (
        DECLARATION,
        "   package Bad is new Attitude.Angles\n"
        "     (Single_Angle, Triples, Single_Meter);\n", "   null;"),
    "Angle_Precision_Mismatch": (
        "Angle_Type must have the floating-point model of Real_Type",
        "   package PV is new OpenCV.Core.Vectors (Plain_Double, 3);\n"
        "   package Bad is new Attitude.Angles (Plain_Double, PV, 1.0);\n",
        "   null;"),
})

ACCEPTED = {
    # Positive controls.
    "Mks_Angle": (
        M_TURN + "   A : constant Angle := 0.5 * rad;\n",
        m_angle("A") + "\n" + m_angle("0.5")),
    "Custom_Angle": (S_TURN, s_angle("Single_Radian")),
    "Literal_Fraction_And_Tolerance": (
        "   Q : M_Attitude.Quaternion;\n   B : Boolean;\n",
        fraction_call("0.5") + "\n"
        "   B := M_Attitude.Same_Rotation (Q, Q, 1.0E-6);"),
    "Exact_Caller_Types": (
        POSITION + QUATERNION
        + "   R : constant DCM.Matrix := Attitude.To_Rotation_Matrix (Q);\n"
        "   A : constant Positions.Vector := Products.Multiply (R, P);\n"
        "   B : constant Positions.Vector := Turn.Rotate (Q, P);\n",
        "   null;"),
    # Documented limitations. Each of these compiles.
    "Gap_Mks_Ratio_As_Angle": (
        M_TURN + "   Ratio : constant Mks_Type := (2.0 * m) / (4.0 * m);\n",
        m_angle("Ratio")),
    "Gap_Explicit_Fraction_Conversion": (
        "   Q : M_Attitude.Quaternion;\n"
        "   T : constant Time := 0.5 * s;\n",
        fraction_call("M_Attitude.Fraction (T)")),
    "Gap_Array_Conversion": (
        POSITION + "   V : constant Velocities.Vector := "
        "Velocities.Vector (P);\n", "   null;"),
    "Gap_Expression_Function": (
        AXIS + "   function F return Single_Time is (Single_Meter);\n"
        "   T : constant Single_Time := F;\n", "   null;"),
    "Gap_Length_Declared_As_Angle": (
        "   package Bad is new M_Attitude.Angles "
        "(Length, M_Positions, m);\n", "   null;"),
}
