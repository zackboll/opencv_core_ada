#!/bin/sh
# Install the arm64 Tahoe bottles recorded by the last green 5.0 macOS job.
set -eu

fail() {
    printf 'error: %s\n' "$*" >&2
    exit 1
}

test "$(uname -s):$(uname -m)" = Darwin:arm64 || fail 'requires macOS ARM64'
case "$(sw_vers -productVersion)" in
    26.*) ;;
    *) fail 'the pinned arm64_tahoe bottles require macOS 26' ;;
esac
test "$(brew --prefix)" = /opt/homebrew || fail 'requires the standard ARM64 Homebrew prefix'

brew --version
export HOMEBREW_NO_AUTO_UPDATE=1
export HOMEBREW_NO_INSTALL_CLEANUP=1
export HOMEBREW_NO_INSTALLED_DEPENDENTS_CHECK=1
work=$(mktemp -d "${RUNNER_TEMP:-${TMPDIR:-/tmp}}/core-opencv-bottles.XXXXXXXX")
trap 'rm -rf -- "$work"' EXIT

# Digests from Homebrew/core 7e39c20430085fe55b8891a643e466961f3ed8c9,
# cross-checked against the green CI job's bottle metadata (see qualification record).
fetch_bottle() {
    name=$1 version=$2 archive=$3 digest=$4
    token=$(curl -fsSL --retry 3 "https://ghcr.io/token?service=ghcr.io&scope=repository:homebrew/core/${name}:pull" |
        jq -er '.token')
    curl -fsSL --retry 3 -H "Authorization: Bearer $token" \
        "https://ghcr.io/v2/homebrew/core/${name}/blobs/sha256:${digest}" \
        -o "$work/$archive"
    printf '%s  %s\n' "$digest" "$work/$archive" | shasum -a 256 -c -
    tar -tzf "$work/$archive" "$name/$version/.brew/$name.rb" >/dev/null
}

fetch_bottle hwloc 2.15.0 hwloc--2.15.0.arm64_tahoe.bottle.tar.gz \
    57c2792ce1624499ce1b5dabe5af80179ff6e722ed7d14ffa882835636bdd7c5
fetch_bottle tbb 2023.1.0 tbb--2023.1.0.arm64_tahoe.bottle.1.tar.gz \
    5977af4c4c89fae7f009db5bd7d2135812f2c221292a807c647ab38a3bd304e0
fetch_bottle openblas 0.3.34 openblas--0.3.34.arm64_tahoe.bottle.tar.gz \
    8cc0a53629065fb114b2e9514d03c661764ef6b40607a273267e86d5086253f7
fetch_bottle opencv 5.0.0_12 opencv--5.0.0_12.arm64_tahoe.bottle.tar.gz \
    6ceb6151229e97923224fe300668250bb8d6da3512f8d9850f3eef833b6bbcc7

# Pour the verified archive even when the runner already has that version:
# a version string alone does not prove which bottle is installed.
pour_bottle() {
    name=$1 version=$2 archive=$3
    shift 3
    if [ -n "$(brew list --versions "$name")" ]; then
        brew uninstall --ignore-dependencies --force "$name"
    fi
    brew install "$@" "$work/$archive"
    test "$(brew list --versions "$name")" = "$name $version" ||
        fail "expected only $name $version"
    test "$(cd "$(brew --prefix "$name")" && pwd -P)" = "/opt/homebrew/Cellar/$name/$version" ||
        fail "unexpected active keg for $name"
}

pour_bottle hwloc 2.15.0 hwloc--2.15.0.arm64_tahoe.bottle.tar.gz
pour_bottle tbb 2023.1.0 tbb--2023.1.0.arm64_tahoe.bottle.1.tar.gz
pour_bottle openblas 0.3.34 openblas--0.3.34.arm64_tahoe.bottle.tar.gz
# Do not solve the old full OpenCV formula's unrelated module dependencies
# against today's index. Core's only non-system dylibs are the pinned OpenBLAS
# and TBB above. Existing build, loader, consumer, and sanitizer gates exercise
# the actual Core dependency closure, not just the bottled package receipt.
pour_bottle opencv 5.0.0_12 opencv--5.0.0_12.arm64_tahoe.bottle.tar.gz --ignore-dependencies

brew list --versions opencv tbb hwloc openblas
otool -L /opt/homebrew/opt/opencv/lib/libopencv_core.5.0.0.dylib
