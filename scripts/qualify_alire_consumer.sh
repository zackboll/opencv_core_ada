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
set -eu
root=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
evidence=${1:?evidence directory required}
mkdir -p "$evidence"
evidence=$(CDPATH='' cd -- "$evidence" && pwd -P)
work=$(mktemp -d "${TMPDIR:-/tmp}/core-alire-consumer.XXXXXXXX")
work=$(CDPATH='' cd -- "$work" && pwd -P)
echo "Alire consumer work: $work evidence: $evidence"

# Candidate snapshot: exactly the committed source tree, no build products.
git -C "$root" rev-parse HEAD 'HEAD^{tree}' > "$evidence/candidate.txt"
mkdir "$work/opencv_core"
git -C "$root" archive HEAD | tar -x -C "$work/opencv_core"

cd "$work"
alr -n init --bin core_consumer > "$evidence/init.log" 2>&1
cd core_consumer
alr -n with opencv_core --use="$work/opencv_core" > "$evidence/with.log" 2>&1
cp "$root/tests/alire_consumer_main.adb" src/core_consumer.adb
alr -n show --solve > "$evidence/solution.txt" 2>&1 || true
cat "$evidence/solution.txt"
grep -q 'opencv' "$evidence/solution.txt"
alr -n build > "$evidence/build.log" 2>&1 || { cat "$evidence/build.log"; exit 1; }
alr -n exec -- printenv > "$evidence/environment.txt"
bin=bin/core_consumer
(cd /; "$work/core_consumer/$bin") | tee "$evidence/run.log"
grep -q '^PASS core consumer' "$evidence/run.log"

# The consumer must use the exported snapshot, never the development checkout.
for file in "$evidence/solution.txt" "$evidence/build.log" \
            "$evidence/environment.txt"; do
    if grep -F "$root" "$file"; then
        echo "error: consumer references the development checkout ($file)" >&2
        exit 1
    fi
done
case "$(uname -s)" in
    Darwin)
        otool -L "$bin" > "$evidence/linkage.txt"
        shim=$(find "$work/opencv_core/lib" -name 'libopencv_core_shim*.dylib' | head -1)
        test -n "$shim"
        otool -L "$shim" >> "$evidence/linkage.txt" ;;
    *)
        ldd "$bin" > "$evidence/linkage.txt" || true ;;
esac
cat "$evidence/linkage.txt"
if grep -F "$root" "$evidence/linkage.txt"; then
    echo "error: consumer binary links into the development checkout" >&2
    exit 1
fi
echo "PASS clean external Alire consumer"
