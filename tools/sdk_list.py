#!/usr/bin/env python3
"""Write docs/sdk_functions.md: what the port needs from the Wii SDK.

Run these first, the two sizes can run at the same time:

    python tools/link_check.py --bits 32            (and 64)
    python tools/link_check.py --bits 32 --others   (and 64)

The names come from the linker. A file that does not compile as 32-bit or as
64-bit cannot be linked, so its calls are read from its text instead.
"""

import collections
import os
import re
import sys

from link_check import ROOT, SDK_HEADERS, sdk_names

OUT = os.path.join(ROOT, "docs", "sdk_functions.md")
ENTRY = re.compile(r"    (\S+)  \[(\d+): ")


def read(path):
    """The text of a file"""
    with open(path, encoding="utf-8", errors="replace") as f:
        return f.read()


def without_comments(text):
    """C code without its comments, so that names in them do not count"""
    return re.sub(r"/\*.*?\*/|//[^\n]*", "", text, flags=re.S)


def files_in(folder, *endings):
    """All files with these endings, also in the folders below"""
    for parent, _, names in os.walk(folder):
        yield from (os.path.join(parent, n) for n in names if n.endswith(endings))


def linker_list(bits, report):
    """Library to {name: number of files}, and the files that are not linked."""
    path = os.path.join(ROOT, f"build/{bits}-Release/{report}")
    if not os.path.exists(path):
        sys.exit(f"{path} does not exist, run tools/link_check.py first")
    found, failed, library = collections.defaultdict(dict), set(), None
    for line in read(path).splitlines():
        if m := re.match(r" *\d+  (?:Wii SDK (\w+))?", line):
            if not line.startswith("    ") or re.match(r" +\d+  ", line):
                library = m[1]
                continue
        if line.startswith("Not in the link"):
            library = "failed"
        elif library == "failed" and line.strip():
            failed.add(line.strip())
        elif library and (m := ENTRY.match(line)):
            found[library][m[1][1:] if bits == 32 and m[1].startswith("_") else m[1]] = int(m[2])
    return found, failed


def main():
    known = sdk_names()
    # ARC, CNT, MEM and TPL are in the source, and OSReport is in main.cpp
    ours = set()
    for path in [os.path.join(ROOT, "src", "main.cpp"), *files_in(os.path.join(ROOT, "src", "revolution"), ".c")]:
        ours |= set(re.findall(r"^\w[\w \t*]*?\b(\w+)\([^;{]*\{", without_comments(read(path)), re.M))

    needed, not_linked = collections.defaultdict(dict), []
    for bits in (32, 64):
        found, failed = linker_list(bits, "missing_all.txt")
        not_linked.append(failed)
        for library, names in found.items():
            for name, count in names.items():
                if name not in ours:
                    needed[library][name] = max(count, needed[library].get(name, 0))
    bowling = {n for bits in (32, 64) for names in linker_list(bits, "missing.txt")[0].values() for n in names}

    inline = set()
    for path in files_in(SDK_HEADERS, ".h"):
        text = without_comments(read(path))
        inline |= set(re.findall(r"\binline\b[^;{]*?\b(\w+)\s*\(", text)) | set(re.findall(r"#\s*define\s+(\w+)\(", text))
    listed = {n for names in needed.values() for n in names}
    unread = sorted(not_linked[0] & not_linked[1])
    extra = collections.defaultdict(set)
    for source in unread:
        for name in re.findall(r"\b((?:C_)?[A-Z]{2,}\w+)\s*\(", without_comments(read(os.path.join(ROOT, source)))):
            if name in known and name not in listed | ours | inline and not name.startswith("DECL_"):
                extra[name].add(source)

    total = sum(len(n) for n in needed.values())
    lines = ["# Wii SDK functions that the port needs", "",
             "Written by `tools/sdk_list.py`. Do not edit it by hand.", "",
             f"The linker asks for {total} functions and variables of the SDK when it links the whole source. "
             "The number behind a name says how many files use it. Names in bold are used by Bowling or `RPUtility` "
             f"directly: {len(bowling & listed)} of them.", "",
             "| Library | Names |", "| --- | --- |"]
    order = sorted(needed, key=lambda l: (-len(needed[l]), l))
    lines += [f"| {l} | {len(needed[l])} |" for l in order]
    for library in order:
        lines += ["", f"## {library}", ""]
        lines += [f"- {'**' if n in bowling else ''}`{n}`{'**' if n in bowling else ''} {c}"
                  for n, c in sorted(needed[library].items())]
    lines += ["", "## Only in files that do not compile", "",
              f"{len(unread)} files compile neither as 32-bit nor as 64-bit. Their text calls these {len(extra)} "
              "functions, which are not in the lists above. This is a text search, so check it again when the files compile.", ""]
    lines += [f"- `{n}` ({known[n]}): {', '.join('`' + s + '`' for s in sorted(by))}" for n, by in sorted(extra.items())]
    with open(OUT, "w", encoding="utf-8", newline="\r\n") as f:
        f.write("\n".join(lines) + "\n")
    print(f"{total} names in {len(needed)} libraries, {len(extra)} more in {len(unread)} files that do not compile")


if __name__ == "__main__":
    main()
