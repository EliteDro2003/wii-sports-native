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
# Our fixes for Aurora. docs/aurora.md says what they do
PATCH = os.path.join(ROOT, "tools", "aurora.patch")
BUILD = os.path.join(ROOT, "build", "aurora-64")
GLUE = [os.path.join(ROOT, "src", "port_aurora", n) for n in ("PortAurora.cpp", "PortPair.cpp", "PortRemote.cpp",
                                                              "PortRemoteSound.cpp", "PortRemoteWindow.cpp")]

# The port has its own versions of these. The DLL gives them out as AuroraGX...
RENAMED = {"GXInit", "GXCopyDisp", "GXDrawDone", "GXSetDrawDoneCallback", "KPADEnableDPD", "KPADDisableDPD", "WPADControlMotor",
           "DVDReadAsyncPrio", "DVDCancel", "DVDClose"}
# The same, but Aurora's do nothing. The game cannot use the variables of a DLL,
# so the screen modes are in src/port/PortGraphics.cpp
LEFT_OUT = {"WPADIsSpeakerEnabled", "WPADControlSpeaker", "WPADCanSendStreamData", "WPADSendStreamData",
            "WPADGetSpeakerVolume", "WPADSetSpeakerVolume",
            "DVDReadPrio", "DVDCancelAsync", "GXSetDrawSync", "VIInit", "VIFlush", "VIGetTvFormat",
            "GXNtsc480Int", "GXNtsc480IntDf", "GXMpal480IntDf", "GXPal528IntDf"}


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
    """Links the static libraries and src/port_aurora to one DLL. aurora.def lists the names that the
    game can use. The ones in RENAMED get "Aurora" in front, because the port has its own versions"""
    os.makedirs(AURORA_DLL, exist_ok=True)
    names = {n: f for n, f in exports(env).items() if n not in LEFT_OUT}
    if lost := RENAMED - names.keys():
        sys.exit(f"Aurora does not have {sorted(lost)} any more")
    glue = []
    for path in GLUE:
        with open(path, encoding="utf-8") as f:
            glue += re.findall(r"^\w[\w ]*\b(PortAurora\w+)\(", f.read().partition('extern "C" {')[2], re.M)
    with open(os.path.join(AURORA_DLL, "aurora.def"), "w", encoding="utf-8") as f:
        # Without DATA, a program could take the address of a jump for the variable
        f.write("LIBRARY aurora\nEXPORTS\n" +
                "".join(f"    {'Aurora' + n + '=' + n if n in RENAMED else n}{'' if is_function else ' DATA'}\n"
                        for n, is_function in sorted(names.items())) +
                "".join(f"    {n}\n" for n in sorted(glue)))
    with open(os.path.join(AURORA_DLL, "aurora.rsp"), "w", encoding="utf-8") as f:
        f.write("\n".join(f'"{n}"' for n in aurora_static_libraries()))
    folder = os.path.relpath(AURORA_DLL, ROOT)
    with open(os.path.join(AURORA_DLL, "report.c"), "w", encoding="utf-8") as f:
        f.write(REPORT)
    code, text = run(["cl", "/nologo", "/c", "/O2", "/MD", f"/Fo{folder}/report.obj", f"{folder}/report.c"], env)
    if code:
        sys.exit(text)
    # The glue uses headers of Aurora, so it needs the options of Aurora
    code, text = run(["ninja", "-C", BUILD, "-t", "commands", "aurora_gx.lib"], env)
    command = next((c for c in text.splitlines() if c.endswith("GXVert.cpp")), None)
    if not command:
        sys.exit("Aurora's build has no command for GXVert.cpp")
    command = re.sub(r"/F[od]\S+", "", command.rsplit(" ", 1)[0])
    objects = []
    for path in GLUE:
        objects.append(f"{folder}/{os.path.basename(path)[:-4]}.obj")
        full = f'{command} /I"{ROOT}\\include" /I"{SOURCE}\\lib" /Fo"{ROOT}/{objects[-1]}" "{path}"'
        done = subprocess.run(full, cwd=BUILD, env=env, shell=True, capture_output=True, text=True, errors="replace")
        if done.returncode:
            sys.exit(done.stdout[-3000:] + done.stderr[-3000:])
    log = os.path.join(AURORA_DLL, "link.log")
    code, text = run(["link", "/nologo", "/dll", "/incremental:no", f"/def:{folder}/aurora.def",
                      f"/out:{folder}/aurora.dll", f"{folder}/report.obj", *objects, f"@{folder}/aurora.rsp"], env, log)
    if code:
        sys.exit(text[-3000:] + f"\naurora.dll does not link, see {log}")
    variables = [n for n, is_function in sorted(names.items()) if not is_function]
    print(f"aurora.dll has {len(names) - len(variables)} functions and {len(variables)} variables")


def apply_patch():
    """Puts tools/aurora.patch on the source, if it is not there yet"""
    git = ["git", "-C", SOURCE]
    if subprocess.run([*git, "apply", "--reverse", "--check", PATCH], capture_output=True).returncode == 0:
        return  # Already there. The files keep their dates, so Ninja builds nothing twice
    if subprocess.run([*git, "diff", "--quiet", "HEAD"]).returncode:
        # An older patch, or changes made by hand. "git stash list" shows them
        print("Aurora's source has other changes. They go to git stash")
        subprocess.run([*git, "-c", "user.name=aurora_build", "-c", "user.email=", "stash", "-q"], check=True)
    subprocess.run([*git, "apply", PATCH], check=True)


def main():
    env = vs_environment(64)

    if not os.path.isdir(SOURCE):
        subprocess.run(["git", "init", "-q", SOURCE], check=True)
        subprocess.run(["git", "-C", SOURCE, "remote", "add", "origin", URL], check=True)
    head = subprocess.run(["git", "-C", SOURCE, "rev-parse", "-q", "--verify", "HEAD"], capture_output=True, text=True)
    if head.stdout.strip() != COMMIT:
        subprocess.run(["git", "-C", SOURCE, "fetch", "-q", "--depth", "1", "origin", COMMIT], check=True)
        subprocess.run(["git", "-C", SOURCE, "-c", "advice.detachedHead=false", "checkout", "-q", COMMIT], check=True)
    apply_patch()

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
