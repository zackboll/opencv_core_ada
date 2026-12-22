with AUnit.Test_Suites;

--  CORE-AFFINE-001-R1: requalification of OpenCV.Core.Affine_Transforms
--  after the quaternion range correction.
--
--  Covers default initialization and the private-type invariant (finite
--  elements and an exact last row), the quaternion-dependent operations at
--  extreme magnitudes, and the numerical limits of Inverse. Every case runs
--  for Float32 and Float64.

package Affine_Reconciliation_Tests is
   function Suite return AUnit.Test_Suites.Access_Test_Suite;
end Affine_Reconciliation_Tests;
