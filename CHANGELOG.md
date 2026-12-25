# Changelog

## Unreleased — CORE-AFFINE-001-R3 (documentation blocked)

See [the qualification record](docs/core-affine-001-r3.md) and
[the guide](docs/dimensional-affine.md).

- **`OpenCV.Core.Generic_Affine_Transforms`.** Affine transformations over the
  application's own floating-point type, matrix, vector and quaternion
  instances, including GNAT dimension systems. The linear part is
  dimensionless and the translation is in the application's position quantity.
  Points are translated; vectors passed to `Transform_Vector`, directly or
  through the nested `Free_Vectors`, are not. The nested `Homogeneous`
  converts to and from a 4 × 4 matrix with a translation unit that the caller
  states.
- **Merge.** Incorporates CORE-QUAT-001-R3.
- **Unchanged.** `OpenCV.Core.Affine_Transforms`, the C++ shim and the 688
  C ABI exports.

## Unreleased — CORE-QUAT-001-R3 (documentation blocked)

See [the qualification record](docs/core-quat-001-r3.md).

- **Range contracts without run-time checks.** With `-gnatp` or
  `pragma Suppress`, `Generic_Matrix_Vector_Products` and
  `Generic_Quaternions.Angles.To_Rotation_Vector` reported a finite result
  outside a range constraint as `OpenCV_Error`, "result is not finite". They
  now raise `Constraint_Error` as documented.
- **Behavior change with default checks.** For a range-constrained type, a
  result that is not finite raised `Constraint_Error`. It now raises
  `OpenCV_Error`, as documented.
- **Message.** A product operand that is not a value of `Real_Type` is now
  reported as "input values must be finite and within the range of
  Real_Type". The exception is unchanged.
- **Unchanged.** Public declarations, the C++ shim and the 661 C ABI exports.

## Unreleased — CORE-QUAT-001-R2 (documentation blocked)

See [the qualification record](docs/core-quat-001-r2.md).

- **`OpenCV.Core.Generic_Quaternions`.** Quaternions over the application's
  own binary32 or binary64 type, using its own `Fixed_Matrices` and `Vectors`
  instances. Nested `Rotations` keeps the dimension of quantity vectors;
  nested `Angles` takes angles as a record, `(Value => A)`. Arithmetic is
  delegated to `OpenCV.Core.Quaternions`.
- **`OpenCV.Core.Generic_Matrix_Vector_Products`.** Pure Ada 3 x 3 matrix and
  vector product that returns the caller's vector type; `Rotate` also requires
  a proper rotation matrix.
- **Unchanged.** `OpenCV.Core.Quaternions`, the C++ shim and the 661 C ABI
  exports.
- **Documentation tooling.** The source index no longer reads a generic formal
  package as the file's own package. Publication remains blocked; see the
  [limitation record](docs/quaternion-qualification/generic-formal-package-blocker.md).

## Unreleased — CORE-AFFINE-001-R2 (local checkpoint; documentation blocked)

See [the qualification record](docs/core-affine-001-r2.md).

- **Affine stream input is validated.** `'Read` and `'Input` of
  `Float32_Affine3` and `Float64_Affine3` raise
  `Ada.IO_Exceptions.Data_Error` for NaN, infinity or a row 3 other than
  `(0, 0, 0, 1)`, and `End_Error` for truncated input. A failed `'Read` leaves
  its target unchanged. The stream representation is unchanged.
- **Exact singularity is rejected at every tolerance.** `Inverse` with
  `Tolerance => 0.0` no longer returns a result for a rank-deficient linear
  part, and no longer rejects an invertible one because its singular value
  ratio underflows. The default tolerances and the native LU pivot floor are
  unchanged.
- **ABI export comparison.** `scripts/compare_abi_exports.sh` sorts both lists
  itself, so their recorded order no longer matters.

## Unreleased — CORE-AFFINE-001-R1 (local checkpoint; documentation blocked)

See [the reconciliation record](docs/core-affine-001-r1.md).

- **Quaternion correction incorporated.** `From_Quaternion` and
  `Rotate_By_Quaternion` now accept finite quaternions whose squared norm
  overflows. An unrepresentable norm still raises `OpenCV_Error`.
- **Affine `Inverse` near the overflow limit.** Well-conditioned matrices with
  elements close to the largest finite value no longer give a finite but wrong
  inverse.

## Unreleased — CORE-AFFINE-001 (local checkpoint; documentation blocked)

See [the qualification record](docs/core-affine-001.md).

- **`OpenCV.Core.Affine_Transforms`.** Adds private `Float32_Affine3` and
  `Float64_Affine3` value types backed by native `cv::Affine3f` /
  `cv::Affine3d`: construction from a 4 × 4 matrix, linear part, rotation
  vector or quaternion; extraction; composition; inversion; point and
  direction transformation; rotate, translate and `Is_Rigid`. Supported on
  OpenCV 4.1 through 5.1; only the quaternion entry points need 4.5.1.
- **`OpenCV.Core.Float32_Matx4x4` / `Float64_Matx4x4`.** New
  `Fixed_Matrices` instances.
- Native-backed corrections: LU instead of the default SVD inverse, a
  condition-number test from native singular values, double-precision
  `Rotate`, and rejection of quaternions whose norm overflows.
## Unreleased — CORE-QUAT-001-R1 (local checkpoint; documentation blocked)

See [the qualification record](docs/core-quat-001-r1.md).

- **Quaternion range correction.** Finite components whose sums of squares
  overflow no longer make `Normalize` or `Inverse` return zero,
  `To_Rotation_Matrix` return the identity, or `Rotate` return its input.
  Sums that underflow no longer give a zero `Norm` or lose a tiny rotation
  vector. The shim rescales operands by exact powers of two and native
  `cv::Quat` still does the mathematics.
- **Unchanged.** The public API, value layout and C ABI, and the `1.0E-6`
  rejection limits.

## Unreleased — CORE-QUAT-001 (local checkpoint; documentation blocked)

See [the qualification record](docs/core-quat-001.md).

- **`OpenCV.Core.Quaternions`.** Adds `Float32_Quaternion` and
  `Float64_Quaternion` value records, which call native `cv::Quatf` /
  `cv::Quatd`. They cover arithmetic, Hamilton product, `Compose`, conjugate,
  inverse, norm, normalization, dot product, axis-angle, rotation-vector and
  3 × 3 rotation-matrix conversions, `Rotate`, shortest-arc
  `Slerp`/`Nlerp`, `Same_Rotation` and `Is_Available`.
- **Conventions.** The specification documents them: Hamilton order, active
  right-handed rotation, column vectors, radians, and that q and -q are the
  same orientation. Narrow, native-backed corrections give version-consistent
  results for identity and near-identity rotation vectors, the rotation-matrix
  sign, and antipodal interpolation.
- **`OpenCV.Core.Float64_Matx3x3`.** New `Fixed_Matrices` instance, the
  counterpart of `Float32_Matx3x3`.
- **Availability.** Native quaternions start at OpenCV 4.5.1. On 4.1,
  `Is_Available` is False and the other operations raise `OpenCV_Error`.
- **ABI.** 35 additive `opencv_core_*` exports; the existing 626 are unchanged.
- **Build.** On Linux the shim is compiled with the platform `g++` outside
  the GNAT toolchain (`OPENCV_CORE_CXX` overrides). GNU Static_PIC consumers
  now link `-lm`.
