#!/bin/sh
# CORE-QUAT-001: independent native quaternion probe (no shim) followed by
# the actual-shim C ABI parity probe, natively and under ASan/UBSan, against
# the pkg-config-resolved OpenCV. Follows run_compat_510_shim_probes.sh.
# Usage: run_quaternion_probes.sh [NATIVE_REPORT_FILE]
set -eu
root=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
package=
for candidate in opencv5 opencv4; do
    if pkg-config --exists "$candidate"; then package=$candidate; break; fi
done
test -n "$package"
out="$root/tests/probes/obj-quaternion"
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
# Independent native probe: installed OpenCV only.
# Intentional splitting of compiler/pkg-config switches.
# shellcheck disable=SC2086
"$cxx" -std=c++17 -O1 -g -Wall -Wextra -Werror $flags \
    "$root/tests/probes/quaternion_native_probe.cpp" \
    -L"$libdir" -Wl,-rpath,"$libdir" -lopencv_core -o "$out/native-probe"
report=${1:-/dev/stdout}
(cd /; "$out/native-probe") > "$out/native-report.txt"
cat "$out/native-report.txt" > "$report"
for mode in native sanitized; do
    sanitizers=
    if [ "$mode" = sanitized ]; then
        sanitizers='-fsanitize=address,undefined -fno-omit-frame-pointer'
    fi
    # shellcheck disable=SC2086
    "$cxx" -std=c++17 -O1 -g -Wall -Wextra -Wpedantic -Werror \
        $flags $sanitizers "$root/tests/probes/quaternion_shim_probe.cpp" \
        -L"$libdir" -Wl,-rpath,"$libdir" -lopencv_core $lifetime_link \
        -o "$out/shim-$mode"
    (cd /; ASAN_OPTIONS=detect_leaks=$leaks:halt_on_error=1 \
        UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 "$out/shim-$mode")
done
