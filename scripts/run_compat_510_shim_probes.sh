#!/bin/sh
# CORE-COMPAT-510-001 actual-shim parity controls, native and ASan/UBSan,
# against the pkg-config-resolved OpenCV. Follows run_runtime_identity_probes.sh.
set -eu
root=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
package=
for candidate in opencv5 opencv4; do
    if pkg-config --exists "$candidate"; then package=$candidate; break; fi
done
test -n "$package"
out="$root/tests/probes/obj-compat-510-shim"
mkdir -p "$out"
cxx=${CXX:-g++}
flags=$(pkg-config --cflags "$package")
libdir=$(pkg-config --variable=libdir "$package")
leaks=1
lifetime_link=
case "$(uname -s)" in
    Darwin)
        flags="$flags -Wno-error=c11-extensions"
        leaks=0
        echo 'Apple LeakSanitizer unsupported; ASan/UBSan enabled'
        # Preserve the previously qualified Apple ASan/TBB allocator lifetime.
        core_lib=$libdir/libopencv_core.dylib
        if otool -L "$core_lib" | grep -q libtbb; then
            allocator=$(brew --prefix tbb)/lib/libtbbmalloc.dylib
            test -f "$allocator"
            lifetime_link="-Wl,-needed_library,$allocator"
        fi
        ;;
esac
echo "pkg-config $package=$(pkg-config --modversion "$package") libdir=$libdir"
for mode in native sanitized; do
    sanitizers=
    if [ "$mode" = sanitized ]; then
        sanitizers='-fsanitize=address,undefined -fno-omit-frame-pointer'
    fi
    # Intentional splitting of compiler/pkg-config switches.
    # shellcheck disable=SC2086
    "$cxx" -std=c++17 -O1 -g -Wall -Wextra -Wpedantic -Werror \
        $flags $sanitizers "$root/tests/probes/compat_510_shim_probe.cpp" \
        -L"$libdir" -Wl,-rpath,"$libdir" -lopencv_core $lifetime_link \
        -o "$out/$mode"
    # Execute outside the checkout; no runtime source-tree or cwd dependency.
    # CPU pass: OpenCL disabled before device initialization, full leak
    # checking of the shim and OpenCV.
    (cd /; ASAN_OPTIONS=detect_leaks=$leaks:halt_on_error=1 \
        UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 "$out/$mode")
    # OpenCL pass: ASan/UBSan memory errors still halt. Leak reporting is
    # off only here because GPU vendor runtimes (observed: AMD ROCm libhsa,
    # libamd_comgr, libamdocl64) retain allocations at process exit with no
    # shim or OpenCV frames; the CPU pass above is the leak gate.
    (cd /; ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 \
        UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
        "$out/$mode" opencl)
done
