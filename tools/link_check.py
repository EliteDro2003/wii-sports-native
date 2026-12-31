#!/usr/bin/env python3
"""Build Bowling with CMake and MSVC, link it, and list what the linker misses.

    python tools/link_check.py                  # 64-bit, optimized
    python tools/link_check.py --bits 32
    python tools/link_check.py --config Debug
    python tools/link_check.py --others         # link the other folders too
    python tools/link_check.py --aurora         # the same with the DLL of Aurora

The list goes to build/<bits>-<config>/missing.txt. With --others, it goes to
missing_all.txt and covers the whole source with src/main.cpp. Files that do
not compile are left out: what they define is missing, and what they need is not
in the list. They are named at the end of the list, and others.log has the
errors. --aurora writes missing_aurora.txt. If nothing is missing, it makes the
program wii-sports.exe instead, and wii-sports-config.exe. Run tools/aurora_build.py first.
"""

import argparse
import collections
import os
import re
import shutil
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
VSWHERE = os.path.join(os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)"),
                       r"Microsoft Visual Studio\Installer\vswhere.exe")
TARGET = "bowling_link_check"
PROGRAM = "wii-sports.exe"
# A program of its own for the settings, without the game and Aurora
CONFIG = "wii-sports-config.exe"
CONFIG_FILES = ["src/config/Config.cpp", "src/port/PortPath.cpp", "src/port/PortSettings.cpp"]
MISSING = re.compile(r"error LNK20(?:01|19): unresolved external symbol (.*?)(?: referenced in function .*)?$")
DOUBLE = re.compile(r"(?:error LNK2005|warning LNK4006): (.*)$")
OBJECT = re.compile(r"CMakeFiles[\\/][^\\/]+\.dir[\\/](src[\\/].*)\.obj")
SDK_HEADERS = os.path.join(ROOT, "include", "revolution")
AURORA = os.path.join(ROOT, "build", "aurora-64")
# Aurora as a DLL, see tools/aurora_build.py
AURORA_DLL = os.path.join(ROOT, "build", "aurora-dll")
# What Aurora needs from Windows, see its cmake/aurora_core.cmake
AURORA_SYSTEM = ["wbemuuid.lib", "comsuppw.lib", "ntdll.lib", "dxgi.lib", "user32.lib", "gdi32.lib", "shell32.lib",
                 "ole32.lib", "oleaut32.lib", "advapi32.lib"]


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
    """Runs a program. Returns its exit code and what it printed, which also goes into the log"""
    # Through the shell, so that the PATH in env finds the program
    res = subprocess.run(subprocess.list2cmdline(args), shell=True, env=env, cwd=ROOT,
                         stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    text = res.stdout.decode("utf-8", "replace")
    if log:
        with open(log, "w", encoding="utf-8") as f:
            f.write(text)
    return res.returncode, text


def source_of(text):
    """The source file of an object file that a message names."""
    m = OBJECT.search(text)
    return m[1].replace("\\", "/") if m else None


def objects_of(build, failed):
    """The object files of the source, without those of files that failed."""
    found = []
    # A file that left the build can still have an old object file
    with open(build + "/build.ninja", encoding="utf-8") as f:
        current = {os.path.normcase(os.path.join(build, m)) for m in re.findall(r"^build (\S+\.obj):", f.read(), re.M)}
    for folder, _, names in os.walk(build):
        for name in names:
            path = os.path.join(folder, name)
            source = source_of(path) if name.endswith(".obj") else None
            if source and source not in failed and os.path.normcase(path) in current:
                found.append(os.path.relpath(path, ROOT))
    return sorted(found)


def aurora_static_libraries():
    """The libraries of Aurora and of what it uses."""
    found = []
    for folder, _, names in os.walk(AURORA):
        # Imgui brings libraries for its examples. nod is there twice, the other one is a DLL
        if "examples" not in folder:
            found += [os.path.relpath(os.path.join(folder, n), ROOT) for n in names
                      if n.endswith(".lib") and n not in ("nod_static.lib", "SDL3_test.lib")]
    return sorted(found) + AURORA_SYSTEM


def aurora_library():
    """The library to link with. tools/aurora_build.py makes it"""
    path = os.path.join(AURORA_DLL, "aurora.lib")
    if not os.path.exists(path):
        sys.exit("Aurora is not there, run tools/aurora_build.py first")
    return os.path.relpath(path, ROOT)


def copy_libraries(build):
    """Puts the DLLs next to the program."""
    paths = [os.path.join(AURORA_DLL, "aurora.dll")]
    for folder, _, names in os.walk(os.path.join(AURORA, "_deps")):
        paths += [os.path.join(folder, n) for n in names if n.endswith(".dll")]
    for path in paths:
        target = os.path.join(build, os.path.basename(path))
        if not os.path.exists(target) or os.path.getmtime(target) != os.path.getmtime(path):
            shutil.copy2(path, target)
    # The credits screen reads the names and photos from there. Without old ones
    credits = os.path.join(build, "credits")
    shutil.rmtree(credits, ignore_errors=True)
    shutil.copytree(os.path.join(ROOT, "assets", "credits"), credits)


def build_config(env, name):
    """Compiles the settings program. It needs neither the game nor Aurora"""
    folder = f"{name}/config"
    os.makedirs(os.path.join(ROOT, folder), exist_ok=True)
    code, text = run(["cl", "/nologo", "/std:c++17", "/EHsc", "/O2", "/MT", "/W3", "/utf-8", "/DUNICODE", "/D_UNICODE",
                      "/D_CRT_SECURE_NO_WARNINGS", "/Iinclude", f"/Fo{folder}/", f"/Fe{name}/{CONFIG}", *CONFIG_FILES,
                      "/link", "/subsystem:windows", "/incremental:no", "/manifest:embed"], env, folder + "/build.log")
    if code:
        sys.exit(text[-3000:] + f"\n{CONFIG} does not compile")
    print(f"The settings are in {name}/{CONFIG}")


def sdk_names():
    """Name to library, for each function and variable in the SDK headers."""
    names = {}
    for folder, _, files in os.walk(SDK_HEADERS):
        library = os.path.relpath(folder, SDK_HEADERS).split(os.sep)[0]
        for file in files:
            if library == "." or not file.endswith(".h"):
                continue
            with open(os.path.join(folder, file), encoding="utf-8", errors="replace") as f:
                text = re.sub(r"/\*.*?\*/|//[^\n]*|^[ \t]*#(?:[^\n]*\\\n)*[^\n]*", "", f.read(), flags=re.S | re.M)
            for m in re.finditer(r"\b(?!OS_DEF_GLOBAL)(\w+)\s*\(|\bextern\b[^;({]*?\b(\w+)\s*(?:\[[^;]*)?;"
                                 r"|\bOS_DEF_GLOBAL_(?:VAR|ARR)\([^,]*,\s*(\w+)|\}\s*([A-Z]+)\s*;", text):
                name = m[2] or m[3] and "OS_" + m[3] or m[4] or m[1]
                # Other headers can use the name too
                if name.startswith(library) or name not in names:
                    names[name] = library
    return names


def group_of(name, sdk, bits):
    """The part of the software that a symbol belongs to."""
    text = name.split("(")[0]
    plain = re.search(r"\w+$", text)
    plain = plain[0] if plain else text
    if "::" not in text:
        for candidate in (plain, plain[1:] if bits == 32 and plain.startswith("_") else plain):
            if candidate in sdk:
                return "Wii SDK " + sdk[candidate]
    if m := re.search(r"\bnw4r::(\w+)::", text):
        return "NW4R " + m[1]
    if "EGG::" in text:
        return "EGG"
    if re.search(r"\bI?RP[A-Z_]", text):
        return "Game (RP)"
    return "Other"


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--bits", type=int, choices=[32, 64], default=64)
    ap.add_argument("--config", choices=["Release", "Debug"], default="Release")
    ap.add_argument("--others", action="store_true")
    ap.add_argument("-j", "--jobs", type=int, default=min(8, os.cpu_count() or 4))
    ap.add_argument("--aurora", action="store_true")
    args = ap.parse_args()
    if args.aurora and (args.bits, args.config) != (64, "Release"):
        ap.error("Aurora is built as 64-bit Release only")
    args.others |= args.aurora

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

    failed = []
    if args.others:
        code, text = run(["cmake", "--build", name, "-j", str(args.jobs), "--target", "other_source", "--", "-k", "0"],
                         env, build + "/others.log")
        failed = sorted({source_of(l) for l in text.splitlines() if l.startswith("FAILED: ")} - {None})
        if code and not failed:
            sys.exit(text[-3000:])
        objects = objects_of(build, failed)
        print(f"whole source: {len(objects)} files compile, {len(failed)} do not")
        with open(build + "/all.rsp", "w", encoding="utf-8") as f:
            f.write("\n".join(f'"{o}"' for o in objects + ([aurora_library()] if args.aurora else [])))
        output = (["/subsystem:console", "/opt:ref", "/map", f"/out:{name}/{PROGRAM}"] if args.aurora
                  else ["/dll", f"/out:{name}/all_link_check.dll"])
        code, text = run(["link", "/nologo", "/incremental:no", *output, f"@{name}/all.rsp", "user32.lib"], env, build + "/link.log")
        if args.aurora and not code:
            copy_libraries(build)
            print(f"The program is {name}/{PROGRAM}")
            build_config(env, name)
    else:
        code, text = run(["cmake", "--build", name, "--target", TARGET], env, build + "/link.log")
    if not code:
        print("It links. Nothing is missing")
        return 0
    # The linker names an object file without its folder
    sources = collections.defaultdict(list)
    for path in objects_of(build, failed):
        sources[os.path.basename(path)].append(source_of(path))
    missing, users, doubles = {}, collections.defaultdict(set), set()
    for line in text.splitlines():
        if m := MISSING.search(line.rstrip()):
            # "readable name" (decorated name), or only a C name
            full = re.match(r'^"(.*)" \((\S+)\)$', m[1])
            readable, symbol = (full[1], full[2]) if full else (m[1], m[1])
            missing[symbol] = readable
            obj = os.path.basename(line.split(" : ")[0].replace("\\", "/"))
            users[symbol].add(" or ".join(sources.get(obj, [obj])))
        elif m := DOUBLE.search(line.rstrip()):
            doubles.add(m[1])
    if not missing and not doubles:
        sys.exit(text[-3000:])

    if (total := re.search(r"LNK1120: (\d+) unresolved", text)) and int(total[1]) != len(missing):
        sys.exit(f"The linker counts {total[1]} missing symbols, but {len(missing)} were read. See {name}/link.log")

    sdk = sdk_names()
    groups = collections.defaultdict(list)
    for symbol, readable in missing.items():
        groups[group_of(readable, sdk, args.bits)].append((readable, sorted(users[symbol])))
    lines = [f"{args.bits}-bit {args.config}: {len(missing)} missing symbols, {len(doubles)} defined twice"]
    summary = lines[:]
    for group, items in sorted(groups.items()):
        head = f"{len(items):5}  {group}"
        summary.append(head)
        lines += ["", head]
        lines += [f"    {readable}  [{len(by)}: {', '.join(by[:3])}{', ...' if len(by) > 3 else ''}]"
                  for readable, by in sorted(items)]
    if doubles:
        lines += ["", "Defined twice"] + ["    " + d for d in sorted(doubles)]
    if failed:
        lines += ["", "Not in the link, because they do not compile"] + ["    " + f for f in failed]
    report = "missing_aurora.txt" if args.aurora else "missing_all.txt" if args.others else "missing.txt"
    with open(f"{build}/{report}", "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines) + "\n")
    print("\n".join(summary) + f"\nsee {name}/{report}")
    return 1


if __name__ == "__main__":
    sys.exit(main())
