#!/usr/bin/env python3
"""Build the studio's engine library (the real game code as a shared library).

    python3 tools/studio/build_lib.py

Needs a C++ compiler on the PATH:
  * Linux:   g++ (sudo apt install g++)
  * macOS:   clang++ (xcode-select --install)
  * Windows: MinGW-w64 g++ (for example from https://www.msys2.org or w64devkit)
The studio calls this itself when the library is missing or older than the sources.
"""
import glob
import os
import platform
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))


def lib_path():
    s = platform.system()
    ext = ".dll" if s == "Windows" else (".dylib" if s == "Darwin" else ".so")
    return os.path.join(HERE, "libpinmantis" + ext)


def sources():
    src = sorted(glob.glob(os.path.join(ROOT, "src", "engine", "*.cpp")))
    src += sorted(glob.glob(os.path.join(ROOT, "src", "tables", "*.cpp")))
    src.append(os.path.join(HERE, "studio_api.cpp"))
    return src


def stale():
    lp = lib_path()
    if not os.path.exists(lp):
        return True
    t = os.path.getmtime(lp)
    deps = sources() + glob.glob(os.path.join(ROOT, "src", "engine", "*.h")) + glob.glob(os.path.join(ROOT, "src", "gen", "*.h"))
    return any(os.path.getmtime(d) > t for d in deps)


def compiler():
    for c in ("g++", "clang++", "c++"):
        if shutil.which(c):
            return c
    return None


def build(verbose=True):
    cxx = compiler()
    if not cxx:
        raise RuntimeError("No C++ compiler found (g++ or clang++). See tools/studio/README.md.")
    out = lib_path()
    cmd = [cxx, "-std=gnu++17", "-O2", "-shared", "-DPINHOST", "-w",
           "-I" + os.path.join(ROOT, "tools", "host", "stubs"), "-o", out] + sources()
    if platform.system() != "Windows":
        cmd.insert(3, "-fPIC")
    else:
        cmd += ["-static-libgcc", "-static-libstdc++", "-static"]
    if verbose:
        print("building", os.path.basename(out), "with", cxx, "...", flush=True)
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        raise RuntimeError("Build failed:\n" + r.stderr[-4000:])
    return out


if __name__ == "__main__":
    try:
        print(build())
    except RuntimeError as e:
        print(e)
        sys.exit(1)