- **Tests.** 17 AUnit cases (2,083 total), plus native and actual-shim
  quaternion probes in the Linux compatibility workflow.
- **Documentation publication: blocked** by ada-gnatdoc-enhancer v0.1.10.
  See [the blocker record](docs/quaternion-qualification/enhancer-0.1.10-blocker.md).

## Unreleased — OpenCV 5.1 compatibility (CORE-COMPAT-510-001)

- Supported range extended to **OpenCV 4.1 through 5.1**. No public Ada,
  C ABI, header or SONAME change; see the
  [qualification record](docs/core-compat-510-001.md). The pinned authored
  README/guide range statements are updated by a separate documentation
  requalification.
- Shim compatibility on OpenCV ≥ 5.1 keeps documented contracts: empty
  `Reduce` returns one row/column; empty `Insert_Channel`/`Extract_Channel`
  and zero-border `Copy_Make_Border` keep working; floating `Abs_Diff` never
  returns −0; UMat `Sqrt` gives NaN for negative inputs, including −∞, when
  OpenCL is inactive; masked UMat bitwise operations zero the unselected
  elements of a reallocated destination with OpenCL active.
- Empty-result metadata for `Convert_To`, `Normalize`, `Multiply`, `Minimum`
  and `Maximum` destinations follows native OpenCV 5.1, as already
  documented.
- New required CI lanes: Debian 13 OpenCV 5.1.0 (digest-verified) and
  rolling current-Homebrew macOS ARM64. The pinned historical macOS 5.0 lane
  is unchanged. Ten focused regressions (2,064 tests), native and actual-shim
  probes, and a clean external Alire consumer qualification were added.

## 0.5.2 — source-release candidate, not published or indexed

Based on main `2267853c089b4fcbc2c7496ae97f862db9dd1234`, incorporating merged
PRs #89, #90 and #92 since the immutable 0.5.1 source tag. See the
[release preparation record](docs/release-0.5.2-preparation.md) for versioning,
qualification provenance, exact-head evidence protocol and review checkpoint.

### Public API additions (PR #90)

- Fourteen Mat scalar overloads: allocating functions and destination-taking
  procedures for `Add`, `Subtract`, `Multiply`, `Divide`, `Subtract_From`,
  `Divide_Into` and single-channel `Compare` with `Float64_Value`.
- Bounded nonempty 2-D arithmetic on seven depths (not Float16), C1–C4;
  channel-ordered Scalars, native rounding/saturation and operation-specific
  finite/range/zero-denominator checks. Comparison is C1 and returns UInt8 masks.
- Reusable destinations preserve compatible storage, detach mismatches, allow
  documented exact aliases and reject unsafe partial overlap/temporary outputs.
  These are additions, not a claim of complete native scalar/expression support.
- Twelve additional registered AUnit cases bring the suite to 2,037. Native
  scalar oracles, raw-ABI probes and ARM64 sanitizer evidence remain distinct
  from the proprietary cross-install campaign.

### Build, documentation and qualification (PRs #89 and #92)

- One-command AArch64 GNAT Pro / Yocto cross-install with automatic GPRconfig
  bootstrap; clean Git snapshots or explicitly selected unpacked sources,
  recursive installation, durable installed configuration and external-consumer
  qualification without deployment RPATH/RUNPATH. See
  [the workflow guide](docs/cross-install-core.md).
- Pinned Core header/API census, offline evidence validation, bounded portable
  scope and independent feature backlog. Incomplete-audit validation is not
  exhaustive coverage acceptance; the audit remains explicitly incomplete.
- Repair inherited scalar-merge source-anchor coordinates without weakening
  the audit acceptance policy. No new algorithms were introduced by this work.
- Preserve separate GNAT Pro 25.2 / GCC 13.3.1 QEMU and full-system target
  sanitizer reports. User-supplied GNAT Pro 25.0w / GCC 12.3.1 cross-install
  qualification carries forward only over byte-identical implementation inputs.
  **Target hardware execution remains NOT TESTED.**

The release-preparation delta itself changes metadata, documentation and the
consumer version assertion only, not production Ada/C++, the private ABI or
build implementation. Dependencies, platform conditions and Alire actions are
unchanged. The requested pre-1.0 version is retained with explicit additive-API
and overload-resolution caveats; it is not described as a tooling-only patch.

## 0.5.1 — tagged source; Alire submission pending (#2243)

The immutable source tag is `0.5.1`; the historical preparation record below
retains its original qualification scope. No separate GitHub Release object
was present at the 0.5.2 preparation inspection.

Compatibility-preserving tooling and platform qualification patch, based on
merged PR #87. The latest indexed release remains **0.5.0**.

- Discover GNAT Pro's runtime using the matching sibling GNATLS when its GCC
  driver returns unresolved `adalib`; reject mismatched or ambiguous runtimes.
- Compile cross-test C++ probes with the configured target sysroot and select
  the archiver from the target C++ compiler rather than the host PATH.
- Add opt-in GNAT Pro 25.2 / GCC 13.3.1 / Yocto Scarthgap 5.0 / OpenCV 4.9.0
  Core qualification tooling: full 2,025-test AUnit QEMU execution, instrumented
  all-family tests, Float16/representation/negative controls, and target-only
  ELF, ALI, compiler and dynamic dependency verification. Hardware is NOT TESTED.
- Correct macOS GNAT linking to use the configured Xcode SDK via the proven
  GCC `--sysroot` override, including installed and relocated consumers.
- Correct source-verified GNATdoc type bookmarks and visible declaration
  restoration across reload and browser history traversal.
- Refresh release status and platform documentation; independently qualify
  the committed candidate as specified in the
  [0.5.1 preparation record](docs/release-0.5.1-preparation.md).

Production `src/` and `cpp/` trees are identical to 0.5.0. No new algorithms,
public Ada API, private C ABI, ownership, exception policy, supported OpenCV
range, dependency constraints or Alire actions are introduced by this patch.

## 0.5.0 — published and indexed

Released source: `f8aef00c5366b4275ccd3d934f9c73ea5b83cd4f`.
PR #81 is merged; the preparation records below retain their original test
sources and historical limitations rather than claiming newer qualification.

### Public APIs and reusable destinations

- Shared 3-D integer and Float32 point/array values under `OpenCV`, dense N-D
  `Min_Max_Indices`, and Mat/UMat retained-parent geometry with `Locate_Region`
  and `Adjust_Region`.
- Destination-taking Mat/UMat conversion, normalization, arithmetic, extrema,
  weighted arithmetic, bitwise/mask operations, unary math, magnitude/phase,
  and paired polar operations. Compatible destinations reuse storage; native
  reallocation detaches mismatched outputs. Existing depth, empty, alias,
  temporary-view and partial-overlap restrictions remain operation-specific.

### Typed Mat, SparseMat, zero-copy views and borrowing

- Retain the complete eight-depth C1–C4 typed Mat and SparseMat surface from
  earlier releases, including exact binary16 access, stored-node traversal,
  numeric sparse conversion and scoped module interoperability. These are not
  newly introduced in 0.5.0; the GNAT 12 work extends compiler qualification
  without changing the public API or storage semantics.
