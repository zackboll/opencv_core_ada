with AUnit.Test_Suites;

--  CORE-AFFINE-001 qualification of OpenCV.Core.Affine_Transforms.
--
--  Each test states, in its leading comment, the property it protects: the
--  column-vector, composition-order and coordinate-direction conventions of
--  the package specification, the distinction between general and rigid
--  transformations, agreement with the quaternion API, and the documented
--  singular and non-finite behavior. Expected values are computed by hand,
--  never through the binding.
--
--  Every test runs the same generic checks for Float32 and Float64.
--  cv::Affine3 exists on every supported release, so only the quaternion
--  cases depend on the OpenCV version.

package Affine_Tests is

   function Suite return AUnit.Test_Suites.Access_Test_Suite;

end Affine_Tests;
