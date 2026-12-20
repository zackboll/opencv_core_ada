#!/usr/bin/env python3
"""Record and verify the rolling (unpinned) Homebrew OpenCV used by Core CI.

Unlike verify_macos_opencv_baseline.py this enforces no historical version.
It fails closed unless the installation is current relative to the refreshed
Homebrew catalog and internally consistent:

* the catalog (`brew info --json=v2`, read after `brew update`) defines the
  expected stable version and formula revision of opencv and of each tracked
  dependency (tbb, hwloc, openblas). The installed keg must be exactly
  `stable[_revision]`, so an internally consistent but outdated keg, or one
  with a stale formula revision, is rejected;
* each tracked formula has exactly one installed keg, is not pinned, is not
  reported outdated, and its opt/ link resolves to that keg; the active
  (linked) keg of linked formulas matches;
* no formula in the rolling lane is pinned (no historical pins or downgrades);
* the OpenCV formula is at least --minimum (default 5.1);
* opencv5 pkg-config metadata resolves into the active OpenCV keg and reports
  the formula's upstream version;
* OpenCV Core resolves into that keg and links TBB from the active TBB keg;
* with --shim-dir, the production shim links exactly that OpenCV Core install
  name (resolving to the tested file) and libc++, never libstdc++;
* with --record, a JSON inventory (catalog identity, expected and installed
  versions, active kegs, pkg-config, actual linkage) is written;
* with --expect, the current inventory must equal a previously recorded one,
  detecting dependency drift after an initially successful verification.
"""

import argparse
import json
from pathlib import Path
import re
import subprocess
import sys

PREFIX = Path("/opt/homebrew")
FORMULAS = ("opencv", "tbb", "hwloc", "openblas")
# Compared by --expect to detect drift; recorded evidence beyond these keys
# (for example linkage lists) is informational.
DRIFT_KEYS = ("catalog", "expected", "installed", "active_kegs",
              "opencv5_pkg_config", "opencv_core_install_name", "opencv_core_file")


def output(*command):
    return subprocess.check_output(command, text=True).strip()


def require(condition, message):
    if not condition:
        raise ValueError(message)


def parse_version(text):
    match = re.match(r"(\d+)\.(\d+)", text)
    require(match is not None, f"unparseable version {text!r}")
    return int(match.group(1)), int(match.group(2))


def inside(path, directory):
    return path == directory or directory in path.parents


def installed_versions():
    versions = {}
    for row in output("brew", "list", "--formula", "--versions").splitlines():
        fields = row.split()
        if fields and fields[0] in FORMULAS:
            versions[fields[0]] = fields[1:]
    return versions


def pkg_version(item):
    """Homebrew's expected keg name: stable version plus nonzero revision."""
    stable = item["versions"]["stable"]
    require(isinstance(stable, str) and stable, f"{item['name']}: no stable version")
    revision = int(item.get("revision", 0))
    return stable if revision == 0 else f"{stable}_{revision}"


def catalog():
    """Current catalog metadata for the tracked formulas, and its identity."""
    info = json.loads(output("brew", "info", "--json=v2", *FORMULAS))
    items = {item["name"]: item for item in info["formulae"]}
    require(set(items) == set(FORMULAS), f"brew info returned {sorted(items)}")
    identity = {name: {"tap": item.get("tap"), "tap_git_head": item.get("tap_git_head")}
                for name, item in items.items()}
    for name, item in identity.items():
        require(item["tap"] == "homebrew/core",
                f"{name}: formula comes from {item['tap']}, not homebrew/core")
        require(item["tap_git_head"], f"{name}: catalog has no tap_git_head identity")
    return items, identity


def verify_kegs(prefix, minimum):
    require(output("brew", "--prefix") == str(prefix), f"expected Homebrew at {prefix}")
    versions = installed_versions()
    pinned = output("brew", "list", "--formula", "--pinned").split()
    require(not pinned, f"the rolling lane must not pin formulas: {pinned}")
    items, identity = catalog()
    kegs, expected = {}, {}
    for name in FORMULAS:
        item = items[name]
        records = versions.get(name, [])
        want = pkg_version(item)
        expected[name] = want
        require(len(records) == 1, f"{name}: expected one installed version, got {records}")
        require(records[0] == want,
                f"{name}: installed {records[0]} but the current catalog stable "
                f"formula is {want}; the rolling lane must use current Homebrew")
        require(not item.get("pinned"), f"{name}: the rolling lane must not pin {name}")
        require(not item.get("outdated"), f"{name}: Homebrew reports {name} outdated")
        installed = [keg["version"] for keg in item.get("installed", [])]
        require(installed == [want], f"{name}: brew info installed {installed}, want {want}")
        keg = prefix / "Cellar" / name / want
        actual = (prefix / "opt" / name).resolve(strict=True)
        require(actual == keg, f"{name}: active keg {actual}, expected {keg}")
        linked = item.get("linked_keg")
        require(linked in (None, want), f"{name}: linked keg {linked}, expected {want}")
        kegs[name] = keg
        print(f"PASS {name} {want}: current stable, sole installed, unpinned, "
              f"active {actual}", flush=True)
    require(parse_version(versions["opencv"][0]) >= minimum,
            f"opencv formula {versions['opencv'][0]} is older than "
            f"{minimum[0]}.{minimum[1]}; the rolling lane must use current Homebrew")
    return kegs, versions, expected, identity