- Complete GNAT 12-compatible representation enforcement across all 96
  concrete scalar/vector view, row-borrowing and continuous-buffer bodies.
  Object storage, native alignment, actual backing addresses, and typed stride
  remain checked, including optimized production builds. Caller-owned and
  selected views remain callback-scoped; borrowing leases preserve ownership.

### Compiler, installation and platform qualification

- Debian 12 native GCC/GNAT 12.2.0 with matching runtime and OpenCV 4.6:
  full production build, 2,025 passing AUnit tests with release-profile
  production, and installed/relocated Ada and mixed Ada/C++ consumers.
- Generic Linux AArch64 with public Debian GCC/GNAT/G++ 12.2.0 and target
  OpenCV 4.6: full library/shim build, installation, independent consumer
  cross-links, target ABI controls and AArch64 ELF inspection. No target
  execution, hosted full cross-link CI, or Yocto Scarthgap support is claimed.
- Preserve OpenCV 4.1–5.0 compatibility. The GNAT 16 regression matrix qualifies
  4.1, 4.6, 4.10 and 5.0 with 2,025 tests each, layout controls and relocated
  consumers; not every intermediate OpenCV release is individually tested.
- Correct Windows external shim installation and qualify native non-Alire GPR
  consumers without changing the C ABI or production ownership model.

### Documentation and release caveats

- Modern GNATdoc API generation, generic-instance/type cross-links, searchable
  navigation and published HTML developer guides; expanded lifecycle, typed
  access, borrowing, interoperability and compatibility documentation.
- Alire dependencies and test actions are unchanged. The default production
  development profile's `-gnatVa` rejects IEEE NaN/infinity in eight existing
  tests when explicitly selected for test execution. On fresh sources, root
  `alr test` passes because the tests crate builds Core as a release-profile
  dependency; a persisted diagnostic override can change that behavior.
  See [release preparation](docs/release-0.5.0-preparation.md) for publication
  preflight and final release gates.

### Detailed API and compatibility changes

- Complete paired polar destination qualification: disjoint common-Parent
  Regions, raw selected output rejection and alias preservation, reverse polar
  reconstruction, empty permutations, and whole/depth/channel native probes.

- Add six reusable paired Cart_To_Polar/Polar_To_Cart destination procedures
  for Mat and UMat, including angle-only unit magnitude, through four C exports.
  Preserve the existing native helpers, Float64 pre-4.10 correction, and empty
  policies. Reject identical outputs, exact source/output object aliases, and
  temporary Mat outputs before mutation. Compatible outputs reuse storage;
  mismatches detach independently. Overlapping shared storage is unsupported.

- Add reusable Magnitude and Phase destinations for Mat and UMat through four
  narrow C exports using actual native outputs. Preserve whole/Region storage,
  mismatch detachment, matching 2-D Float32/Float64 source policy, independent
  channels, native precision and fast-angle degree/radian selection. Support
  exact/shallow source aliases, not partial overlap. Preserve typed-empty UMat
  helpers, prohibit temporary Mat outputs, and retain native UMat residency.

- Add reusable Sqrt, Exp, Log, and Pow destinations for Mat and UMat through
  eight C exports using actual native outputs. Preserve whole/Region reuse,
  mismatch detachment, N-D storage, native approximations and source policies.
  Temporary Mat outputs remain prohibited; UMat stays native at the boundary.
  Preserve empty Pow compatibility in shared Mat destination handling and
  narrowly protect Pow(2) byte outputs from old word-depth HAL selection on
  OpenCV 4.10/5.0 without changing native Pow dispatch.

- Reject exact depth-changing UMat Compare aliases and exact UMat In_Range
  Self/Destination aliases in shared helpers before native output creation.
  Preserve UInt8 exact Compare and qualified distinct shallow aliases, Mat
  behavior, and the approved Float16 gate. Detect only native object identity;
  no shared-storage/partial-overlap detector or copies. Add public/raw/helper
  rejection and complete source/retained-alias preservation coverage.

- Add four reusable `Compare` and scalar-bounded `In_Range` destination
  procedures for Mat/UMat and four C exports using the actual native output.
  Preserve UInt8 C1 masks, whole/Region reuse, mismatch detachment, Compare's
  C1/2-D policy, N-D In_Range and all-channel scalar conjunction. Reject
  temporary Mat destinations while permitting temporary inputs. Shared helpers
  now reject Float16 on OpenCV 4.x before unsafe null CPU dispatch; OpenCV 5
  retains native half support, with no conversion or staging. In_Range source
  shared-storage aliases are unsupported; exact UMat In_Range and depth-changing
  exact UMat Compare aliases are rejected because native behavior differs by
  backend. Add focused public/raw tests, exact
  source findings and an actual-helper probe. UMat remains native.

- Add all 16 reusable masked/unmasked `Bitwise_And`, `Bitwise_Or`,
  `Bitwise_Xor`, and `Bitwise_Not` Mat/UMat procedures and 16 narrow C exports.
  Call unchanged production helpers on the actual destination. Compatible
  masked outputs preserve unselected old bits; native reallocation clears
  unselected elements to zero. Preserve Region reuse, mismatch detachment,
  exact/same-layout source aliases, binary/masked 2-D policies, N-D unmasked
  Not, raw floating bits (including binary16 payloads), empty compatibility
  and UMat residency. Temporary Mat destinations remain prohibited; temporary
  sources/masks remain legal. Partial overlap and destination/mask aliases are
  outside the contract. Add shared public/raw tests and four-version source
  audit and actual-helper probe.

- Add reusable `Add_Weighted` and `Scale_Add` destinations for Mat and UMat
  through four narrow C exports calling the unchanged production helpers on
  the actual destination. Preserve whole/Region storage, shallow aliases,
  mismatch detachment, N-D weighted addition and intentionally 2-D scale-add.
  Preserve coefficient precision, integer saturation (not Int32 overflow),
  Float16 compatibility and UMat residency. Exact/same-layout aliases use native
  ordering and rounding; OpenCV 5.0 Float32 weighted SIMD/scalar-tail differences
  are tested against a separate native alias oracle. Temporary Mat destinations
  remain prohibited, temporary sources permitted, partial overlap unsupported.
  Add shared public/raw tests and exact four-version source/helper probes.

- Add shared root `OpenCV.Point_3D`, `Point_3D_Array`,
  `Float32_Point_3D`, and `Float32_Point_3D_Array` value types. Coordinates
  default to zero; arrays preserve arbitrary Natural bounds and null ranges.
  Float32 finiteness remains operation-specific. The immutable Core `0.4.0`
  release is unchanged.

- Add reusable `Minimum` and `Maximum` destination procedures for Mat and UMat
  through four narrow C exports using the actual output and unchanged
  `dense_min_max`. Preserve matching 2-D operands, independent function results,
  compatible whole/Region reuse, mismatch detachment, Left/Right and same-layout
  aliases, temporary-source permissions and destination rejection, Float16/empty
  policy, and native UMat boundaries. Integer extrema are direct selection.
  Independent outputs match functions; floating-special aliases preserve native
  selection, including OpenCV 5.0's fresh-SIMD versus aliased-scalar tail NaN/
  signed-zero differences. No normalization, overlap copies or preallocation
  workaround. Add shared public/raw tests and exact four-version source/probe
  evidence; arbitrary partial overlap remains unsupported.

