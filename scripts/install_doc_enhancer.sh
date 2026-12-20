#!/bin/sh
# Released wheel only; documentation dependencies never enter the Alire crate.
set -eu
root=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
cd "$root"
python=${DOC_BOOTSTRAP_PYTHON:-python3}
"$python" -c 'import sys; assert sys.version_info[:2] in ((3,11),(3,12),(3,13)), "supported documentation Python required"'
mkdir -p .doc-tools/enhancer-release
release="$root/.doc-tools/enhancer-release"
# CORE-DOC-SOURCE-001-R1: official v0.1.10 (annotated tag e4f686ba80b6514e62de655d40756258643b2dcd),
# which includes SOURCE-RETURN-001 (PR #53). Historical v0.1.5 identities remain
# recorded in docs/verified-examples/README.md and the qualification records.
base=https://github.com/zackboll/ada-gnatdoc-enhancer/releases/download/v0.1.10
wheel=ada_gnatdoc_enhancer-0.1.10-py3-none-any.whl
for asset in "$wheel" SHA256SUMS release-provenance.json; do
    curl --fail --location --output "$release/$asset" "$base/$asset"
done
test "$(sha256sum "$release/SHA256SUMS" | cut -d ' ' -f 1)" = ae1f0ae7a5b0de8c55e09686190102717542e5ab92101e50cb46d956e2c5ee66
(cd "$release" && sha256sum --check --ignore-missing SHA256SUMS)
test "$(sha256sum "$release/release-provenance.json" | cut -d ' ' -f 1)" = 85b317c2d7f08b2a1d5c0b51154550684bf60e43b6a1d714426696ad0d59d28d
test "$(sha256sum "$release/$wheel" | cut -d ' ' -f 1)" = a330ad5f13ebef89032af80ea6ce170caf4ce78ea0e845e32d4659807ec1c553
"$python" -c 'import json,sys; from pathlib import Path; d=json.loads(Path(sys.argv[1]).read_text()); assert d["release_version"] == "0.1.10" and d["expected_source_commit"] == "9dbc8bc91a0f916d033c62a5f2e106bf44036e2a" and d["expected_source_tree"] == "75b4918e6a66670fd7ce1181ed208ca6f93043b9"' "$release/release-provenance.json"
"$python" -m venv .doc-tools/enhancer
.doc-tools/enhancer/bin/python -m pip install --no-index --force-reinstall --no-deps "$release/$wheel"
.doc-tools/enhancer/bin/python -m pip install -r docs/requirements.txt
test "$(.doc-tools/enhancer/bin/gnatdoc-enhancer --version)" = 0.1.10
.doc-tools/enhancer/bin/python -c 'from importlib.metadata import distribution; import json; d=distribution("ada-gnatdoc-enhancer"); assert d.version == "0.1.10"; u=json.loads(d.read_text("direct_url.json")); assert not u.get("dir_info") and u["url"].endswith("/ada_gnatdoc_enhancer-0.1.10-py3-none-any.whl"); assert u.get("archive_info", {}).get("hashes", {}).get("sha256") == "a330ad5f13ebef89032af80ea6ce170caf4ce78ea0e845e32d4659807ec1c553"'