def verify_pkg_config(kegs, versions):
    version = output("pkg-config", "--modversion", "opencv5")
    upstream = versions["opencv"][0].split("_")[0]
    require(version == upstream,
            f"opencv5 pkg-config {version} does not match formula {versions['opencv'][0]}")
    pcfiledir = Path(output("pkg-config", "--variable=pcfiledir", "opencv5"))
    require(inside((pcfiledir / "opencv5.pc").resolve(strict=True), kegs["opencv"]),
            f"opencv5.pc in {pcfiledir} is not inside {kegs['opencv']}")
    libdir = Path(output("pkg-config", "--variable=libdir", "opencv5"))
    require(inside(libdir.resolve(strict=True), kegs["opencv"]),
            f"opencv5 libdir {libdir} is not inside {kegs['opencv']}")
    print(f"PASS opencv5 {version}: {pcfiledir / 'opencv5.pc'}, libdir {libdir}", flush=True)
    return version, libdir


def links(library):
    listing = output("otool", "-L", str(library)).splitlines()[1:]
    return [line.strip().split(" (")[0] for line in listing]


def verify_linkage(kegs, libdir, shim_dir):
    core = (libdir / "libopencv_core.dylib").resolve(strict=True)
    require(inside(core, kegs["opencv"]), f"{core} is outside the active OpenCV keg")
    core_links = links(core)
    install_name = core_links[0]
    tbb_links = [link for link in core_links[1:] if "libtbb" in link]
    for link in tbb_links:
        require(inside(Path(link).resolve(strict=True), kegs["tbb"]),
                f"OpenCV Core links {link} outside the active TBB keg")
    print(f"PASS OpenCV Core {install_name} -> {core}; TBB links {tbb_links}", flush=True)
    if shim_dir is not None:
        shims = [path for path in sorted(shim_dir.glob("libopencv_core_shim*.dylib"))
                 if re.fullmatch(r"libopencv_core_shim(?:\.[\d.]+)?\.dylib", path.name)]
        require(shims, f"{shim_dir}: missing production shim dylib")
        for shim in shims:
            shim_links = links(shim)
            print("\n".join([str(shim)] + shim_links), flush=True)
            opencv = [link for link in shim_links if "libopencv_core." in link]
            require(opencv == [install_name],
                    f"{shim}: links {opencv}, expected exactly {install_name}")
            require(Path(opencv[0]).resolve(strict=True) == core,
                    f"{shim}: OpenCV link does not resolve to the tested {core}")
            require("/usr/lib/libc++.1.dylib" in shim_links, f"{shim}: missing libc++")
            require(not any("libstdc++" in link for link in shim_links),
                    f"{shim}: unexpected libstdc++")
            print(f"PASS production shim {shim.name} links the tested OpenCV Core",
                  flush=True)
    return install_name, core


def verify(prefix, minimum, shim_dir=None, record_path=None, expect_path=None):
    kegs, versions, expected, identity = verify_kegs(prefix, minimum)
    pc_version, libdir = verify_pkg_config(kegs, versions)
    install_name, core = verify_linkage(kegs, libdir, shim_dir)
    inventory = {"catalog": identity,
                 "expected": expected,
                 "installed": {name: versions[name] for name in FORMULAS},
                 "active_kegs": {name: str(keg) for name, keg in kegs.items()},
                 "opencv5_pkg_config": pc_version,
                 "opencv_core_install_name": install_name,
                 "opencv_core_file": str(core),
                 "opencv_core_links": links(core)}
    if expect_path is not None:
        before = json.loads(expect_path.read_text(encoding="utf-8"))
        for key in DRIFT_KEYS:
            require(before.get(key) == inventory[key],
                    f"rolling environment drifted after verification ({key}): "
                    f"{before.get(key)} -> {inventory[key]}")
        print(f"PASS no drift from {expect_path}", flush=True)
    if record_path is not None:
        record_path.write_text(json.dumps(inventory, indent=2, sort_keys=True) + "\n",
                               encoding="utf-8")
        print(f"Recorded rolling inventory: {record_path}", flush=True)
    return inventory


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--shim-dir", type=Path, help="require and inspect the production shim")
    parser.add_argument("--minimum", default="5.1", help="minimum OpenCV major.minor")
    parser.add_argument("--record", type=Path, help="write a JSON inventory here")
    parser.add_argument("--expect", type=Path,
                        help="require the inventory to equal this earlier record")
    args = parser.parse_args()
    try:
        verify(PREFIX, parse_version(args.minimum), args.shim_dir, args.record,
               args.expect)
    except (OSError, RuntimeError, ValueError, KeyError,
            subprocess.CalledProcessError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 1
    print("PASS rolling macOS Homebrew OpenCV verification", flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
