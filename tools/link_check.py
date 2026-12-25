#!/usr/bin/env python3
"""Build Bowling with CMake and MSVC, link it, and list what the linker misses.

    python tools/link_check.py                  # 64-bit, optimized
    python tools/link_check.py --bits 32
    python tools/link_check.py --config Debug
    python tools/link_check.py --others         # also build the other folders

The list goes to build/<bits>-<config>/missing.txt. With --others, it also says
which file of the source defines a missing symbol. Files that do not compile
yet cannot be found this way, see others.log in the same folder.
"""

import argparse
import collections
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
VSWHERE = os.path.join(os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)"),
                       r"Microsoft Visual Studio\Installer\vswhere.exe")
TARGET = "bowling_link_check"
MISSING = re.compile(r"error LNK20(?:01|19): unresolved external symbol (.*?)(?: referenced in function .*)?$")
DOUBLE = re.compile(r"(?:error LNK2005|warning LNK4006): (.*)$")
OBJECT = re.compile(r"CMakeFiles[\\/][^\\/]+\.dir[\\/](.*)\.obj$")
DEFINED = re.compile(r"^[0-9A-F]+ [0-9A-F]+ (SECT\w+|ABS)\s.*?\bExternal\s+\| (\S+)")


def vs_environment(bits):
    """The environment of a developer prompt."""
    vs = subprocess.run([VSWHERE, "-latest", "-property", "installationPath"],
                        capture_output=True, text=True, check=True).stdout.strip()
    bat = os.path.join(vs, r"VC\Auxiliary\Build\vcvarsall.bat")
    path = {k: v for k, v in os.environ.items() if k.upper() not in ("INCLUDE", "LIB")}
    path["PATH"] = os.path.dirname(VSWHERE) + ";" + os.environ["PATH"]
    out = subprocess.run(f'"{bat}" {"x64" if bits == 64 else "x64_x86"} >nul && set',
                         shell=True, env=path, capture_output=True, text=True, check=True).stdout
    env = dict(line.split("=", 1) for line in out.splitlines() if "=" in line)
    cmake = os.path.join(vs, r"Common7\IDE\CommonExtensions\Microsoft\CMake")
    path_key = next(k for k in env if k.upper() == "PATH")
    env[path_key] = ";".join([cmake + r"\CMake\bin", cmake + r"\Ninja", env[path_key]])
    env["VSLANG"] = "1033"  # English messages
    return env


