#!/usr/bin/env python3
"""Fail closed on drift in the macOS CI baseline used by Core."""

import argparse
from pathlib import Path
import re
import subprocess
import sys


MANIFEST = Path(__file__).with_name("macos_opencv_baseline_bottles.txt")
PREFIX = Path("/opt/homebrew")


def output(*command):
    return subprocess.check_output(command, text=True).strip()


def require(condition, message):
    if not condition:
        raise ValueError(message)


def verify_kegs(prefix):
    require(output("brew", "--prefix") == str(prefix), f"expected Homebrew at {prefix}")
    installed = output("brew", "list", "--formula", "--versions").splitlines()
    pinned = set(output("brew", "list", "--formula", "--pinned", "--versions").splitlines())
    kegs = {}
    for entry in MANIFEST.read_text(encoding="ascii").splitlines():
        name, version, _, _ = entry.split()
        records = [row.split()[1:] for row in installed if row.split()[:1] == [name]]
        require(records == [[version]], f"{name}: expected only {version}, installed: {records}")
        rack = prefix / "Cellar" / name
        require(
            sorted(path.name for path in rack.iterdir() if path.is_dir()) == [version],
            f"{name}: unexpected competing Cellar kegs",
        )
        expected = rack / version
        active = prefix / "opt" / name
        actual = active.resolve(strict=True)
        require(actual == expected, f"{name}: active keg {actual}, expected {expected}")
        require(f"{name} {version}" in pinned, f"{name}: missing exact Homebrew pin {version}")
        kegs[name] = expected
        print(f"PASS {name} {version}: sole installed version, pinned, {active} -> {actual}", flush=True)
    return kegs


def verify_pkg_config(prefix, kegs):
    version = output("pkg-config", "--modversion", "opencv5")
    require(version == "5.0.0", f"opencv5: expected 5.0.0, got {version}")
    opt = prefix / "opt" / "opencv"
    for variable, expected in {"prefix": opt, "libdir": opt / "lib",
                               "includedir": opt / "include" / "opencv5"}.items():
        value = output("pkg-config", f"--variable={variable}", "opencv5")
        require(value == str(expected), f"opencv5 {variable}: {value}, expected {expected}")
    pcfiledir = Path(output("pkg-config", "--variable=pcfiledir", "opencv5"))
    require(
        (pcfiledir / "opencv5.pc").resolve(strict=True) == kegs["opencv"] / "lib/pkgconfig/opencv5.pc",
        f"opencv5: unexpected pkg-config file in {pcfiledir}",
    )
    print(f"PASS opencv5 {version}: {pcfiledir / 'opencv5.pc'}", flush=True)


