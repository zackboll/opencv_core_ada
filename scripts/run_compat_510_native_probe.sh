#!/bin/sh
# CORE-COMPAT-510-001: build and run the independent native OpenCV probe
# (no production shim) against the pkg-config-resolved OpenCV, and record the
# results. Usage: run_compat_510_native_probe.sh [OUTPUT_FILE]
set -eu
root=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
package=
for candidate in opencv5 opencv4; do
    if pkg-config --exists "$candidate"; then package=$candidate; break; fi
done
test -n "$package"
out="$root/tests/probes/obj-compat-510"
mkdir -p "$out"
cxx=${CXX:-c++}
flags=$(pkg-config --cflags "$package")
libdir=$(pkg-config --variable=libdir "$package")
echo "pkg-config $package=$(pkg-config --modversion "$package") libdir=$libdir"
# Intentional splitting of compiler/pkg-config switches.
# shellcheck disable=SC2086
"$cxx" -std=c++17 -O1 -g -Wall -Wextra -Werror $flags \
    "$root/tests/probes/compat_510_native_probe.cpp" \
    -L"$libdir" -Wl,-rpath,"$libdir" -lopencv_core -o "$out/probe"
case "$(uname -s)" in
    Darwin) otool -L "$out/probe" | grep opencv_core ;;
    *) ldd "$out/probe" | grep opencv_core ;;
esac
report=${1:-/dev/stdout}
: > "$out/report.txt"
(cd /; "$out/probe" info) >> "$out/report.txt"
# One case per process so a native crash is recorded, not fatal.
# Configurations: optimized x OpenCL. OpenCL is only reported as tested
# when the probe confirms cv::ocl::useOpenCL() after the request.
for optimized in 1 0; do
    for opencl in 0 1; do
        index=0
        while :; do
            set +e
            result=$(cd /; "$out/probe" "$optimized" "$opencl" "$index" 2>&1)
            status=$?
            set -e
            case "$result" in
                *"end|"*) break ;;
                skip*) printf '%s\n' "$result" >> "$out/report.txt"; break ;;
            esac
            if [ "$status" -ne 0 ]; then
                name=$(printf '%s\n' "$result" | sed -n 's/^begin|[0-9]*|//p')
                printf '%s|optimized=%s opencl_requested=%s|crash exit=%s\n' \
                    "$name" "$optimized" "$opencl" "$status" >> "$out/report.txt"
            else
                printf '%s\n' "$result" | grep -v '^begin|' >> "$out/report.txt"
            fi
            index=$((index + 1))
        done
    done
done
cat "$out/report.txt" > "$report"
if grep -q '|crash exit=' "$out/report.txt"; then
    echo "native crashes recorded:" >&2
    grep '|crash exit=' "$out/report.txt" >&2
fi
