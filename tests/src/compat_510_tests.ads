with AUnit.Test_Suites;

--  CORE-COMPAT-510-001 focused regressions. Each test pins one public Ada
--  contract whose native OpenCV behavior changed in OpenCV 5.1, as recorded
--  by tests/probes/compat_510_native_probe.cpp. The tests are
--  version-independent: they assert the documented Ada contract on every
--  supported OpenCV release and fail on OpenCV 5.1 without the matching shim
--  compatibility correction.

package Compat_510_Tests is
   function Suite return AUnit.Test_Suites.Access_Test_Suite;
end Compat_510_Tests;
