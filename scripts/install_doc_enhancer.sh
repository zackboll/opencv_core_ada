#!/bin/sh
# Released wheel only; documentation dependencies never enter the Alire crate.
set -eu
root=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
cd "$root"
python=${DOC_BOOTSTRAP_PYTHON:-python3}
"$python" -c 'import sys; assert sys.version_info[:2] in ((3,11),(3,12),(3,13)), "supported documentation Python required"'
mkdir -p .doc-tools/enhancer-release
release="$root/.doc-tools/enhancer-release"
# CORE-DEPTH-001-R1: official v0.1.11 (annotated tag bc043f2ed428f44983b2f39e8b21890abdc289f9).
# The v0.1.10 identities remain recorded in docs/core-doc-source-001.md, and the
# v0.1.5 identities in docs/verified-examples/README.md.
base=https://github.com/zackboll/ada-gnatdoc-enhancer/releases/download/v0.1.11
wheel=ada_gnatdoc_enhancer-0.1.11-py3-none-any.whl
for asset in "$wheel" SHA256SUMS release-provenance.json; do
    curl --fail --location --output "$release/$asset" "$base/$asset"
done
test "$(sha256sum "$release/SHA256SUMS" | cut -d ' ' -f 1)" = 46916e0d07ab34bebf53e11b108ebd691fced3d13474d79ce8b023bc55d7d96a
(cd "$release" && sha256sum --check --ignore-missing SHA256SUMS)
test "$(sha256sum "$release/release-provenance.json" | cut -d ' ' -f 1)" = 7643a9ac456547ce78d952f0a9c478029d55bed8125b0ac465a157e34b36f1bb
test "$(sha256sum "$release/$wheel" | cut -d ' ' -f 1)" = ebe60b3edc7caa1491f58411847633c28dfe8649cb04e271646239f6241d1f1b
"$python" -c 'import json,sys; from pathlib import Path; d=json.loads(Path(sys.argv[1]).read_text()); assert d["release_version"] == "0.1.11" and d["expected_source_commit"] == "fab97ae8fa546f82cdf2fe3b0e4b59b89f1b0c8e" and d["expected_source_tree"] == "5df2841f4abdf8242dfcd07dc9835862c367c69b"' "$release/release-provenance.json"
"$python" -m venv .doc-tools/enhancer
.doc-tools/enhancer/bin/python -m pip install --no-index --force-reinstall --no-deps "$release/$wheel"
.doc-tools/enhancer/bin/python -m pip install -r docs/requirements.txt
test "$(.doc-tools/enhancer/bin/gnatdoc-enhancer --version)" = 0.1.11
.doc-tools/enhancer/bin/python -c 'from importlib.metadata import distribution; import json; d=distribution("ada-gnatdoc-enhancer"); assert d.version == "0.1.11"; u=json.loads(d.read_text("direct_url.json")); assert not u.get("dir_info") and u["url"].endswith("/ada_gnatdoc_enhancer-0.1.11-py3-none-any.whl"); assert u.get("archive_info", {}).get("hashes", {}).get("sha256") == "ebe60b3edc7caa1491f58411847633c28dfe8649cb04e271646239f6241d1f1b"'