def verify_linkage(prefix, kegs, shim_dir):
    opt = prefix / "opt"
    # Check the final physical file as well as each Mach-O install name. The
    # allocator and binding aliases are used by the existing sanitizer gates.
    libraries = {
        "opencv/lib/libopencv_core.500.dylib": "libopencv_core.5.0.0.dylib",
        "tbb/lib/libtbb.12.dylib": "libtbb.12.19.dylib",
        "tbb/lib/libtbbbind_2_5.3.dylib": "libtbbbind_2_5.3.19.dylib",
        "tbb/lib/libtbbmalloc.2.dylib": "libtbbmalloc.2.19.dylib",
        "hwloc/lib/libhwloc.15.dylib": "libhwloc.15.dylib",
        "openblas/lib/libopenblas.0.dylib": "libopenblasp-r0.3.34.dylib",
    }
    for relative, filename in libraries.items():
        name = relative.split("/")[0]
        expected = kegs[name] / "lib" / filename
        library = opt / relative
        require(library.resolve(strict=True) == expected and expected.is_file(),
                f"{library}: expected physical file {expected}")
        print(f"PASS {library} -> {expected}", flush=True)
    core, tbb, binding, allocator, hwloc, blas = map(lambda path: str(opt / path), libraries)
    aliases = {"opencv/lib/libopencv_core.dylib": core,
               "tbb/lib/libtbbmalloc.dylib": allocator,
               "tbb/lib/libtbbbind_2_5.dylib": binding}
    for relative, target in aliases.items():
        alias = opt / relative
        require(alias.resolve(strict=True) == Path(target).resolve(strict=True),
                f"{alias}: expected to resolve to {target}")

    # These are unpinned OpenBLAS prerequisites. Resolve the exact install-name
    # paths to files under their active Homebrew kegs; no other non-system edges
    # are permitted in the inspected binaries.
    blas_deps = set()
    for relative in ("gcc/lib/gcc/current/libgfortran.5.dylib",
                     "gcc/lib/gcc/current/libquadmath.0.dylib", "libomp/lib/libomp.dylib"):
        dep = opt / relative
        name = relative.split("/")[0]
        active = (opt / name).resolve(strict=True)
        resolved = dep.resolve(strict=True)
        require(active.parent == prefix / "Cellar" / name and dep.is_file() and active in resolved.parents,
                f"{dep}: expected a file inside the active Homebrew {name} keg, got {resolved}")
        blas_deps.add(str(dep))
        print(f"PASS OpenBLAS prerequisite {dep} -> {resolved}", flush=True)

    inspect_dylib(core, core, {tbb, blas}, current="5.0.0",
                  required_versions={tbb: "12.19.0", blas: "0.0.0"})
    inspect_dylib(tbb, tbb, set(), current="12.19.0")
    inspect_dylib(binding, binding, {hwloc}, current="3.19.0",
                  required_versions={hwloc: "26.4.0"})
    inspect_dylib(allocator, allocator, set(), current="2.19.0")
    inspect_dylib(hwloc, hwloc, set(), current="26.4.0")
    inspect_dylib(blas, blas, blas_deps, current="0.0.0")
    if shim_dir is not None:
        shims = sorted(shim_dir.glob("libopencv_core_shim*.dylib"))
        shims = [path for path in shims if re.fullmatch(r"libopencv_core_shim(?:\.[\d.]+)?\.dylib", path.name)]
        require(shims, f"{shim_dir}: missing production shim dylib")
        for shim in shims:
            inspect_dylib(shim, "@rpath/libopencv_core_shim.dylib", {core},
                          required_system={"/usr/lib/libc++.1.dylib"},
                          required_versions={core: "5.0.0"})


def inspect_dylib(library, install_name, required, *, current=None, required_system=(), required_versions=None):
    listing = output("otool", "-L", str(library))
    print(listing, flush=True)
    entries = [re.fullmatch(r"\s*(.+) \(compatibility version [\d.]+, current version ([\d.]+)\)", line)
               for line in listing.splitlines()[1:]]
    require(entries and all(entries), f"{library}: invalid Mach-O linkage output")
    name, version = entries[0].groups()
    require(name == install_name and (current is None or version == current),
            f"{library}: expected Mach-O ID {install_name} ({current}), got {name} ({version})")
    dependencies = dict(entry.groups() for entry in entries[1:])
    for link, expected in (required_versions or {}).items():
        require(dependencies.get(link) == expected,
                f"{library}: expected {link} ({expected}), got {dependencies.get(link)}")
    system = {link for link in dependencies
              if link.startswith(("/usr/lib/", "/System/Library/"))}
    non_system = dependencies.keys() - system
    require(non_system == required,
            f"{library}: non-system links {sorted(non_system)}, expected {sorted(required)}")
    require(set(required_system) <= system and not any("libstdc++" in link for link in system),
            f"{library}: unexpected system linkage {sorted(system)}")


def verify(prefix, shim_dir=None):
    kegs = verify_kegs(prefix)
    verify_pkg_config(prefix, kegs)
    verify_linkage(prefix, kegs, shim_dir)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--shim-dir", type=Path, help="require and inspect the production shim here")
    args = parser.parse_args()
    try:
        verify(PREFIX, args.shim_dir)
    except (OSError, RuntimeError, ValueError, subprocess.CalledProcessError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 1
    print("PASS macOS OpenCV baseline verification", flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