- Add reusable elementwise `Abs_Diff` destination procedures for Mat and UMat,
  passing the caller's actual native destination to unchanged `dense_abs_diff`.
  Preserve independent function results, matching 2-D operands, whole/Region
  reuse, mismatch detachment, exact/same-layout aliases of either operand, and
  the unsupported arbitrary partial-overlap boundary. Retain unsigned/C3,
  Int16 saturation, native Int32 overflow, floating nonfinite/Float16/empty
  policies, temporary source permissions and destination rejection, and
  UMat-native boundaries. Include focused public/raw tests and four exact-tag
  source/helper probes. No old-destination preallocation correction is needed.

- Add reusable elementwise `Divide` destination procedures for Mat and UMat,
  passing actual native destinations to the unchanged compatibility helper.
  Retain independent function results, matching 2-D operands, whole/Region
  reuse, mismatch detachment, either operand as destination, and same-layout
  aliases (including ordered old Left / old Right). Preserve native integer
  rounding/zero-denominator results, floating infinity/NaN, Float16 and empty
  version policies, temporary-source capability and destination rejection,
  and UMat-native boundaries. Include focused public/raw tests and exact
  four-version source/helper probes; no old-depth selector correction added.

- Add reusable elementwise `Multiply` destination procedures for Mat and UMat
  through the existing helper and actual native destination. Preserve matching
  2-D operands, independent function results, native saturation and Float16/
  empty policies. Cover whole/Region reuse, mismatch detachment, either operand
  as output, same-layout aliases, A*A, C3, temporary sources/destination rejection,
  raw pre-native failure preservation, and UMat CPU fallback. Keep UMat native
  at the boundary. Narrowly correct OpenCV 4.10+/5.x byte multiplication's old
  UInt16/Int16 destination selector before it can write words into byte storage;
  include exact four-version source findings and a private-helper layout probe.
  Preserve native typed-empty KleidiCV Mat rejection and verify function/
  procedure error parity rather than imposing platform-independent empty success.

- Add reusable `Add` / `Subtract` destination procedures for Mat and UMat,
  retaining matching 2-D operands and the existing allocation-returning and
  Float16 policies. Actual native destinations reuse compatible whole/Region
  storage, allow mismatches to detach, and support exact in-place/same-layout
  aliases of either operand without a partial-overlap guarantee. Keep UMat
  native at the boundary. Reject temporary Mat destinations independently in
  Ada/C ABI; allow temporary sources. Pin empty metadata/version differences,
  saturation, alias order/tails, failure preservation and Float16 reuse in a
  focused suite and four exact-version source/probe audits. Narrowly prevent
  the upstream 4.10/5.0 byte subtraction kernel from using an old Float32
  destination depth to write floats into reallocated byte storage.

- Add destination-taking `Normalize` procedures for Mat and UMat, using the
  actual native destination through the unchanged `dense_normalize` helper.
  Preserve source depth, all four kinds, N-D/multichannel behavior, empty UMat
  safety and native Float16/version differences. Compatible whole/Region storage
  stays shared with aliases/parents; mismatches may reallocate/detach. Support
  exact self and same-layout shallow aliases without arbitrary overlap or
  post-native failure-atomicity promises. Independently reject temporary Mat
  destinations in Ada and raw ABI while permitting temporary sources. Include
  focused reuse, numerical, compatibility, and pre-native failure tests and
  exact 4.1/4.6/4.10/5.0 source/probe findings; no binding-side UMat staging.

- Add destination-taking `Convert_To` procedures for Mat and UMat while retaining
  the independent return-value API and existing ABI. Compatible whole/Region
  storage is reused; incompatible destinations are natively reallocated and
  Regions may detach. Cover scale/offset/saturation, channels, Float16, N-D,
  exact self and shallow aliases, lifetime, temporary destination rejection,
  and raw pre-native failure preservation. UMat remains native without
  binding-side host mapping. Preserve and document exact-version empty metadata
  differences; no arbitrary partial-overlap or post-native failure-atomicity
  guarantee is introduced.

- Add Mat/UMat `Locate_Region` retained 2-D parent geometry and failure-atomic,
  header-only `Adjust_Region`, preserving native clipping/crossed boundaries,
  independent shallow-header geometry and shared storage while rejecting
  temporary external/synthetic Mat capabilities and signed-overflow requests.

- Added dense N-D `Min_Max_Indices`, with native-order zero-based coordinates,
  independent location-validity flags, and full-shape UInt8 C1 masks.

- Correct Windows `External_Relocatable` shim installation: retain external
  MSYS2 compilation, but declare C++ and actual sources so GPRinstall recognizes
  the prebuilt library. Require installation of its externally produced import
  archive beside the DLL. Add negative GPRinstall regressions and fresh installed/
  relocated public Mat consumers; no public Ada API or native ABI changes.

## 0.4.0

This release completes the initial controlled UMat / Transparent API surface,
with UMat-native operations and module interoperability across OpenCV 4.1
through 5.0. UMat correctness does not depend on usable OpenCL, and UMat does
not guarantee GPU execution.

- Added controlled `UMat` ownership with reference-counted shallow assignment,
  explicit deep `Clone`, 2-D and supported N-D creation, metadata queries,
  shallow `Region` and `Slice` views, and native `Copy_To`, `Convert_To`, and
  `Set_To`. `OpenCV.Core.Transfers` provides explicit, independent Mat-to-UMat
  and UMat-to-Mat copies rather than mapped views. Allocations use
  `USAGE_DEFAULT`.
- Added UMat `Add`, `Subtract`, `Multiply`, `Divide`, `Abs_Diff`, `Minimum`,
  `Maximum`, `Add_Weighted`, and `Scale_Add`, returning independent results
  without binding-side Mat transfers. Binary arithmetic and scale-add retain
  their matching 2-D policy; weighted addition also accepts matching N-D
  operands. OpenCV 4.x Float16 arithmetic widens to Float32 UMat where required
  and narrows once. Float16 scale-add uses this widening on all supported
  versions and preserves the established Float32 coefficient narrowing.
- Added UMat `Bitwise_And`, `Bitwise_Or`, `Bitwise_Xor`, `Bitwise_Not`, masked
  forms, `In_Range`, and `Compare`. Produced UInt8 C1 UMat masks feed masked
  UMat operations directly without a Mat round-trip. Float16 bitwise operations
  preserve exact stored bits.
- Added UMat `Normalize`, `Sqrt`, `Exp`, `Log`, `Pow`, `Magnitude`, `Phase`,
  `Cart_To_Polar`, and `Polar_To_Cart`, including angle-only unit magnitude.
  Unary math and normalization accept N-D; Cartesian vector operands retain
  their matching 2-D policy. Dual-result UMat records own independent outputs
  produced failure-atomically. Established depth restrictions remain, including
  no Float16 Pow and no OpenCV 4.x Float16 Min_Max normalization fallback.
- Added callback-scoped `Input_UMat_Handle` and `Output_UMat_Handle` in
  `OpenCV.Core.Module_Interop`, raw Core resolver ABI, and installed typed C++
  bridge helpers alongside the Mat and SparseMat bridges. Cooperating module
  shims borrow the actual Core-owned UMat header without Mat conversion or
  mapping; outputs support header rebinding and ordinary UMat Regions. Core
  retains ownership, and modules must use the same compatible OpenCV ABI.
