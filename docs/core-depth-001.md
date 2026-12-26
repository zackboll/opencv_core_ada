# CORE-DEPTH-001 — dense Mat storage on OpenCV 5

## Scope and identity

`feature/core-depth-001` starts directly at the fetched `origin/main` merge of
PR #107, not at a geometry feature. No changes from #108, #109 or #111 are
required. Linux x86-64 qualification used these immutable Git objects:

| Revision | Commit | Tree |
| --- | --- | --- |
| Main control | `7f87dd9b2d39d381c92c06596c75243b47123a19` | `e91ce4b63c2d9688eecc0bcdb3c8710b0ac7ec37` |
| Initial implementation, **not** the qualified result | `0a2e9ef5dd047677e5a05eca2cba6206e42501af` | `a7b3db24cf8d1940cd1e4a22d2fd15a0805a5891` |
| Corrected implementation and tests | `27af7fe5574592daab84f48afaff05384c235012` | `226938bbf28168124eaeb9e9a987c8c053860fb5` |

The report commit follows the tested code; its own commit/tree are recorded
outside this file in the PR. Compare its `src`, `cpp` and `tests` trees to
`9a618d66753640aa5d46c96459cff2b3d9e476d1`,
`c6f977fa721b4c08acd94c6a6a340be963cff129` and
`49124f8e6d3ca3d67e9fb0546bfebe5b21f40817` respectively.

## Inventory and representation

The original depth positions, Ada enumeration representations and binding IDs
are **0 UInt8, 1 Int8, 2 UInt16, 3 Int16, 4 Int32, 5 Float32, 6 Float64,
7 Float16**. All remain available. Float16 is still IEEE binary16, including
its existing raw and numerical operations. It is not bfloat16.

