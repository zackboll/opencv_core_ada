#!/bin/sh
# CORE-COMPAT-510-001: clean external Alire consumer of the candidate crate.
#
# Creates a fresh binary crate outside this checkout, depends on opencv_core
# through a path pin to an exported (git archive) snapshot of the candidate,
# lets normal Alire resolution satisfy the opencv system dependency (Homebrew
# on macOS, the distribution package on Linux), builds and runs representative
# operations including the 5.1 compatibility contracts, and verifies that the
# consumer's resolved environment, build and executable do not reference the
# development checkout. No Alire release or index change is made.
# Usage: qualify_alire_consumer.sh EVIDENCE_DIR
#
# R1: isolation is decided by scripts/verify_alire_consumer_isolation.py from
# retained evidence (Alire solution, resolved GPR tree, generated OpenCV
# install configuration, loader evidence, run output, environment), not by a
# textual search of the whole environment. Runner metadata that merely names
# the checkout (GITHUB_WORKSPACE, PWD, `_`) is recorded, not rejected.
# The Alire executable is copied outside the checkout before use, so PATH
# never needs a checkout tool directory. Every Alire and loader command must
# succeed; nothing is masked.
# Usage: qualify_alire_consumer.sh EVIDENCE_DIR [EXPECTED_OPENCV_VERSION]
# EXPECTED_OPENCV_VERSION defaults to pkg-config's opencv5/opencv4 version.
#
# R2: the verifier compares filesystem identities, so the toolchain roots
# derived here from `command -v gnat gprbuild` match GPRinspect's spelling of
# the same directories on case-insensitive volumes. Roots are de-duplicated,
# the consumer's Alire executable is passed for PATH checks and the work
# directory is recorded. Optional environment:
#   CORE_CONSUMER_PROHIBITED  colon-separated further checkouts the consumer
#                             must not reference (e.g. the development tree
#                             when this script runs from a disposable clone).
#   CORE_CONSUMER_WITHDRAW_CHECKOUT=1  rename this checkout aside after the
#                             snapshot is exported, so init, resolution,
#                             build, inspection and the run happen with the
#                             source tree unavailable; it is restored (same
#                             inode) before verification. Use only in a
#                             disposable or CI checkout.
set -eu
root=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd -P)
evidence=${1:?evidence directory required}
mkdir -p "$evidence"
evidence=$(CDPATH='' cd -- "$evidence" && pwd -P)
case "$evidence" in
    "$root"|"$root"/*)
        echo "error: evidence directory must be outside the checkout" >&2
        exit 1 ;;
esac
work=$(mktemp -d "${TMPDIR:-/tmp}/core-alire-consumer.XXXXXXXX")
work=$(CDPATH='' cd -- "$work" && pwd -P)
case "$work" in
    "$root"|"$root"/*)
        echo "error: consumer work directory must be outside the checkout" >&2
        exit 1 ;;
esac
echo "Alire consumer work: $work evidence: $evidence checkout: $root"

# Alire executable outside the checkout (CI installs it beneath the
# workspace). The copy is byte-identical; record both identities.
source_alr=$(command -v alr)
mkdir "$work/tools"
cp "$source_alr" "$work/tools/alr"
chmod 0755 "$work/tools/alr"
cmp "$source_alr" "$work/tools/alr"
# Tools must not resolve from the checkout: drop checkout PATH entries (the
# verifier still rejects any that reappear) and record what was removed.
consumer_path=$work/tools
removed=
old_ifs=$IFS
IFS=:
for entry in $PATH; do
    case "$entry" in
        "$root"|"$root"/*) removed="$removed $entry" ;;
        '') ;;
        *) consumer_path="$consumer_path:$entry" ;;
    esac
done
IFS=$old_ifs
PATH=$consumer_path
export PATH
test "$(command -v alr)" = "$work/tools/alr"
{
    echo "source_alr=$source_alr"
    echo "consumer_alr=$work/tools/alr"
    echo "removed_checkout_path_entries=${removed# }"
    alr version
} > "$evidence/alire.txt"
cat "$evidence/alire.txt"

expected=${2:-$(pkg-config --modversion opencv5 2>/dev/null ||
                pkg-config --modversion opencv4)}
echo "expected OpenCV $expected" | tee "$evidence/expected-opencv.txt"

# Candidate snapshot: exactly the committed source tree, no build products.
git -C "$root" rev-parse HEAD 'HEAD^{tree}' > "$evidence/candidate.txt"
mkdir "$work/opencv_core"
git -C "$root" archive HEAD | tar -x -C "$work/opencv_core"
echo "$work" > "$evidence/work.txt"

withdrawn=
restore_checkout() {
    if [ -n "$withdrawn" ]; then
        if [ -e "$root" ]; then
            echo "error: $root was recreated while withdrawn; left at $withdrawn" >&2
            exit 1
        fi
        mv "$withdrawn" "$root"
        withdrawn=
        echo "restored checkout $root" | tee -a "$evidence/withdrawal.txt"
    fi
}
if [ "${CORE_CONSUMER_WITHDRAW_CHECKOUT:-0}" = 1 ]; then
    withdrawn="$root.withdrawn.$$"
    test ! -e "$withdrawn"
    trap 'restore_checkout' EXIT
    trap 'exit 1' HUP INT TERM
    mv "$root" "$withdrawn"
    test ! -e "$root"
    echo "withdrew checkout $root (unavailable during resolution, build and run)" |
        tee "$evidence/withdrawal.txt"
fi

cd "$work"
alr -n init --bin core_consumer > "$evidence/init.log" 2>&1
cd core_consumer
alr -n with opencv_core --use="$work/opencv_core" > "$evidence/with.log" 2>&1
cp "$work/opencv_core/tests/alire_consumer_main.adb" src/core_consumer.adb
# Normal resolution only; the verifier rejects missing/forbidden/external.
alr -n show --solve > "$evidence/solution.txt" 2>&1
cat "$evidence/solution.txt"
alr -n build > "$evidence/build.log" 2>&1 || { cat "$evidence/build.log"; exit 1; }
alr -n exec -- printenv > "$evidence/environment.txt"
alr -n exec -- gprinspect -P core_consumer.gpr -r --attributes \
    --display=json-compact > "$evidence/gprinspect.json"
cp "$work/opencv_core/config/opencv_core_install.gpr" "$evidence/"
toolchains=$(alr -n exec -- sh -c \
    'for tool in gnat gprbuild; do dirname "$(dirname "$(command -v "$tool")")"; done' |
    sort -u)
printf '%s\n' "$toolchains" > "$evidence/toolchains.txt"

# Run with no access to the development checkout: from /, with a minimal
# environment carrying only the loader path the consumer itself needs.
bin=$work/core_consumer/bin/core_consumer
(cd / && env -i PATH=/usr/bin:/bin HOME="$work" "$bin") | tee "$evidence/run.log"

case "$(uname -s)" in
    Darwin)
        # The macOS production shim is a dylib; require it as before.
        shim=$(find "$work/opencv_core/lib" -name 'libopencv_core_shim*.dylib' | head -1)
        test -n "$shim"
        {
            otool -L "$bin"
            otool -l "$bin" | awk '/cmd LC_RPATH/ { getline; getline; print }'
            otool -L "$shim"
        } > "$evidence/linkage.txt" ;;
    *)
        shim=$(find "$work/opencv_core/lib" -name 'libopencv_core_shim*.so*' | head -1)
        # "PATH:" headers let the verifier resolve $ORIGIN entries.
        {
            echo "$bin:"
            (cd / && env -i "$(command -v ldd)" "$bin")
            readelf -d "$bin" | grep -E 'NEEDED|RPATH|RUNPATH'
            if [ -n "$shim" ]; then
                echo "$shim:"
                (cd / && env -i "$(command -v ldd)" "$shim")
                readelf -d "$shim" | grep -E 'NEEDED|RPATH|RUNPATH'
            fi
        } > "$evidence/linkage.txt" ;;
esac
cat "$evidence/linkage.txt"

restore_checkout
set --
for toolchain in $toolchains; do set -- "$@" --toolchain "$toolchain"; done
IFS=:
for prohibited in ${CORE_CONSUMER_PROHIBITED:-}; do
    if [ -n "$prohibited" ]; then set -- "$@" --checkout "$prohibited"; fi
done
IFS=$old_ifs
python3 "$work/opencv_core/scripts/verify_alire_consumer_isolation.py" \
    --evidence "$evidence" --checkout "$root" --work "$work" \
    --alire "$work/tools/alr" --opencv-version "$expected" "$@"
echo "PASS clean external Alire consumer"
