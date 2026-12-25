with AUnit.Test_Suites;

--  CORE-QUAT-001-R2: numerical, validation and availability contracts of the
--  generic packages, compared with the existing OpenCV.Core.Quaternions API.

package Generic_Rotation_Contract_Tests is

   function Suite return AUnit.Test_Suites.Access_Test_Suite;

end Generic_Rotation_Contract_Tests;
