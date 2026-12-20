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
export HOMEBREW_NO_AUTOREMOVE=1
manifest=$(dirname -- "$0")/macos_opencv_baseline_bottles.txt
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

while read -r name version archive digest; do
    fetch_bottle "$name" "$version" "$archive" "$digest"
done < "$manifest"

# Resolve unpinned prerequisites before replacing any baseline keg. OpenBLAS
# retains normal dependency handling, as does hwloc (no runtime formula deps).
brew install gcc libomp pkgconf

# Remove any runner-provided versions (even if the version string matches)
# before pinning anything. Do not autoremove unrelated runner tools.
installed=$(brew list --formula --versions)
for name in opencv tbb openblas hwloc; do
    if printf '%s\n' "$installed" | grep -q "^$name "; then
        brew uninstall --ignore-dependencies --force "$name"
    fi
done

while read -r name version archive digest; do
    case "$name" in
        tbb|opencv)
            # Homebrew will otherwise upgrade TBB's historical hwloc dependency
            # against the current index or refuse the install if hwloc is pinned.
            # Likewise, do not resolve OpenCV's unrelated module dependencies.
            # This developer option is scoped to these two local archives; the
            # verifier checks the exact linkage used by Core and the sanitizers.
            brew install --ignore-dependencies "$work/$archive"
            ;;
        *) brew install "$work/$archive" ;;
    esac
    brew pin "$name"
done < "$manifest"