- Retained OpenCL-optional CPU fallback with explicit OpenCL-disabled tests.
  Compatibility handling includes OpenCV 4.10 UMat empty-storage safety and
  legacy pre-4.10 Float64 empty-magnitude `polarToCart` behavior. The full suite
  exercises representative OpenCV 4.1, 4.10, and 5.0 installations; not every
  intermediate release is individually tested. Existing Mat public and C ABI
  signatures remain unchanged.

The initial UMat surface does not include direct mapped typed access, public
OpenCL context/device/queue APIs or raw OpenCL handles, mixed Mat/UMat algorithm
operands, UMat reshape, DFT/DCT UMat overloads, or downstream Imgproc UMat
overloads. Module borrowing is implementation infrastructure, not an application
raw-handle API.

## 0.3.0

This release materially expands typed Mat coverage and introduces the
controlled SparseMat API, including typed access, numeric operations, and
cross-module SparseMat interoperability through the installed bridge.

- Added callback-scoped SparseMat module interoperability in
  `OpenCV.Core.Sparse.Module_Interop`, parallel to the Mat bridge. Core owns
  the opaque wrapper and native `cv::SparseMat` header. Cooperating module
  shims borrow that header only during the Ada callback through the installed
  `opencv_core_module_bridge.hpp` helpers and must neither delete, retain, nor
  copy it. Input resolution serves `const SparseMat&` operations such as
  `calcBackProject` and `compareHist`. Output resolution returns the actual
  Core header so `calcHist` can call `SparseMat::create` in place. There is no
  temporary external-buffer SparseMat view. The C++ resolvers reject only null
  handles and null output pointers. Imgproc histogram bindings are not included.
- Added SparseMat `Min_Max_Loc` for allocated Float32 and Float64 matrices
  with exactly one channel. The operation reports native stored-node extrema
  and their full N-D coordinates. `Has_Minimum` and `Has_Maximum` are
  independent and are true only when OpenCV wrote that location. Missing
  coordinates do not participate. Explicit zeros, including signed zero, are
  candidates. Equal extrema keep the earliest node in OpenCV's unspecified
  hash traversal, not insertion order. NaN never replaces a finite value.
  Empty and NaN-only matrices establish neither side. Positive infinity and a
  stored `FLT_MAX` or `DBL_MAX` establish only the maximum; negative infinity
  and a stored `-FLT_MAX` or `-DBL_MAX` establish only the minimum. A side
  that was not established returns `0.0` and a zero location rather than
  OpenCV's initialization sentinel. Integer, Float16, multi-channel, and
  unallocated layouts are rejected in Ada before the ABI call. 5-D and 32-D
  matrices are accepted.
- Added SparseMat `Norm` and `Normalize` for allocated Float32 and Float64
  matrices with exactly one channel. Both reuse `Norm_Kind` (`L1`, `L2`,
  `Infinity`) and operate on stored nodes only; missing coordinates contribute
  zero. `Normalize` preserves shape, depth, channels, and stored-node
  coordinates, including explicit zeros, and follows native
  `scale = Target_Norm / Norm` when the norm exceeds `DBL_EPSILON`, otherwise
  scale `0.0`. A negative target is supported and reverses stored signs.
  `Min_Max` normalization is not exposed. Integer, Float16, multi-channel, and
  unallocated layouts are rejected in Ada before the ABI call. 5-D and 32-D
  matrices are accepted because no dense Mat is constructed.
- Added SparseMat numeric conversion: `Sparse.Convert_To` (sparse to sparse,
  stored nodes only, `source * Scale`, no offset) and numeric
  `Sparse.To_Dense` (`source * Scale + Offset` at stored components; missing
  elements use OpenCV `Scalar(Offset)`, so only channel 0 receives the
  offset). Both bind native `SparseMat::convertTo`, preserve
  shape and channels, and return independent storage. Explicit stored zeros
  remain nodes, including when scale maps a value to zero. Float16 is rejected
  in Ada because OpenCV 4.1.0, 4.10.0, and 5.0.0 leave every CV_16F sparse
  conversion-table entry null; exact-bit Float16 Get/Set and plain `To_Dense`
  are unchanged. The OpenCV 5 dense-dimension capacity guard also applies to
  numeric sparse-to-dense conversion. Sparse-to-sparse conversion still
  accepts 32 dimensions.
- Added SparseMat C2/C3/C4 typed node access for all eight depths (24 layouts):
  N-D `Get`/`Set` and read-only `For_Each_Stored`. One vector is one complete
  stored element; explicit zeros remain nodes, missing reads return zero, and
  traversal order is unspecified. Float16 components keep exact binary16 bits.
  The C ABI reuses the dense vector records and checks depth, channel count,
  and complete element size before copying. Iterator indices are converted from
  native `int` to `int32_t` per coordinate. Added focused public and raw ABI
  tests, including same-byte-width layout rejection.
- Added callback-scoped read-only `For_Each_Stored` in all eight Sparse C1
  typed access packages. An opaque native const iterator owns a shallow
  SparseMat header; Ada finalization destroys it on normal, empty, failure,
  and callback-exception paths. Copies N-D indices and scalar bytes (including
  exact Float16 payload bits) without exposing native nodes. Native hash
  traversal order is unspecified; structural mutation through aliases during
  iteration is prohibited. Added focused public and raw ABI tests.
- Added controlled `OpenCV.Core.Sparse.Sparse_Mat` with shallow assignment,
  deep Clone, 2..32-D construction, metadata, node presence/erase/clear,
  independent dense conversions (including Regions and multi-channel data),
  and eight exact-layout C1 typed access children. Float16 preserves raw
  binary16 bits. Stored count measures nodes, including explicitly stored
  zeros; dense construction omits only all-zero-byte complete elements.
  Raw C ABI validates every coordinate before native sparse access and guards
  OpenCV 5's smaller dense Mat capacity on sparse-to-dense conversion.
- Completed signed Int8 C2/C3/C4 typed and zero-copy coverage with
  `Int8_Vec2`/`Int8_Vec3`/`Int8_Vec4` and matching `_Access`, `_Row_Access`,
  `_Buffer_Access`, and `_Mat_View` packages: 2-D/N-D Get/Set, copied and
  leased zero-copy rows, continuous whole-buffer borrowing, and
  writable/read-only packed and strided 2-D/N-D caller-owned views. Int8 now
  has complete C1/C2/C3/C4 coverage, so every supported depth (UInt8, Int8,
  UInt16, Int16, Int32, Float16, Float32, Float64) is complete for C1–C4
  (32 typed layouts, 24 vector layouts); C5+ remains out of scope. Storage is
  OpenCV `CV_8SC2/C3/C4` with native scalar `schar` (`signed char` in
  4.1/4.10, `int8_t` in 5.0) held as `cv::Vec<schar, N>`; OpenCV defines no
  named signed-8 vector alias and the unsigned `Vec2b`/`Vec3b`/`Vec4b` are not
  used. The new C ABI records (`opencv_core_int8_vec2`/`_vec3`/`_vec4`) and
  row buffers use fixed-width `int8_t`; compile-time assertions prove that
  `schar` and `int8_t` share exactly the signed `-128 .. 127` one-byte domain
  and that record/native/`CV_ELEM_SIZE` layouts are 2/3/4 bytes with
  alignment 1, and every component is converted explicitly. Vec2/Vec4 reuse
  the existing native/ABI-separated row helpers; Vec3 follows the dedicated
  Vec3 family. Exhaustive tests carry all 256 signed values through every
  component offset over typed, copied-row, whole-buffer, external-view and
  OpenCV Split/Convert_To paths; same-byte wrong-layout and exactly typed raw
  geometry tests, shared N-D inventories, and Merge/Split, Set_To, Transform
  (identity and C2 -> C3) and existing `Add` interoperability cover all three
  widths. No arithmetic production code changed.

