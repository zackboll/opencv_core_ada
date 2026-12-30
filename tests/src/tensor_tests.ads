with AUnit.Test_Suites;

--  CORE-TENSOR-001: Transpose_ND, Flip_ND and Broadcast through the public
--  API. Expected elements are computed from element positions, never with
--  another OpenCV operation. When the linked OpenCV release lacks an
--  operation, its tests assert that it raises OpenCV_Error instead.

package Tensor_Tests is
   function Suite return AUnit.Test_Suites.Access_Test_Suite;
end Tensor_Tests;