The audit used each image's actual `opencv2/core/hal/interface.h`, `traits.hpp`,
`cvdef.h`, `mat.hpp` and runtime. Upstream references: [4.1.0](https://github.com/opencv/opencv/blob/4.1.0/modules/core/include/opencv2/core/hal/interface.h),
[4.6.0](https://github.com/opencv/opencv/blob/4.6.0/modules/core/include/opencv2/core/hal/interface.h),
[4.10.0](https://github.com/opencv/opencv/blob/4.10.0/modules/core/include/opencv2/core/hal/interface.h),
[5.0.0](https://github.com/opencv/opencv/blob/5.0.0/modules/core/include/opencv2/core/hal/interface.h),
[5.1.0](https://github.com/opencv/opencv/blob/5.1.0/modules/core/include/opencv2/core/hal/interface.h),
[5.1 scalar definitions](https://github.com/opencv/opencv/blob/5.1.0/modules/core/include/opencv2/core/cvdef.h).

| Appended Ada depth | ID / native macro | Native channel | Bytes / alignment | C3 packed type | First available |
| --- | --- | --- | --- | --- | --- |
| `BFloat16` | 8 `CV_16BF` | `cv::bfloat` | 2 / 2 | 72 | 5.0 |
| `Bool` | 9 `CV_Bool` | `bool` | 1 / 1 | 73 | 5.0 |
| `UInt64` | 10 `CV_64U` | `uint64_t` | 8 / 8 | 74 | 5.0 |
| `Int64` | 11 `CV_64S` | `int64_t` | 8 / 8 | 75 | 5.0 |
| `UInt32` | 12 `CV_32U` | `unsigned` | 4 / 4 | 76 | 5.0 |
| `Float8_E4M3FN` | 13 `CV_8F_E4M3FN` | `cv::fp8_t` | 1 / 1 | 77 | 5.1 |
| `Float8_E4M3FNUZ` | 14 `CV_8F_E4M3FNUZ` | `cv::fp8a_t` | 1 / 1 | 78 | 5.1 |

`CV_8F` aliases FN; it is not a third format. Packed native types use
`depth + ((channels - 1) << CV_CN_SHIFT)`: shift 3 and maximum 512 on all
three 4.x releases, shift 5 and maximum 128 on both 5.x releases. 5.0 has
13 assigned depths and 5.1 has 15, not 32. The public `Mat_Type` still holds
separate depth and channel fields. `Channel_Count` and the ABI ceiling stay
1..512; the shim checks `CV_CN_MAX` before packing or reshaping to prevent
truncation. Native type flags are never passed as binding depth IDs.

### API and ownership

* `OpenCV.Core.Is_Depth_Available (D)` queries **storage**, not arithmetic.
  `Create` and `Convert_To` raise `OpenCV_Error` for unavailable depths. The
  shim maps only identifiers present in the build headers. Use matching
  headers and runtime. No substitution or emulation is performed.
* `OpenCV.UInt32_Value`, `UInt64_Value` and `Int64_Value` are exact-width
  `Interfaces` subtypes. The three new floating `*_Value` types in
  `OpenCV.Core` are distinct modular **raw encodings**. An integer conversion
  to one of these types does **not** numerically encode a real number.
* For each new `D`, use `OpenCV.Core.D_Access` (e.g. `Bool_Access`). These
  instances of `Channel_Access` overload `Get` and `Set` for scalar and
  `Channel_Array`, using either `(Row, Column)` or `Index_Array`. A scalar
  requires one channel. A channel array is one complete element, not a row.
  Reads return a zero-based vector. Writes accept arbitrary array bounds;
  order maps to channels 0 through C-1. Use an explicit result type when
  overload resolution needs it. Type, length, rank or bounds mismatch raises
  `OpenCV_Error`. No Ada array layout is assumed to match native storage.
* Two-dimensional access borrows only the active row. Higher ranks use a
  checked singleton slice and borrow exactly that element while its header
  lives. This costs a temporary header but honors non-contiguous strides.
  Assignment shares data, ROI writes affect the parent, and `Clone` and
  unmasked `Copy_To` can produce independent storage. No address escapes.
  `Create` does not promise initialization: write every value before use.
* `Bool_Access` uses Ada `Boolean` but reads the **byte** before constructing
  the value. Only `00` and `01` are valid; `FF` raises `OpenCV_Error`. Do not
  treat an 8-bit OpenCV mask as a Boolean Mat. Native conversion of floating
  ±0 gave false and the nonzero probe values, including NaN, gave true.

### Numerical conversions

Use native `Mat.Convert_To` for numerical conversion. Identity, unscaled
storage, raw access and copies do not pass 64-bit values through `Scalar` or
`Float64`. Tests include `2**63 + 1`, `-(2**53 + 1)`, signed extrema and
`2**64 - 1`; unscaled UInt64 → Int64 preserved `9007199254740993`.
This is **not** an exactness guarantee for scaling, floating destinations,
out-of-range conversion or a reduction returning `Scalar`.

The independent probes measured the following CPU `convertTo` behavior from
binary32. These are observations for the pinned builds, not replacement
algorithms or a promise about other backends.

| Input (hex is a binary32 word) | BF16 (5.0 and 5.1) | FN (5.1) | FNUZ (5.1) |
| --- | --- | --- | --- |
| +0 / -0 | `0000` / `8000` | `00` / `80` | `00` / `00` |
| `00010000` | `0001` | `00` | `00` |
| `3f808000` (1.00390625) | `3f81` | `38` | `40` |
| `3f880000` / `3f980000` | `3f88` / `3f98` | `38` / `3a` | `40` / `42` |
| `3b000000` | `3b00` | `01` | `02` |
| Largest finite / +infinity | `7f7f` / `7f80` | `7e` / `7e` | `7f` / `7f` |
| `7fc10000` / `7f800001` | `7fc1` / `7f80` | `7f` / `7f` | `80` / `80` |

BFloat16 is sign/exponent/fraction 1/8/7. The first midpoint above one
rounded upward, not to even. A NaN with its only payload bit in the discarded
half became infinity. Raw storage, unlike numeric conversion, preserves that
distinction. FP8 uses 1/4/3, ties to even and no infinities. FN has bias 7,
signed zeros, maximum 448 and NaNs `7f`/`ff`; FNUZ has bias 8, one zero,
maximum 240 and NaN `80`. The Ada suite round-trips all 256 bytes for each.

## Measured operation matrix

F = fully supported for the specified storage cases; L = native operation
worked for the stated samples, with numerical or coverage limits; U = depth
unavailable; N = OpenCV rejected the tested operation; B = not bound for
these depths. The last five columns apply only when the depth exists.

| Depth | 4.1 | 4.6 | 4.10 | 5.0 | 5.1 | Convert | + − × ÷ | sum / mean | reduce SUM→64F | sparse typed access |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| BFloat16 | U | U | U | F | F | L | L | L / L | N | B |
| Bool | U | U | U | F | F | L | N | L / N | N | B |
| UInt64 | U | U | U | F | F | L | L | L / L | N | B |
| Int64 | U | U | U | F | F | L | L | L / L | N | B |
| UInt32 | U | U | U | F | F | L | L | L / L | N | B |
| Float8_E4M3FN | U | U | U | U | F | L | N | N / N | N | B |
| Float8_E4M3FNUZ | U | U | U | U | F | L | N | N / N | N | B |

F covers dense allocation, shape, sizes, scalar and interleaved C3 storage,
2-D Regions, strided 3-D slices, assignment, clone, copy and identity
conversion. The [native reference](../tests/probes/depth_native.cpp) does
not include the shim. It checks both directions of conversion for the value
one against all 13/15 assigned depths, including non-contiguous input. It
checks `add`, `subtract`, `multiply`, `divide`, `sum`, `mean`, and axis-0
`reduce` to binary64 on 3×11 single-channel ones. `+` in probe output means
the sampled result matched, `-` a native exception, `!` a mismatch. No `!`
was observed. These columns are **native measurements**; the Ada suite
additionally checks ordinary addition or explicit rejection and native
conversion. They are not evidence for all input domains or modes.

Ada rejects Bool/FP8 in shared binary arithmetic checks, weighted addition
and bitwise NOT. Scalar arithmetic and arg reductions retain their narrower
legacy domains. Unavailable sparse construction and conversion are rejected
in Ada. Other native exceptions follow the usual `OpenCV_Error` boundary.
Backlog: dedicated fixed Vec/row/external-buffer packages, temporary N-D
selected views, sparse and accelerator qualification, scaled and masked
arithmetic, other reductions, overflow and exceptional arithmetic, and
backend-specific behavior. No substitute kernels were added.

## Example

Compiled and run with GNAT 16.1 against 4.1 (guarded), 5.0 and 5.1:

```ada
with OpenCV; use OpenCV;
with OpenCV.Core; use OpenCV.Core;
with OpenCV.Core.UInt64_Access;
with OpenCV.Core.BFloat16_Access;
with OpenCV.Core.Float32_Access;

procedure Depth_Example is
   use type UInt64_Access.Channel_Array;
begin
   if Is_Depth_Available (UInt64) then
      declare
         A : Mat := Create (Dimension_Array'(2, 3, 4), (UInt64, 3));
         V : constant UInt64_Access.Channel_Array :=
           (0, 9_007_199_254_740_993, UInt64_Value'Last);
         F : Mat := Create (1, 1, (Float32, 1));
      begin
         UInt64_Access.Set (A, (1, 2, 3), V);
         if UInt64_Access.Get (A, (1, 2, 3)) /= V then
            raise Program_Error;
         end if;
         Float32_Access.Set (F, 0, 0, 1.00390625);
         if BFloat16_Access.Get (F.Convert_To (BFloat16), 0, 0) /= 16#3F81# then
            raise Program_Error;
         end if;
      end;
   end if;
end Depth_Example;
```

Additional compiled examples: [installed UInt64](../tests/installed_mat_consumer.adb)
and [external Alire Boolean](../tests/alire_consumer_main.adb).

## Compatibility checks

### ABI and layout

The baseline C header blob is `84b0cff232e4dd19519343504cfe554912969684`.
The only header additions are seven `int32_t` ID macros. No new function,
record, handle, ownership transfer or linker dependency. The baseline and
candidate each export **626** distinct `opencv_core_*` C symbols. The
sorted, newline-terminated inventories compare byte for byte, SHA-256
`ff5acdb7a99277bb6d5177f08a4340c3e8cff1d39713609f2608e1944f3f35a3`.
Reproduce the inventory from each clean build with:

```sh
nm -g --defined-only lib/libopencv_core_shim.a |
  awk '$3 ~ /^opencv_core_/ {print $3}' | LC_ALL=C sort -u
```

GNAT 16.1 measurements on both trees: `Depth_Type'Object_Size` 8 bits,
alignment 1, `Mat_Type'Size` and `Object_Size` 64 bits, alignment 4, field
offsets 0 and 4 bytes. Old literal positions and `Enum_Rep` match exactly.
Extending an enumeration necessarily increases the minimum packed value
width (3 to 4 bits); rebuild Ada clients, especially exhaustive `case`
statements and application-defined packed arrays. No packed native type is
exposed. The only production `Depth_Type'Pos`/`'Val` uses were three sparse
encoders and one decoder, now using explicit mappings. The two remaining
`'Pos` uses in scalar-mode tests send only original IDs 0–6 to an independent
oracle, not packed OpenCV flags. The legacy geometry sweep still exercises
the original eight depths; new cases have their own version-aware suite.

The typed accessors operate on native-width integers at the addressed channel,
not the low-address bytes of a larger word. Clang 19.1.7 freestanding C11
record layout dumps for x86-64, AArch64 and big-endian s390x matched their
baselines (ignoring anonymous source paths). Both headers have the existing
`-Wvisibility` diagnostic for `struct opencv_core_scalar` at line 74. No
big-endian Ada/OpenCV runtime was available; the cross-check is compile-only.

**Validation boundary:** the C++ depth switches translate ABI identifiers;
the changed channel bounds protect the packed type field in sparse, UMat,
Mat, external view and reshape paths. The ABI-safety comments identify the
wrap/truncation hazard. No public semantic validation is duplicated in the
C++ shim.

### Reproduction and controls

Runs used detached clones, CPU- and memory-limited user services, and the
five repository CI images. GNAT 16.1.0 / GPRbuild 26.0.1 via Alire 2.1.1;
GNAT 12.2.0 with the repository's Debian 12 GPR configuration and AUnit 26.
The 4.1 and 4.6 runtime images are Debian 12, the later ones Debian 13.
Running GNAT 12 on Debian 13 does not imply the Debian 13 native libraries
run on Debian 12. No change to the library manifest or runtime dependencies.

For GNAT 16, build from the root with `alr -C tests -n build -- -j4` and
run `OPENCV_CORE_CI=1 tests/bin/tests`. The all-release run uses a fresh
clone and `alr -C tests -n build --profiles='*=release' -- -f -j4 -cargs:C++ -O3`.
For explicit profile changes use `alr -C tests -n exec -- gprbuild -f -j4 -p
-P tests.gpr -cargs:Ada -O0 -gnatVa -cargs:C++ -O0` or the corresponding
`-O2` switches. The `-f` matters: do not reuse objects solely because the
project and filenames match. Development configuration itself can include
`-gnatVa`; an optimized development build is not an all-release build.

The first implementation exposed two test assumptions. A changed channel
diagnostic broke two raw N-D rejection tests; the original prefix is restored
with the actual native range. Raw conversion controls used ID 8 as invalid,
which no longer holds on 5.x. They now exercise the first unavailable ID
(8, 13 or 15), -1 and the signed maximum and still verify destination
preservation. No skip or exception suppression was added for legacy failures.

The separate [shim probe](../tests/probes/depth_shim.cpp) exercises the real
production translation unit, including rejected IDs, output initialization,
channel bounds, size and depth metadata, row/continuous borrowing and
unscaled identity copies. Both probes passed on all five versions with
ASan/UBSan and leak detection. These runs instrumented the probes and shim,
not the prebuilt OpenCV libraries or Ada runtime. With `pc` set to `opencv4`
or `opencv5` in the matching environment:

```sh
flags='-std=c++17 -O1 -no-pie -fno-omit-frame-pointer -fsanitize=address,undefined -Wall -Wextra -Werror'
export UBSAN_OPTIONS=halt_on_error=1 ASAN_OPTIONS=detect_leaks=1:halt_on_error=1
g++ $flags $(pkg-config --cflags "$pc") tests/probes/depth_native.cpp -lopencv_core -o /tmp/depth-native
/tmp/depth-native
g++ $flags -Icpp $(pkg-config --cflags "$pc") tests/probes/depth_shim.cpp cpp/opencv_core_shim.cpp -lopencv_core -o /tmp/depth-shim
/tmp/depth-shim
```

### Independent consumers

The normal clean Alire consumer passed isolation on Debian-packaged 4.6
and 4.10 and with the 5.0 and 5.1 upstream installations selected via
pkg-config. As for the previous 5.1 qualification, Alire on the host reports
Debian's `opencv=4.10.0` system dependency; actual `.so.500` and `.so.501`
linkage and runtime versions were verified independently. The 4.1 binary
also ran and printed `OpenCV 4.1.0` and `PASS core consumer`, but the
isolation verifier reads the dotted `.so.4.1` as `4` and rejects it on
both the baseline and candidate. **4.1 isolation is not certified.**

The upstream-only 4.1/5.0/5.1 containers cannot resolve the independent
Alire consumer's distribution `opencv` dependency; `alr with` reports
`missing` and applies no changes. The 4.10 image lacks Python for the final
isolation verification. These failures were reproduced from the exact main
control before using the host environment. No verifier was relaxed.

### Audit and documentation gates

* `scripts/audit_core_api.py --allow-incomplete` and
  `scripts/check_core_portable_scope.py` passed. Only the 66 moved start/end
  pairs were relinked in the historical inventory; the excerpts and their
  digests are unchanged. The 101-test offline validator run passed with one
  optional fixture skip; the separate pinned parser run passed all 35 tests.
* The strict completion and `--check-discovery` gates remain blocked. Their
  full outputs match the main control byte-for-byte (SHA-256 respectively
  `615033c76c5041afe3cc8495ed6332a7ab107baefc02f8b95cf118f906d0d10f` and
  `3d48be69af79017754e192f10fd43ef0d5817e2653f3d1a7c3eee09e94f51a15`).
  The legacy discovery snapshot is not a 5.1 coverage certificate. This
  feature does not close the repository's outstanding discovery decisions.
* The host AMD OpenCL compiler also emitted the same missing
  `opencl-c-base.h` diagnostic on main (2,066/2,066 tests passed). No GPU
  support is inferred. Controlled Ada wrappers and native memory access are
  not a SPARK proof target; no formal proof is claimed.
* **Publication blocker, new:** the official `scripts/generate_docs.sh`
  pipeline with GNATdoc 26.0.0 and the authenticated 0.1.10 enhancer wheel
  produced **0 native warnings, delta +0/-0**. The main control completed
  local verification. The candidate stopped at the mandatory
  staging check `public source inventory changed`: 203 public specs / 168
  bodies versus 195 / 167 authorized. The reviewed body, source, example
  and publication inventories require successor qualification. Downstream
  gates were not run past this failure, no pins were bypassed, and no site
  was deployed. Keep the PR in draft.

### Build and test matrix

Each release was checked at runtime. Image IDs below are
the local Podman image IDs, not upstream release digests.

| OpenCV | Image ID |
| --- | --- |
| 4.1.0 | `e26c7c535a63590bc5ea8086f6d31344e21a8611f99f9a0f2554875111a17b24` |
| 4.6.0 | `af55b8aa2153dff6e60ad59ff3b50700af4f5a276af61aedbacfe384d7da4050` |
| 4.10.0 | `f0b0f5e9ac70d05c71410e6bdafa7d14b7c348ce2372ee8dc0c5f5420d9753a7` |
| 5.0.0 | `1f24da889143a75ab0002cead27ff7ef90f554e0b009a173dd9daecf5497cff5` |
| 5.1.0 | `71600a9ee9a77fcdd077258525d71dd2818d954c64453bb90c57f24e3a7d9c7f` |

The default GNAT 16 run builds the library as a dependency of the tests.
The explicit `-O2` run follows the installed consumer build and inherits
development validity checks. The comparison control explicitly uses
`--profiles='*=development'` and `-O2`. For GNAT 12 the 4.6 lane uses
the native Debian 12 prerequisites image; other lanes use that image's
GNAT and GPRbuild tools inside the corresponding native OpenCV image.

| Full AUnit run | 4.1 | 4.6 | 4.10 | 5.0 | 5.1 |
| --- | --- | --- | --- | --- | --- |
| GNAT 16 default | pass | pass | pass | pass | pass |
| GNAT 16 all-release `-O3` | pass | pass | pass | pass | pass |
| GNAT 12 default | pass | pass | pass | pass | pass |
| GNAT 12 `-O2` | pass | pass | pass | pass | pass |
| GNAT 16 `-O0 -gnatVa` | V | V | V | V | V |
| GNAT 16 development `-O2` with `-gnatVa` | V | V | V | V | V |
| GNAT 12 `-O0 -gnatVa` | V | V | V | V | V |

Pass means 2,076/2,076 with no failures or errors; the ten new tests include
version-gated cases, **not** execution of unavailable native operations on
4.x. GNAT 16 layout controls passed at both configured optimization levels.
Installed and relocated consumers passed for both compiler families across
the matrix, as did the 626-name export comparison. The covered 4.x releases
reject every extended depth; 5.0 rejects both FP8 depths.

**V is not a green run.** In each of the 15 comparisons, the candidate
passed 2,066/2,076 vs main 2,056/2,066. Zero assertion failures, ten errors
on both sides, identical test names, exception classes and source locations.
None of the added cases failed. Each profile was freshly built or force
compiled. No new compiler warning was found in the builds.

The ten historical `-gnatVa` errors are `Constraint_Error` on special
floating data in: Magnitude Phase special classifications; Polar special
classifications; Mat Float16 Minimum and Maximum special C3; N-D extrema
native floating specials; Sparse non-finite extrema; Sparse one-sided
extrema boundaries; UMat Float16 min max special values; UMat sqrt special
values; Compat 5.1 Abs_Diff values unchanged; and Compat 5.1 UMat Sqrt
negative CPU route. Compare `ERROR` lines with their following exception
and location after removing only the changing ordinal/total prefix. The
5.1 GNAT 16 control summary (`grep -A2 '^ERROR '` with that normalization)
has SHA-256 `ad2af1f62c4784b9b89199357a3d6ebb2d750d8b6903244727282c1862634407`.