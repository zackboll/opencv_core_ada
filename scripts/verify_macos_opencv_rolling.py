#!/usr/bin/env python3
"""Record and verify the rolling (unpinned) Homebrew OpenCV used by Core CI.

Unlike verify_macos_opencv_baseline.py this enforces no historical version.
It records the formula versions Homebrew actually resolved, then fails closed
unless the installation is internally consistent and genuinely current:

* exactly one installed, unpinned OpenCV and TBB keg, each active via opt/;
* the OpenCV formula is at least --minimum (default 5.1);
* opencv5 pkg-config metadata resolves into the active OpenCV keg and reports
  the formula's upstream version;
* OpenCV Core resolves into that keg and links TBB from the active TBB keg;
* with --shim-dir, the production shim links exactly that OpenCV Core install
  name (resolving to the tested file) and libc++, never libstdc++;
* with --record, a JSON inventory is written for the workflow artifact.
"""

import argparse
import json
from pathlib import Path
import re
import subprocess
import sys

PREFIX = Path("/opt/homebrew")
FORMULAS = ("opencv", "tbb", "hwloc", "openblas")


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


def verify_kegs(prefix, minimum):
    require(output("brew", "--prefix") == str(prefix), f"expected Homebrew at {prefix}")
    versions = installed_versions()
    pinned = output("brew", "list", "--formula", "--pinned").split()
    kegs = {}
    for name in ("opencv", "tbb"):
        records = versions.get(name, [])
        require(len(records) == 1, f"{name}: expected one installed version, got {records}")
        require(name not in pinned, f"{name}: the rolling lane must not pin {name}")
        expected = prefix / "Cellar" / name / records[0]
        actual = (prefix / "opt" / name).resolve(strict=True)
        require(actual == expected, f"{name}: active keg {actual}, expected {expected}")
        kegs[name] = expected
        print(f"PASS {name} {records[0]}: sole installed, unpinned, active {actual}",
              flush=True)
    require(parse_version(versions["opencv"][0]) >= minimum,
            f"opencv formula {versions['opencv'][0]} is older than "
            f"{minimum[0]}.{minimum[1]}; the rolling lane must use current Homebrew")
    return kegs, versions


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


def record(path, versions, pc_version, install_name, core):
    info = json.loads(output("brew", "info", "--json=v2", *FORMULAS))
    formulas = {item["name"]: {"installed": [keg["version"] for keg in item.get("installed", [])],
                               "linked_keg": item.get("linked_keg"),
                               "stable": item["versions"]["stable"],
                               "pinned": item.get("pinned")}
                for item in info["formulae"]}
    path.write_text(json.dumps({"formula_versions": versions,
                                "formulas": formulas,
                                "opencv5_pkg_config": pc_version,
                                "opencv_core_install_name": install_name,
                                "opencv_core_file": str(core)}, indent=2) + "\n",
                    encoding="utf-8")
    print(f"Recorded rolling inventory: {path}", flush=True)


def verify(prefix, minimum, shim_dir=None, record_path=None):
    kegs, versions = verify_kegs(prefix, minimum)
    pc_version, libdir = verify_pkg_config(kegs, versions)
    install_name, core = verify_linkage(kegs, libdir, shim_dir)
    if record_path is not None:
        record(record_path, versions, pc_version, install_name, core)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--shim-dir", type=Path, help="require and inspect the production shim")
    parser.add_argument("--minimum", default="5.1", help="minimum OpenCV major.minor")
    parser.add_argument("--record", type=Path, help="write a JSON inventory here")
    args = parser.parse_args()
    try:
        verify(PREFIX, parse_version(args.minimum), args.shim_dir, args.record)
    except (OSError, RuntimeError, ValueError, KeyError,
            subprocess.CalledProcessError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 1
    print("PASS rolling macOS Homebrew OpenCV verification", flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
