#!/bin/sh
# CORE-TENSOR-001-R1: mutation controls of the native probe gate. Each control
# introduces exactly one fault, and must fail for exactly that reason.
# Usage: run_tensor_probe_controls.sh NATIVE_PROBE CASE_LIST WORK_DIRECTORY
set -eu
probe=$1
cases=$2
work=$3
ok='expected ok continuous=1 shares=0, got'
passed=0

# control NAME LIST FAULT EXPECTED_FAILURE_TEXT
control() {
    report="$work/control-$1.txt"
    status=0
    if [ -n "$3" ]; then
        (cd /; "$probe" "$2" "$3") > "$report" 2>&1 || status=$?
    else
        (cd /; "$probe" "$2") > "$report" 2>&1 || status=$?
    fi
    if [ "$status" != 1 ] || [ "$(grep -c '^FAIL|' "$report")" != 1 ] ||
        ! grep -q '^native probe|[0-9]* cases, 1 failures$' "$report" ||
        ! grep '^FAIL|' "$report" | grep -F -q -- "$4"; then
        echo "error: control $1 was not rejected as expected (status $status)" >&2
        grep '^FAIL|' "$report" >&2 || :
        exit 1
    fi
    passed=$((passed + 1))
}

control signal "$cases" signal "$ok signal 11"
control exit "$cases" exit "$ok exit 3"
control cv-exception "$cases" cv-exception "$ok exception -3"
control std-exception "$cases" std-exception "$ok std-exception"
control other-exception "$cases" other-exception "$ok unknown exception"
control wrong-bytes "$cases" wrong-bytes "$ok WRONG values"
control wrong-shape "$cases" wrong-shape "$ok WRONG rank"
control wrong-type "$cases" wrong-type "$ok WRONG type"
control shared-storage "$cases" shared-storage "$ok ok continuous=1 shares=1"
control accepted-invalid "$cases" accept 'got accepted dims=1 (1)'
control no-message "$cases" no-message "$ok no result message"
control malformed "$cases" malformed "$ok malformed result message"
control supervision "$cases" supervision "$ok supervision failed: waitpid"
control omitted-case "$cases" omit 'missing case'
control duplicate-case "$cases" duplicate 'duplicate case'

# Faults of the case list itself.
list="$work/control-cases.txt"
{ cat "$cases"; echo '40100|99999|absent'; } > "$list"
control list-extra "$list" '' 'FAIL|absent|missing case'
grep -v 'control rejection' "$cases" > "$list"
control list-short "$list" '' 'FAIL|control rejection|not in the case list'
{ cat "$cases"; echo '40100|99999|control rejection'; } > "$list"
control list-duplicate "$list" '' 'duplicate case list entry'
{ cat "$cases"; echo 'control rejection'; } > "$list"
control list-malformed "$list" '' 'malformed case list entry'

echo "native probe controls: $passed faults, all rejected"
