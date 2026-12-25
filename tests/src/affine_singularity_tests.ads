with AUnit.Test_Suites;

--  CORE-AFFINE-001-R2: the singularity decisions of Inverse.
--
--  Separates exact singularity (rejected at every tolerance), numerical
--  singularity (native LU pivot floor) and ill-conditioning (the caller's
--  tolerance). Every case runs for Float32 and Float64.

package Affine_Singularity_Tests is
   function Suite return AUnit.Test_Suites.Access_Test_Suite;
end Affine_Singularity_Tests;
