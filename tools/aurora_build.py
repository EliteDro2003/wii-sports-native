#!/usr/bin/env python3
"""Download Aurora at a fixed commit and build it with MSVC, 64-bit only.

    python tools/aurora_build.py

The source goes to build/aurora-src and the result to build/aurora-64. Both are
not part of git. CMake downloads the libraries that Aurora needs, among them
finished programs for Dawn, SDL3 and nod. There is no such Dawn for 32-bit.
"""

import os
import subprocess
import sys

from link_check import ROOT, run, vs_environment

URL = "https://github.com/encounter/aurora.git"
# docs/aurora.md compares this one with the game. Compare again after a change.
COMMIT = "f77492f74b0a81895511220bafa6bdc7e8bb9734"
SOURCE = os.path.join(ROOT, "build", "aurora-src")
BUILD = os.path.join(ROOT, "build", "aurora-64")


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
    print(f"Aurora is in {os.path.relpath(BUILD, ROOT)}")


if __name__ == "__main__":
    main()
