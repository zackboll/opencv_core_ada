#!/bin/sh
# Fails when a baseline C ABI export is missing from a shim.
# Usage: compare_abi_exports.sh BASELINE_LIST SHIM_OR_LIST [EXPORT_LIST]
#
# SHIM_OR_LIST is a static ELF shim archive (*.a), from which the opencv_core_*
# text symbols are extracted, or a list with one symbol per line. Both lists
# are sorted here under LC_ALL=C, so the order or locale they were recorded in
# cannot affect the result. EXPORT_LIST receives the sorted current exports.
#
# Exit status: 0 when nothing is missing, 1 when a baseline export is missing,
# 2 when an input is unusable or a tool fails.
set -eu
LC_ALL=C
export LC_ALL

fail() {
    echo "compare_abi_exports: $1" >&2
    exit 2
}

[ $# -ge 2 ] && [ $# -le 3 ] ||
    fail 'usage: BASELINE_LIST SHIM_OR_LIST [EXPORT_LIST]'
[ -r "$1" ] || fail "cannot read $1"
[ -r "$2" ] || fail "cannot read $2"

work=$(mktemp -d "${TMPDIR:-/tmp}/abi-exports.XXXXXX") || fail 'mktemp failed'
trap 'rm -rf "$work"' EXIT

case $2 in
    *.a)
        nm --defined-only "$2" > "$work/nm" || fail "nm failed on $2"
        awk '$2 == "T" && $3 ~ /^opencv_core_/ {print $3}' "$work/nm" \
            > "$work/raw" || fail 'awk failed'
        ;;
    *)
        cat "$2" > "$work/raw" || fail "cannot read $2"
        ;;
esac

sort -u "$1" > "$work/baseline" || fail 'sort failed'
sort -u "$work/raw" > "$work/current" || fail 'sort failed'
[ -s "$work/baseline" ] || fail 'baseline list is empty'
[ -s "$work/current" ] || fail 'export list is empty'

comm -23 "$work/baseline" "$work/current" > "$work/missing" ||
    fail 'comm failed'
comm -13 "$work/baseline" "$work/current" > "$work/added" || fail 'comm failed'

[ $# -lt 3 ] || cp "$work/current" "$3" || fail "cannot write $3"

echo "baseline: $(($(wc -l < "$work/baseline")))"
echo "current: $(($(wc -l < "$work/current")))"
echo "added: $(($(wc -l < "$work/added")))"
if [ -s "$work/missing" ]; then
    echo "missing baseline exports: $(($(wc -l < "$work/missing")))"
    cat "$work/missing"
    exit 1
fi
echo 'missing baseline exports: none'
