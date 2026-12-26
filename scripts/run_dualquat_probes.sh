#!/bin/sh
# Independent native and actual-shim probes, including an instrumented build.
set -eu
root=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
package=opencv4
if pkg-config --exists opencv5; then package=opencv5; fi
flags=$(pkg-config --cflags "$package")
libdir=$(pkg-config --variable=libdir "$package")
cxx=${CXX:-g++}
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
leaks=1
no_pie=-no-pie
lifetime_link=
case "$(uname -s)" in
    Darwin)
        flags="$flags -Wno-error=c11-extensions"
        leaks=0
        no_pie=
        if otool -L "$libdir/libopencv_core.dylib" | grep -q libtbb; then
            allocator=$(brew --prefix tbb)/lib/libtbbmalloc.dylib
            test -f "$allocator"
            lifetime_link="-Wl,-needed_library,$allocator"
        fi
        ;;
    Linux) ;;
    *) no_pie= ;;
esac
for mode in native sanitized; do
    options=
    if [ "$mode" = sanitized ]; then
        options="-fsanitize=address,undefined -fno-omit-frame-pointer $no_pie"
    fi
    for probe in native shim; do
        # Intentional splitting of pkg-config and instrumentation flags.
        # shellcheck disable=SC2086
        "$cxx" -std=c++17 -O1 -g -Wall -Wextra -Wpedantic -Werror \
            $flags $options "$root/tests/probes/dualquat_${probe}_probe.cpp" \
            -L"$libdir" -Wl,-rpath,"$libdir" -lopencv_core $lifetime_link \
            -o "$work/probe"
        ASAN_OPTIONS=detect_leaks=$leaks:halt_on_error=1 \
            UBSAN_OPTIONS=halt_on_error=1 "$work/probe"
    done
done
