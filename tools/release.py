"""Makes the ZIP of a release from a finished build.

    python tools/link_check.py --aurora
    python tools/release.py v0.1.0

The result is build/release/wii-sports-native-<version>-windows-x64.zip. Only the files that are
listed here go into it, so no save data, settings, disc image or picture of the game gets in.
"""

import argparse
import glob
import hashlib
import os
import re
import shutil
import sqlite3
import sys
import zipfile

from link_check import ROOT, vs_environment

BUILD = os.path.join(ROOT, "build", "64-Release")
DEPS = os.path.join(ROOT, "build", "aurora-64", "_deps")
PROGRAMS = ["wii-sports.exe", "wii-sports-config.exe", "aurora.dll", "SDL3.dll", "webgpu_dawn.dll", "dxcompiler.dll",
            "dxil.dll", "nod.dll", "libpng16.dll", "zlib1.dll"]
# So that a new player waits less for shaders. Not in the repository, see tools/shader_list.py
SHADERS = "initial_pipeline_cache.db"
# The runtime of Visual C++. Microsoft allows to ship these files with a program
RUNTIME = ["msvcp140.dll", "msvcp140_atomic_wait.dll", "vcruntime140.dll", "vcruntime140_1.dll"]
# The texts that are not in licenses/ come with the source of the libraries
LICENSES = {
    "abseil": "abseil-cpp-src/LICENSE",
    "fmt": "fmt-src/LICENSE",
    "freetype": "freetype-src/LICENSE.TXT",
    "freetype-FTL": "freetype-src/docs/FTL.TXT",
    "imgui": "imgui-src/LICENSE.txt",
    "nlohmann-json": "nlohmann_json-src/LICENSE.MIT",
    "libpng": "png-src/LICENSE",
    "SDL3": "sdl3_prebuilt-src/licenses/SDL3/LICENSE.txt",
    "tracy": "tracy-src/LICENSE",
    "xxhash": "xxhash-src/LICENSE",
    "zlib": "zlib-src/LICENSE.md",
    "zstd": "zstd-src/LICENSE",
}
README = """Wii Sports PC port for Windows, {version}
https://github.com/EliteDro2003/wii-sports-native

It contains no game files. You need a disc image of your own copy of Wii
Sports, US Revision 1 (RSPE01).

How to start
1. Unpack the whole ZIP into a folder of its own, not into "Program Files".
2. Start wii-sports-config.exe. "Launch" asks for your disc image the first
   time. If the image lies in this folder, the program finds it and renames an
   .iso to game.iso.
3. To pair a Wii Remote, hold 1 and 2 on it when the program asks for it.

The program is not signed, so Windows may warn before the first start.

Controls
The sports need the motion of a real Wii Remote, and Boxing also a Nunchuk.
The menus work with the mouse: left button or Space is A, right button is B.

Your files
The save data is in the folder "save", and your own Miis are in "miis". Copy
both and settings.ini into the folder of a newer version. If the picture is
wrong, delete the folder "cache".

The first start
The program prepares its graphics in the background, which takes up to about a
minute. The sport that you pick comes first. Short stops can happen until then.

Something does not work? See docs/wii_remote.md in the repository, or open an
issue there. Never attach a disc image.

Licenses
The port's own code is CC0 1.0, see LICENSE.txt. The folder "licenses" has the
licenses of the libraries. The Bluetooth headers from Android in the program
are under Apache-2.0.txt.

This is an unofficial fan project. It is not affiliated with or endorsed by
Nintendo. Wii and Wii Sports are trademarks of Nintendo. There is no warranty.
"""


def copy_shaders(folder):
    """Adds the starter list of shaders, after a look at what is in it"""
    path = os.path.join(BUILD, SHADERS)
    if not os.path.isfile(path):
        sys.exit(f"{SHADERS} is missing. Play each sport, then run tools/shader_list.py with the caches")
    shutil.copyfile(path, os.path.join(folder, SHADERS))
    with sqlite3.connect(f"file:{path}?mode=ro".replace("\\", "/"), uri=True) as db:
        tables = {name for name, in db.execute("SELECT name FROM sqlite_master WHERE type = 'table'")}
        if tables != {"aurora_schema", "pipeline_cache", "pipeline_groups"}:
            sys.exit(f"{SHADERS} has other tables than a list with sports: {', '.join(sorted(tables))}")
        num, = db.execute("SELECT count(*) FROM pipeline_cache").fetchone()
        labelled, = db.execute("SELECT count(*) FROM pipeline_groups").fetchone()
    print(f"{num} shaders in the starter list, {labelled} with a sport")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("version", help="such as v0.1.0")
    version = ap.parse_args().version
    if not re.fullmatch(r"v\d+\.\d+\.\d+", version):
        sys.exit("The version has to look like v0.1.0")
    name = f"wii-sports-native-{version}"
    folder = os.path.join(ROOT, "build", "release", name)
    shutil.rmtree(folder, ignore_errors=True)
    os.makedirs(os.path.join(folder, "licenses"))

    for file in PROGRAMS:
        shutil.copy2(os.path.join(BUILD, file), folder)
    copy_shaders(folder)
    redist = next(v for k, v in vs_environment(64).items() if k.upper() == "VCTOOLSREDISTDIR")
    for file in RUNTIME:
        shutil.copy2(glob.glob(os.path.join(redist, "x64", "Microsoft.VC*.CRT", file))[0], folder)
    shutil.copytree(os.path.join(ROOT, "assets", "credits"), os.path.join(folder, "credits"))
    shutil.copyfile(os.path.join(ROOT, "LICENSE"), os.path.join(folder, "LICENSE.txt"))
    for file in glob.glob(os.path.join(ROOT, "licenses", "*.txt")):
        shutil.copy2(file, os.path.join(folder, "licenses"))
    for library, path in LICENSES.items():
        shutil.copyfile(os.path.join(DEPS, path), os.path.join(folder, "licenses", library + ".txt"))
    with open(os.path.join(folder, "README.txt"), "w", encoding="utf-8", newline="\r\n") as f:
        f.write(README.format(version=version))

    # The name of the folder on this PC does not belong into a public file
    for file in [*PROGRAMS, SHADERS]:
        with open(os.path.join(folder, file), "rb") as f:
            data = f.read().replace(b"\0", b"").lower()
        for text in (ROOT, ROOT.replace("\\", "/"), os.path.expanduser("~")):
            if text.lower().encode() in data:
                sys.exit(f"{file} contains the path {text}")

    path = folder + "-windows-x64.zip"
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        for base, _, files in sorted(os.walk(folder)):
            for file in sorted(files):
                full = os.path.join(base, file)
                z.write(full, os.path.join(name, os.path.relpath(full, folder)))
    with open(path, "rb") as f:
        digest = hashlib.sha256(f.read()).hexdigest()
    print(f"{os.path.relpath(path, ROOT)}: {os.path.getsize(path) / 1e6:.1f} MB\nSHA-256 {digest}")


if __name__ == "__main__":
    main()
