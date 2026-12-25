with AUnit.Test_Suites;

--  CORE-QUAT-001 qualification of OpenCV.Core.Quaternions.
--
--  Each test states, in its leading comment, the human-level property it
--  protects: the rotation conventions documented in the package
--  specification (Hamilton order, active right-handed rotation, column
--  vectors, radians), equivalence of q and -q, interpolation endpoints and
--  shortest-path behavior, the compatibility corrections applied around
--  native cv::Quat, and rejection of undefined or invalid input.
--
--  Every test exercises both Float32 and Float64 overloads. On an OpenCV
--  release without native quaternions (4.1), feature tests return without
--  assertions and Unavailable_Behavior instead verifies that every
--  operation raises OpenCV_Error and that Is_Available is False.

package Quaternion_Tests is
   function Suite return AUnit.Test_Suites.Access_Test_Suite;
end Quaternion_Tests;