- Completed Float16 C2/C4 typed and zero-copy coverage with
  `Float16_Vec2`/`Float16_Vec4` and matching `_Access`, `_Row_Access`,
  `_Buffer_Access`, and `_Mat_View` packages: exact-bit 2-D/N-D Get/Set,
  copied and leased zero-copy rows, continuous whole-buffer borrowing, and
  writable/read-only packed and strided 2-D/N-D caller-owned views. Float16
  now has complete C1/C2/C3/C4 coverage. Components are exact IEEE-754
  binary16 encodings (signed zeros, subnormals, infinities, signaling and
  quiet NaN payloads survive unchanged). The new raw-bit C ABI records
  (`opencv_core_float16_vec2`/`_vec4`, `uint16_t` components) are copied
  with exact 4/8-byte `memcpy` over untyped Mat storage; no OpenCV half C++
  type or half-vector alias is used (none exists in OpenCV 4.1/4.10/5.0
  `matx.hpp`). The Float16 C3 row safety helper was narrowly generalized for
  C2/C3/C4 with unchanged C3 behavior. Exhaustive tests carry all 65,536
  encodings through every component offset; same-byte wrong-layout and
  exactly typed raw geometry tests, shared N-D inventories, and Merge/Split,
  Convert_To, Set_To, and existing-arithmetic interoperability cover both
  widths. Float16 Transform remains unsupported.

- Added signed Int32 C2/C3/C4 (`Vec2i`/`Vec3i`/`Vec4i`) typed 2-D/N-D
  access, copied and leased zero-copy rows, continuous whole-buffer borrowing,
  and writable/read-only packed and strided 2-D/N-D external views. Together
  with C1 these preserve the full signed 32-bit domain. The C ABI uses
  fixed-width `int32_t` while native OpenCV vectors use `int`; compile-time
  size/range/layout assertions and explicit component conversions keep these
  representations separate. Vec2/Vec4 row helpers now distinguish ABI from
  native scalars, preserving the existing families. Same-byte wrong-layout
  and correctly typed raw geometry tests, shared N-D inventories, and
  Merge/Split/Scalar/Transform integration cover all three new widths.

- Added signed Int16 C2/C3/C4 (`Vec2s`/`Vec3s`/`Vec4s`) typed 2-D/N-D
  access, copied and leased zero-copy rows, continuous whole-buffer borrowing,
  and writable/read-only packed and strided 2-D/N-D external views. Complete
  Int16 C1/C2/C3/C4 typed support preserves the signed 16-bit component domain.
  ABI layout and exact depth/channel checks reject same-byte wrong layouts;
  shared inventory tests and Merge/Split/Scalar/Transform exercise all widths.

- Added UInt8 C2 / Vec2b and UInt16 C2 / Vec2w typed 2-D/N-D Get/Set,
  copied and leased zero-copy rows and continuous buffers, writable and
  read-only packed/strided 2-D/N-D external views. One vector is one complete
  two-channel element. Verified same-byte wrong-layout rejection and
  Merge/Split, Scalar, and C2 identity/channel-expanding Transform behavior.

- Added UInt16 C3 / Vec3w typed 2-D/N-D Get/Set, copied and borrowed rows,
  continuous buffers, writable/read-only packed and strided caller-owned views,
  and Merge/Split, Scalar, and C3-to-C3/C4 Transform interoperability.

- Added UInt16 C4 / Vec4w typed 2-D/N-D Get/Set, copied and borrowed rows,
  continuous buffers, writable/read-only packed and strided caller-owned views,
  and Merge/Split, Scalar, and Transform interoperability.

- Added UInt8 C4 / Vec4b typed access: 2-D/N-D Get/Set, copied and
  zero-copy borrowed rows and continuous buffers, writable and read-only
  packed/strided 2-D/N-D caller-owned views, and Merge/Split, Scalar and
  Transform interoperability.

- Added read-only zero-copy caller-owned external Mat views to all sixteen
  typed layouts: packed and strided 2-D/N-D, including aliased constant data.
  Mode-in callbacks prevent normal Ada mutation; the existing temporary-view
  no-escape rule and independent `Clone` behavior apply unchanged. No new C
  constructors or native read-only handle type are introduced.

- Added public persistence `Node_Kind` and named/indexed `Kind` for recursive
  map/sequence inspection. Persisted Mats report `Mapping_Node`.

- Added `OpenCV.Core.Persistence.Map_Length` and `Map_Key` for read-only
  root and entered mappings. Zero-based keys follow OpenCV iteration order;
  returned Ada strings own their bytes and enumeration preserves navigation.

- Added callback-scoped dimension-dropping N-D selected views. New public
  `OpenCV.Core.Dimension_Selection_Kind` (`Keep_Range`, `Fix_Index`),
  discriminated `Dimension_Selection` (`Bounds : Index_Range` for
  `Keep_Range`, `Index : Size_Coordinate` for `Fix_Index`), and
  `Dimension_Selection_Array` types, plus
  `With_Selected_View (Self, Selections, Process)`. One selector is required
  per source dimension in iteration order (lower bounds are irrelevant).
  `Fix_Index` selects one index and drops that dimension; `Keep_Range` keeps
  it restricted to a nonempty half-open range. The result keeps depth,
  channels, source order of kept dimensions, and source strides, so it is
  continuous when only leading dimensions are dropped and gapped otherwise.
  For example, Shape `(2, 3, 2, 4)` with `(Fix 1, Keep [0, 3), Fix 1,
  Keep [0, 4))` yields a `(3, 4)` view whose `(J, K)` is source
  `(1, J, 1, K)`. The source must be nonempty with at least three dimensions,
  at least one dimension must be fixed, at least two must be kept, and the
  final source dimension must be kept, because OpenCV always uses
  `elemSize()` as a Mat's last step and a dropped final axis cannot be
  represented without copying. No 1-D or scalar selected Mat is produced.
  The view shares storage (writes are visible both ways), keeps the source
  allocation alive during the callback, and follows the temporary-view
  no-escape rules: shallow copies, `Slice`, `Reshape`, `Row_View`, `Region`,
  and `Module_Interop` output handles are rejected, while `Clone` and
  `Module_Interop` input succeed. Temporary caller-buffer sources are
  rejected. `Slice` is unchanged.
