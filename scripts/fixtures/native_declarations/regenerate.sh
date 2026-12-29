#!/bin/sh
# Compile the fixture, then document it with the pinned GNATdoc 26.0.0.
# usage: regenerate.sh OUTPUT_DIRECTORY      (run inside an Alire environment)
# Commit OUTPUT_DIRECTORY/native only after review; see README.md.
set -eu
here=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
root=$(CDPATH='' cd -- "$here/../../.." && pwd)
out=$1
gnatdoc=${GNATDOC_PREFIX:-"$root/.doc-tools/gnatdoc-26.0.0"}/bin/gnatdoc
test ! -e "$out" || { echo "error: $out exists" >&2; exit 1; }
mkdir -p "$out/native/api"
gprbuild -q -p -P "$here/fixture.gpr" "-XFIXTURE_OBJ=$out/obj"
"$gnatdoc" -P "$here/fixture.gpr" "-XFIXTURE_OBJ=$out/obj" --backend html \
    --generate public --style leading --warnings -O "$out/native/api" \
    > "$out/native/gnatdoc.log" 2>&1
mkdir "$out/native/ali"
cp "$out"/obj/*.ali "$out/native/ali/"
