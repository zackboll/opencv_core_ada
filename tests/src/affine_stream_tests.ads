with AUnit.Test_Suites;

--  CORE-AFFINE-001-R2: stream attributes of the affine value types.
--
--  Covers the stream representation, round trips through 'Write / 'Read and
--  'Output / 'Input, rejection of data that would break the private-type
--  invariant, truncated input and composite reads. Every case runs for
--  Float32 and Float64.

package Affine_Stream_Tests is
   function Suite return AUnit.Test_Suites.Access_Test_Suite;
end Affine_Stream_Tests;