- Added the private C ABI operation `opencv_core_mat_select_nd_view`
  (`drop_flags`/`starts`/`stops`; a dropped axis is the singleton interval
  `[start, start + 1)`). It rejects null pointers, temporary external sources,
  sources without allocated reference-counted storage, invalid or mismatched
  dimension counts, invalid drop flags, invalid intervals, zero drops, fewer
  than two kept dimensions, and a dropped final dimension, and always clears
  `*out_mat` on failure. Offset, nested-step, header-span, and logical-end
  arithmetic is checked `size_t`/`uintptr_t` arithmetic. The logical span must
  fit between the selected base and the source `datalimit`, and the reduced
  header is built over the source `datastart` (whose `size[0] * step[0]`
  carrier span must fit the allocation) with a full `result_dims`-entry native
  step array (OpenCV 4.1 `setSize()` reads `_steps[dims-1]`). It is then
  retargeted like an OpenCV ROI: `data` is the selected base,
  `datastart`/`dataend`/`datalimit` are inherited from the source, and the
  submatrix flag is set, so no header field claims memory past the source
  allocation.
- The private `opencv_core_mat_handle` now carries an optional
  reference-counted `storage_guard`, declared before the Mat value so it
  outlives the header. Ordinary handles leave it empty; selected views retain
  the source allocation through it, and
  `opencv_core_mat_acquire_borrow_lease` copies it, so nested row and buffer
  borrows keep the allocation alive even if the selected view header is
  rebound during the borrow. Ordinary Mat copy semantics are unchanged.

- Added strided N-D caller-owned Mat views. A new public
  `OpenCV.Core.Dimension_Stride_Array` (one `Positive` stride per dimension,
  measured in complete Mat elements, never bytes) and a new
  `With_Writable_Strided_Mat_View (Data, Shape, Strides, Process)` overload in
  all sixteen typed `*_Mat_View` packages expose gapped N-D caller storage
  without copying. For C2/C3/C4 layouts one stride unit is one complete
  Vec2/Vec3/Vec4 element. Zero-based index `(I1, .., In)` maps to
  `Data (Data'First + I1 * S1 + .. + In * Sn)`; no array lower bound is
  visible. `Shape'Length` must be in 2 .. 32 (10 on OpenCV 5.0, enforced by
  the shim), `Strides'Length = Shape'Length`, the final stride must be 1, and
  each outer stride must cover its nested block
  (`Strides (I) >= Strides (I + 1) * Shape (I + 1)`); overlapping or backwards
  layouts are rejected before `Process` runs. `Data'Length` must be at least
  `Shape (first) * Strides (first)`: OpenCV's header spans the complete outer
  stride, so padding after the final logical outer block must exist; extra
  trailing storage is allowed. Padding is never touched. `Is_Continuous`
  reports the real layout (gapped views are non-continuous and whole-buffer
  borrowing rejects them; packed-equivalent strides are continuous). The same
  temporary external-view no-escape rules apply, and `Clone` returns
  independent packed storage holding only the logical values. The existing
  packed and 2-D row-strided overloads are unchanged.
- Added the private C ABI operation
  `opencv_core_mat_create_external_nd_strided`, taking `ndims` int32 extents
  and `ndims` uint64 complete-element strides (no native `size_t` arrays cross
  the ABI). It validates dimension count and the native dimension limit, null
  pointers, extents, zero/final/nested strides, depth, channels, checked
  `size_t` stride/byte/capacity/logical-end arithmetic, capacity against the
  complete outer stride, data alignment, and address-span wrap, and always
  clears `*out_mat` on failure. The shim builds its own full `ndims`-entry
  native step array with the final entry set to `elemSize()`, because OpenCV
  4.1 `setSize()` reads `_steps[ndims-1]` despite documenting `ndims-1` steps.

- Added a packed N-D `With_Writable_Mat_View (Data, Shape, Process)` overload
  to all sixteen typed `*_Mat_View` packages (UInt8, Int8, UInt16, Int16,
  Int32, Float16, Float32, Float64 C1; Float32/Float64 C2; UInt8/Float16/
  Float32/Float64 C3; Float32/Float64 C4). It creates a callback-scoped,
  continuous N-D Mat that directly aliases caller-owned Ada storage.
  `Shape'Length` must be in 2 .. 32 with positive extents, and `Data'Length`
  must equal `product (Shape)` complete elements exactly. Storage uses
  OpenCV element order (final dimension fastest), matching N-D Get/Set and
  N-D buffer borrowing; neither Ada lower bound is visible. The existing
  `Rows`/`Columns` and 2-D row-strided overloads are unchanged. The same
  temporary external-view no-escape rules apply: shallow copies, `Slice`,
  `Reshape`, and output handles are rejected, while `Clone` is the
  independent escape path.
  OpenCV 5.0's native `MatShape` capacity is 10 dimensions; the binding
  rejects longer shapes as `OpenCV_Error` before invoking the native
  constructor, so the callback never runs. OpenCV 4.x retains the historic
  32-dimensional limit. Public signatures are unchanged.
- Enforced OpenCV 5.0's native Mat dimension capacity
  (`MatShape::MAX_DIMS = 10`) in the C++ shim before every native path that
  establishes a new Mat shape from a caller dimension count:
  `opencv_core_mat_create_nd`, `opencv_core_mat_reshape_nd`, and
  `opencv_core_mat_create_external_nd`. On OpenCV 5.0, N-D `Create`,
  Shape-based `Reshape`, and packed N-D views with 11 .. 32 dimensions now
  raise `OpenCV_Error` (raw ABI: invalid argument, null output) instead of
  depending on OpenCV to reject them. OpenCV 4.x behavior is unchanged.
- Added the private C ABI operation `opencv_core_mat_create_external_nd`,
  which builds the header with OpenCV's longstanding
  `Mat(int ndims, const int *sizes, int type, void *data, const size_t *steps)`
  constructor and null steps (packed layout, 4.1 through 5.0). It validates
  dimension count, extents, depth, channels, data pointer, alignment, checked
  `size_t` element/byte products, an exact byte count, and address-span wrap,
  and always clears `*out_mat` on failure.

- Extended `With_Read_Only_Buffer` / `With_Writable_Buffer` in all sixteen
  typed `*_Buffer_Access` packages (UInt8, Int8, UInt16, Int16, Int32,
  Float16, Float32, Float64 C1; Float32/Float64 C2; UInt8/Float16/Float32/
  Float64 C3; Float32/Float64 C4) to any continuous Mat, including genuine
  N-D Mats and continuous N-D Slices. The flat array uses OpenCV element
  order (final dimension fastest) and one entry per complete Mat element.
  Non-contiguous Regions and N-D Slices are still rejected before the
  callback runs. The public API is unchanged; this is source compatible.
  Previously the typed borrow obtained its base address through the 2-D row
  API, which rejected every N-D Mat.
- Added the private C ABI operation `opencv_core_mat_borrow_contiguous_data`,
  which returns `mat.data` and exactly `product(extents) * elemSize()` bytes
  computed with checked `size_t` arithmetic. Zero-element Mats return a null
  address and zero bytes. It is an implementation operation, not a public
  pointer API. `opencv_core_mat_borrow_row_data` remains strictly 2-D.

- Added complete Float32/Float64 C4 Vec4 typed access: 2-D and N-D elements,
  copied/borrowed 2-D rows, continuous buffers, and packed/strided caller-owned
  Mat views. Explicit four-scalar C ABI records preserve Float64 precision and
  reject equal-size wrong layouts. Generalized shared N-D channel diagnostics
  and native Vec3/Vec4 row validation. Transform C3-to-C4 and C4 identity
  results can be inspected directly as Vec4; Merge/Split and Scalar interoperate.

