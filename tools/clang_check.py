#!/usr/bin/env python3
"""Check which source files Clang accepts, and list every distinct error.

    python tools/clang_check.py                      # RPUtility and Bowling
    python tools/clang_check.py src/Pack/RPKernel    # other folders or files
    python tools/clang_check.py --bits 64            # one pointer size only

It uses clang-tidy, which has the Clang front end and comes with Visual Studio.
It finds compile errors only. It makes no object files and links nothing.
Each error line shows in how many files it appears as 32-bit and as 64-bit.
"""

import argparse
import collections
import glob
import os
import re
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DEFAULT = ["src/Pack/RPUtility", "src/Pack/RPSports/RPBowScene"]
TARGETS = {32: "i686-pc-windows-msvc", 64: "x86_64-pc-windows-msvc"}
VS_CLANG_TIDY = r"C:\Program Files*\Microsoft Visual Studio\*\*\VC\Tools\Llvm\x64\bin\clang-tidy.exe"
ERROR = re.compile(r"^(.*?):(\d+):(\d+): (?:fatal )?error: (.*?)(?: \[clang-diagnostic.*\])?$")

DEFINES = ["_USE_MATH_DEFINES", "VERSION_RSPE01_01", "BUILD_VERSION=1", "PACK_SPORTS",
           "NDEBUG", "NONMATCHING", "NW4R_PRODUCT", "NW4R_VERSION=20070608",
           "NW4R_BIG_ENDIAN", "EGG_RELEASE", "RP_PRODUCT", "REVOLUTION"]


def folders(path):
    """This folder and all below it"""
    return [d.replace("\\", "/") for d, _, _ in os.walk(path)]


def flags():
    """The options of the compiler, without the target"""
    out = ["-x", "c++", "-std=c++14", "-ferror-limit=0", "-fms-extensions", "-Wno-everything"]
    # Clang only warns about these for Windows targets. They break 64-bit code.
    out += ["-Werror=" + w for w in ("pointer-to-int-cast", "void-pointer-to-int-cast",
                                     "int-to-pointer-cast", "int-to-void-pointer-cast")]
    out += ["-Iinclude", "-Iinclude/Pack"]
    # Searched last: include/nw4r/math.h would hide the math.h of the system.
    for d in ["include/nw4r", *folders("include/egg"), *folders("include/revolution/BTE")]:
        out += ["-idirafter", d]
    return out + ["-D" + d for d in DEFINES]


def compile_one(tool, bits, path, args):
    """Checks one file. Returns the errors as (file, line, message), also those in headers"""
    res = subprocess.run([tool, path, "--checks=-*,misc-unused-alias-decls,clang-diagnostic-*",
                          "--quiet", "--", "--target=" + TARGETS[bits], *args],
                         capture_output=True, text=True, encoding="utf-8", errors="replace")
    root = ROOT.replace("\\", "/") + "/"
    found = set()
    for line in res.stdout.splitlines():
        m = ERROR.match(line)
        if m:
            found.add((m[1].replace("\\", "/").replace(root, ""), int(m[2]), m[4]))
    if res.returncode != 0 and not found:
        sys.exit(f"clang-tidy failed on {path}:\n{res.stdout[-500:]}{res.stderr[-500:]}")
    return bits, path, found


def self_test(tool):
    """Some option sets make clang-tidy do nothing and exit with 0. Catch that."""
    with tempfile.TemporaryDirectory() as tmp:
        bad = os.path.join(tmp, "bad.cpp")
        with open(bad, "w", encoding="utf-8") as f:
            f.write("int f() { return undeclared_name; }\n")
        if not compile_one(tool, 64, bad, ["-x", "c++"])[2]:
            sys.exit("clang-tidy did not report a deliberate error; its results mean nothing")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("paths", nargs="*", default=DEFAULT)
    ap.add_argument("--bits", type=int, choices=[32, 64])
    ap.add_argument("-j", "--jobs", type=int, default=min(12, os.cpu_count() or 4))
    args = ap.parse_args()
    os.chdir(ROOT)
    tool = shutil.which("clang-tidy") or next(iter(glob.glob(VS_CLANG_TIDY)), None)
    if not tool:
        sys.exit("clang-tidy not found; install the Clang tools of Visual Studio, or LLVM")
    self_test(tool)

    files = []
    for p in args.paths:
        files += [p] if os.path.isfile(p) else sorted(glob.glob(p + "/**/*.cpp", recursive=True))
    sizes = [args.bits] if args.bits else [32, 64]
    common = flags()
    with ThreadPoolExecutor(args.jobs) as pool:
        results = list(pool.map(lambda j: compile_one(tool, *j, common), [(b, f) for b in sizes for f in files]))

    seen = collections.defaultdict(lambda: collections.Counter())
    for bits, _, found in results:
        for error in found:
            seen[error][bits] += 1
    print("files " + "/".join(f"{b}-bit" for b in sizes))
    for (path, line, text), count in sorted(seen.items()):
        print("/".join(f"{count[b]:3}" for b in sizes), f"{path}:{line}: {text}")
    for b in sizes:
        mine = [r for r in results if r[0] == b]
        print(f"{b}-bit: {sum(not r[2] for r in mine)} of {len(mine)} files without errors, "
              f"{sum(1 for c in seen.values() if c[b])} distinct errors")
    return 1 if seen else 0


if __name__ == "__main__":
    sys.exit(main())
