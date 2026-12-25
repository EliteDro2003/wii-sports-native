#!/usr/bin/env python3
"""Download Aurora at a fixed commit and build it with MSVC, 64-bit only.

    python tools/aurora_build.py

The source goes to build/aurora-src and the result to build/aurora-64. Both are
not part of git. CMake downloads the libraries that Aurora needs, among them
finished programs for Dawn, SDL3 and nod. There is no such Dawn for 32-bit.

Then all of it becomes one DLL, build/aurora-dll/aurora.dll. The game replaces
operator new with its own heaps. In one program, Aurora would get its memory from
them too: it would stop before main, and lose its memory at the end of a scene.
"""

import os
import re
import subprocess
import sys

from link_check import AURORA_DLL, ROOT, aurora_static_libraries, run, vs_environment

URL = "https://github.com/encounter/aurora.git"
# docs/aurora.md compares this one with the game. Compare again after a change.
COMMIT = "f77492f74b0a81895511220bafa6bdc7e8bb9734"
SOURCE = os.path.join(ROOT, "build", "aurora-src")
BUILD = os.path.join(ROOT, "build", "aurora-64")


# Aurora declares it and uses it, but leaves it to the game. The one of the game is
# empty and not in the DLL.
REPORT = """#include <stdarg.h>
#include <stdio.h>
void OSReport(const char* msg, ...) {
    va_list args;
    va_start(args, msg);
    vfprintf(stderr, msg, args);
    va_end(args);
}
"""


def exports(env):
    """The C functions and variables of Aurora that its headers name."""
    words = set()
    for folder, _, names in os.walk(os.path.join(SOURCE, "include")):
        for name in names:
            with open(os.path.join(folder, name), encoding="utf-8", errors="replace") as f:
                words.update(re.findall(r"\w+", f.read()))
    libraries = [os.path.join(BUILD, n) for n in sorted(os.listdir(BUILD))
                 if n.startswith("aurora_") and n.endswith(".lib") and n != "aurora_main.lib"]
    code, text = run(["dumpbin", "/nologo", "/symbols", *libraries], env)
    if code:
        sys.exit(text[-3000:])
    found = {}
    for m in re.finditer(r"SECT\w+\s+notype( \(\))?\s+External\s+\| ([A-Za-z]\w*)\s*$", text, re.M):
        # The C library of MSVC defines printf, time and others in each object file
        if m[2] in words and not re.fullmatch(r"time|\w*(?:printf|scanf)\w*", m[2]):
            found[m[2]] = bool(m[1])
    return found


def make_dll(env):
    os.makedirs(AURORA_DLL, exist_ok=True)
    names = exports(env)
    with open(os.path.join(AURORA_DLL, "aurora.def"), "w", encoding="utf-8") as f:
        # Without DATA, a program could take the address of a jump for the variable
        f.write("LIBRARY aurora\nEXPORTS\n" +
                "".join(f"    {n}{'' if is_function else ' DATA'}\n" for n, is_function in sorted(names.items())))
    with open(os.path.join(AURORA_DLL, "aurora.rsp"), "w", encoding="utf-8") as f:
        f.write("\n".join(f'"{n}"' for n in aurora_static_libraries()))
    folder = os.path.relpath(AURORA_DLL, ROOT)
    with open(os.path.join(AURORA_DLL, "report.c"), "w", encoding="utf-8") as f:
        f.write(REPORT)
    code, text = run(["cl", "/nologo", "/c", "/O2", "/MD", f"/Fo{folder}/report.obj", f"{folder}/report.c"], env)
    if code:
        sys.exit(text)
    log = os.path.join(AURORA_DLL, "link.log")
    code, text = run(["link", "/nologo", "/dll", "/incremental:no", f"/def:{folder}/aurora.def",
                      f"/out:{folder}/aurora.dll", f"{folder}/report.obj", f"@{folder}/aurora.rsp"], env, log)
    if code:
        sys.exit(text[-3000:] + f"\naurora.dll does not link, see {log}")
    variables = [n for n, is_function in sorted(names.items()) if not is_function]
    print(f"aurora.dll has {len(names) - len(variables)} functions and {len(variables)} variables")


def main():
    env = vs_environment(64)

    if not os.path.isdir(SOURCE):
        subprocess.run(["git", "init", "-q", SOURCE], check=True)
        subprocess.run(["git", "-C", SOURCE, "remote", "add", "origin", URL], check=True)
    head = subprocess.run(["git", "-C", SOURCE, "rev-parse", "-q", "--verify", "HEAD"], capture_output=True, text=True)
    if head.stdout.strip() != COMMIT:
        subprocess.run(["git", "-C", SOURCE, "fetch", "-q", "--depth", "1", "origin", COMMIT], check=True)
        subprocess.run(["git", "-C", SOURCE, "-c", "advice.detachedHead=false", "checkout", "-q", COMMIT], check=True)

    os.makedirs(BUILD, exist_ok=True)
    for name, args in (
        ("configure", ["cmake", "-S", SOURCE, "-B", BUILD, "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release",
                       "-DAURORA_RVL=ON", "-DAURORA_ENABLE_EXAMPLES=OFF", "-DAURORA_ENABLE_TESTS=OFF"]),
        ("build", ["cmake", "--build", BUILD]),
    ):
        log = os.path.join(BUILD, name + ".log")
        code, text = run(args, env, log)
        if code:
            errors = [line for line in text.splitlines() if "error" in line.lower()]
            sys.exit("\n".join(errors[:30] or text.splitlines()[-30:]) + f"\n{name} failed, see {log}")
    make_dll(env)
    print(f"Aurora is in {os.path.relpath(BUILD, ROOT)} and {os.path.relpath(AURORA_DLL, ROOT)}")


if __name__ == "__main__":
    main()
