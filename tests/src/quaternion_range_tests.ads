with AUnit.Test_Suites;

--  CORE-QUAT-001-R1 regressions: numerical range of OpenCV.Core.Quaternions.
--
--  Finite components whose squares overflow or underflow must give the
--  mathematically correct result or raise OpenCV_Error, never a plausible
--  wrong answer. Every case runs for Float32 and Float64. On an OpenCV
--  release without native quaternions (4.1) the feature cases return without
--  assertions and Historical_Availability checks the unavailable contract.

package Quaternion_Range_Tests is
   function Suite return AUnit.Test_Suites.Access_Test_Suite;
end Quaternion_Range_Tests;