- Added Float64 C3 Vec3 typed 2-D/N-D access, copied and borrowed rows,
  continuous buffer borrowing, and packed/strided caller-owned Mat views.
  The C ABI transports three doubles component-wise, checks the 24-byte
  layout and rejects same-width wrong-depth Mats. Perspective_Transform
  and Transform results can now be inspected directly without narrowing.

- Added Float32/Float64 C2 Vec2 typed 2-D and N-D element access, copied and
  zero-copy borrowed rows, continuous buffer borrowing, and packed/strided
  caller-owned views. C ABI uses explicit two-scalar structs and checks depth,
  channels, element size, storage, and indices before typed OpenCV access.
  Full-complex DFT spectra can now be inspected as Vec2 elements without
  changing the existing spectral signatures.

- Added `Mat.Shape`, the all-dimensional counterpart of 2-D `Dimensions`.
  The result uses bounds `1 .. Dimension_Count`.
- Added Shape-based `Mat.Reshape` overloads. They create a distinct header
  that shares storage, preserve scalar order, and may change channel count.
  Target extents must be nonzero, the dimension count must be `2 .. 32`, the
  scalar count including channels must stay identical, and the source must be
  continuous. OpenCV's zero-extent preserve-dimension sentinel is not exposed.
  The existing 2-D `Reshape` overloads are unchanged.
- Added the C ABI operation `opencv_core_mat_reshape_nd`.

- Added N-D `Index_Array` Get/Set to `UInt8_Vec3_Access`,
  `Float16_Vec3_Access`, and `Float32_Vec3_Access`. One vector remains one
  complete three-channel element. Float16 N-D access copies the stored
  binary16 component encodings without numeric conversion.
- Added the complete Int8 C1 typed data plane: `OpenCV.Int8_Value`, 2-D and
  N-D Get/Set, copied and borrowed rows, continuous-buffer borrowing, and
  packed or row-strided caller-owned Mat views. Values stay in the signed
  domain `-128 .. 127` with no unsigned or floating-point conversion.
- Added row-strided caller-owned views for UInt8 C1, UInt8 C3, and Float32 C3.
  C3 row strides count complete Vec3 pixels, not scalar channels.

- Completed the single-channel integer access plane: UInt16 and Int16 now have
  continuous-buffer borrowing plus packed and row-strided caller-owned Mat
  views; Int32 now also has copied and borrowed rows, continuous-buffer
  borrowing, and packed or row-strided caller-owned Mat views.
- Tightened the strided external-view capacity contract to match OpenCV's
  `datalimit = datastart + step * rows` header extent. Migrate buffers that
  stopped after the final logical element by allocating complete
  `Rows * Row_Stride` backing elements, including final-row padding.
- Established feature/corrective branch development through real open pull
  requests. Local validation precedes submission, auto-merge remains disabled,
  and corrective review work continues on the same PR branch.
- Corrected integer zero-copy regression coverage: required-capacity overflow
  is tested separately from stride narrowing, and empty integer buffers
  document and test the `1 .. 0` null range. Borrow-lease tests observe the
  original allocation's release rather than reading poisoned storage. The
  observation records that the allocation stays live after ordinary owners
  are released and is deallocated once when the lease ends, including when
  the callback raises. This is allocator-event evidence, not a proof that
  freed memory was never accessed.


## 0.2.0

Source-breaking release. This is not a relocation-only drop: it also
contains the Core work committed after indexed `0.1.0`
(`7788f7da8457d74a7e6fe8da9312ccf863cdae3d`).

### Shared public values moved to `OpenCV`

The `opencv_core` crate still owns and distributes the root `OpenCV`
package. Shared public values now belong to `OpenCV`, not
`OpenCV.Core`. There are no compatibility aliases.

Relocated public declarations:

- numeric value subtypes: `UInt8_Value`, `UInt16_Value`, `Int16_Value`,
  `Int32_Value`, `Float32_Value`, `Float64_Value`
- integer coordinates and geometry: `Point_Coordinate`,
  `Size_Coordinate`, `Point`, `Point_Array`, `Size`, `Rect`
- floating-point geometry: `Float32_Point`, `Float32_Size`,
  `Rotated_Rect`
- shared scalar: `Scalar`, `Make_Scalar`
- shared options: `Border_Kind`, `Angle_Unit`

Enumeration literals move with their owning types:

- `Border_Kind`: `Constant_Border`, `Replicate`, `Reflect`,
  `Reflect_101`, `Wrap`
- `Angle_Unit`: `Radians`, `Degrees`

`Make_Scalar` moves with `Scalar`.

`OpenCV.Core` continues to own `Mat`, matrix-specific types such as
`Depth_Type`, `Mat_Type`, `Channel_Count`, `Mat_Size`,
`Dimension_Array`, `Index_Array`, `Index_Range`, `Index_Range_Array`,
and `Float16_Value`, plus Core operations.

Intended runtime semantics and the C ABI are unchanged. Mat ownership,
shallow assignment, explicit `Clone`, and C++ runtime isolation are
unchanged.

External Ada clients must:

- qualify shared values from `OpenCV` (`OpenCV.Point`, `OpenCV.Size`,
  `OpenCV.Rect`, `OpenCV.Scalar`, `OpenCV.Make_Scalar`, and the other
  relocated names)
- `with OpenCV;` when they need operator/`=` visibility for those
  values
- keep `OpenCV.Core.Mat` and other Core-specific abstractions in
  `OpenCV.Core`

Spellings such as `OpenCV.Core.Point` and `OpenCV.Core.Make_Scalar` no
longer exist.

### Other material work since indexed 0.1.0

Indexed `0.1.0` is commit `7788f7da8457d74a7e6fe8da9312ccf863cdae3d`.
Later Core work included:

- packed CCS and row-wise DFT/DCT plus spectral multiplication
- Float64 C1 typed access, rows, continuous buffers, and packed or
  row-strided external views
- Int32, UInt16, and Int16 C1 typed access and row access
- `Float16_Value` encoding and Float16/Float32 conversion
- Float16 C1/C3 typed access, rows, buffers, and packed or row-strided
  views
- native-first Float16 `Add`, `Subtract`, `Multiply`, `Divide`,
  `Abs_Diff`, `Minimum`, `Maximum`, `Add_Weighted`, and `Scale_Add`
- cross-module Mat interop bridge and installed
  `opencv_core_module_bridge.hpp`
- signed `Rect` origins, with `Mat.Region` still rejecting negative ROI
  origins
- `Float32_Point`, `Float32_Size`, and `Rotated_Rect`
- Windows MinGW64 GPR path canonicalization and platform-specific
  module-bridge probe builds

### Packaging

The root `alire.toml` now declares the native dependencies that were
already present in the published `0.1.0` index manifest:

- `opencv = "*"` (native OpenCV system package)
- `pkg_config = "*"`
- Windows-only `mingw_w64_gcc = "*"`

Ordinary publication should no longer require adding those declarations
by hand.

`opencv_core.gpr` now installs `cpp/opencv_core_module_bridge.hpp` into
the prefix `include` directory. The previous destination/source
`Artifacts` mapping did not export the header.

## 0.1.0

Initial indexed release at commit
`7788f7da8457d74a7e6fe8da9312ccf863cdae3d`.