def run(args, env, log=None):
    # Through the shell, so that the PATH in env finds the program
    res = subprocess.run(subprocess.list2cmdline(args), shell=True, env=env, cwd=ROOT,
                         stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    text = res.stdout.decode("utf-8", "replace")
    if log:
        with open(log, "w", encoding="utf-8") as f:
            f.write(text)
    return res.returncode, text


def defined_symbols(build, env):
    """Symbol name to source file, for every object of the other folders."""
    found = {}
    objects = []
    for folder, _, names in os.walk(build):
        objects += [os.path.join(folder, n) for n in names if n.endswith(".obj")]
    objects = [o for o in objects if "RPBowScene.dir" not in o and "RPUtility.dir" not in o]
    for start in range(0, len(objects), 40):
        part = [os.path.relpath(o, ROOT) for o in objects[start:start + 40]]
        _, text = run(["dumpbin", "/nologo", "/symbols", *part], env)
        source = None
        for line in text.splitlines():
            if line.startswith("Dump of file "):
                m = OBJECT.search(line)
                source = m[1].replace("\\", "/") if m else None
            elif source and (m := DEFINED.match(line)):
                found.setdefault(m[2], source)
    return found, len(objects)


def group_of(name):
    """The part of the software that a symbol belongs to, by its name."""
    text = name.split("(")[0]
    for part in ("nw4r::snd", "nw4r::g3d", "nw4r::lyt", "nw4r::ef", "nw4r::ut", "nw4r::math", "nw4r::db"):
        if part + "::" in name.split("(__")[0] and part + "::" in text:
            return "NW4R " + part[6:]
    if "EGG::" in text:
        return "EGG"
    if re.search(r"\bI?RP[A-Z_]", text):
        return "Game (RP)"
    if re.search(r"\b_?(GX|OS|PS|C_|MTX|AX|AI|DVD|NAND|VI|WPAD|KPAD|PAD|MEM|DC|SC|TPL|WENC|RFL|HBM|NWC24|CNT|ARC)", text):
        return "Wii SDK"
    return "Other"


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--bits", type=int, choices=[32, 64], default=64)
    ap.add_argument("--config", choices=["Release", "Debug"], default="Release")
    ap.add_argument("--others", action="store_true")
    ap.add_argument("-j", "--jobs", type=int, default=min(8, os.cpu_count() or 4))
    args = ap.parse_args()

    env = vs_environment(args.bits)
    name = f"build/{args.bits}-{args.config}"
    build = os.path.join(ROOT, name)
    os.makedirs(build, exist_ok=True)
    code, text = run(["cmake", "-S", ".", "-B", name, "-G", "Ninja", "-DCMAKE_BUILD_TYPE=" + args.config,
                      "-DCMAKE_C_COMPILER=cl", "-DCMAKE_CXX_COMPILER=cl"], env, build + "/configure.log")
    if code:
        sys.exit(text[-3000:])
    code, text = run(["cmake", "--build", name, "-j", str(args.jobs), "--", "-k", "0"], env, build + "/compile.log")
    if code:
        errors = sorted(set(l for l in text.splitlines() if re.search(r"error [A-Z]+\d+", l)))
        sys.exit("\n".join(errors[:40]) + f"\nBowling does not compile, see {name}/compile.log")
    print(f"{args.bits}-bit {args.config}: Bowling and RPUtility compile")

    where = {}
    if args.others:
        code, text = run(["cmake", "--build", name, "-j", str(args.jobs), "--target", "other_source", "--", "-k", "0"],
                         env, build + "/others.log")
        where, count = defined_symbols(build, env)
        print(f"other folders: {count} files compile, {text.count('FAILED: ')} do not")

    code, text = run(["cmake", "--build", name, "--target", TARGET], env, build + "/link.log")
    if not code:
        print("Bowling links. Nothing is missing")
        return 0
    missing, uses, doubles = {}, collections.Counter(), set()
    for line in text.splitlines():
        if m := MISSING.search(line.rstrip()):
            # "readable name" (decorated name), or only a C name
            full = re.match(r'^"(.*)" \((\S+)\)$', m[1])
            readable, symbol = (full[1], full[2]) if full else (m[1], m[1])
            missing[symbol] = readable
            uses[symbol] += 1
        elif m := DOUBLE.search(line.rstrip()):
            doubles.add(m[1])
    if not missing and not doubles:
        sys.exit(text[-3000:])

    groups = collections.defaultdict(list)
    for symbol, readable in missing.items():
        place = where.get(symbol)
        groups[("in the source" if place else "not found", group_of(readable))].append((readable, uses[symbol], place))
    lines = [f"{args.bits}-bit {args.config}: {len(missing)} missing symbols, {len(doubles)} defined twice"]
    summary = lines[:]
    for (state, group), items in sorted(groups.items()):
        head = f"{len(items):5}  {group}" + (f", {state}" if args.others else "")
        summary.append(head)
        lines += ["", head]
        lines += [f"    {readable}  [used in {n}]" + (f"  {place}" if place else "")
                  for readable, n, place in sorted(items)]
    if doubles:
        lines += ["", "Defined twice"] + ["    " + d for d in sorted(doubles)]
    with open(build + "/missing.txt", "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines) + "\n")
    print("\n".join(summary) + f"\nsee {name}/missing.txt")
    return 1


if __name__ == "__main__":
    sys.exit(main())
