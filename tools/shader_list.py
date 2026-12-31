#!/usr/bin/env python3
"""Merges shader caches into the starter list that the game reads.

Usage: python tools/shader_list.py CACHE [CACHE ...] [-o FILE]

Aurora makes a shader when the game first needs it, and the picture stops for
that time. It reads the list initial_pipeline_cache.db next to the program at
every start, and makes the shaders in it in the background. This tool makes
that file from the pipeline_cache.db of finished play sessions. The more of the
game they have seen, the more it covers. Without -o, the file goes next to the
program.

Aurora also notes which sport used a shader (src/port/PortShaders.cpp), and the
list keeps that. The game makes the shaders of the picked sport first. A shader
without a sport comes after them, so play each sport with this version once.

The list has only settings of the graphics chip, no pictures or sounds. Make it
again when Aurora changes the version of its settings: it leaves out old ones.
"""

import argparse
import os
import sqlite3
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TARGET = os.path.join(ROOT, "build", "64-Release", "initial_pipeline_cache.db")
COLUMNS = "type, hash, config_version, config_size, config, first_frame_used"
GROUPS = ["menus", "Baseball", "Tennis", "Golf", "Boxing", "Bowling"]  # One bit each, as in PortShaders.cpp
GROUP_TABLE = ("CREATE TABLE pipeline_groups(type INTEGER NOT NULL, hash INTEGER NOT NULL, groups INTEGER NOT NULL, "
               "PRIMARY KEY (type, hash))")


def open_cache(path):
    """Only for reading, so that a cache of the player cannot change"""
    return sqlite3.connect("file:" + os.path.abspath(path).replace("\\", "/") + "?mode=ro", uri=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("caches", nargs="+")
    parser.add_argument("-o", "--output", default=TARGET)
    args = parser.parse_args()

    rows, groups, schema, value = {}, {}, None, None
    for path in args.caches:
        cache = open_cache(path)
        if schema is None:
            schema = [s for s, in cache.execute("SELECT sql FROM sqlite_master WHERE sql IS NOT NULL "
                                                 "AND name <> 'pipeline_groups' ORDER BY type DESC")]
            value = cache.execute("SELECT value FROM aurora_schema").fetchone()[0]
        elif value != cache.execute("SELECT value FROM aurora_schema").fetchone()[0]:
            sys.exit(f"{path} is from another version of Aurora")
        before = len(rows)
        for row in cache.execute(f"SELECT {COLUMNS} FROM pipeline_cache"):
            old = rows.get(row[:2])
            if old is None or row[5] < old[5]:
                rows[row[:2]] = row
        if cache.execute("SELECT 1 FROM sqlite_master WHERE name = 'pipeline_groups'").fetchone():
            for *key, bits in cache.execute("SELECT type, hash, groups FROM pipeline_groups"):
                groups[tuple(key)] = groups.get(tuple(key), 0) | bits
        cache.close()
        print(f"{len(rows) - before:5} new from {path}")
    newest = {}
    for row in rows.values():
        newest[row[0]] = max(newest.get(row[0], 0), row[2])
    keep = sorted((r for r in rows.values() if r[2] == newest[r[0]]), key=lambda r: (r[5], r[0], r[1]))

    temporary = args.output + ".new"
    if os.path.exists(temporary):
        os.remove(temporary)
    result = sqlite3.connect(temporary)
    for sql in schema:
        result.execute(sql)
    result.execute("INSERT INTO aurora_schema VALUES (?)", (value,))
    result.executemany("INSERT INTO pipeline_cache VALUES (?, ?, ?, ?, ?, ?)", keep)
    result.execute(GROUP_TABLE)
    used = [groups.get(row[:2], 0) for row in keep]
    result.executemany("INSERT INTO pipeline_groups VALUES (?, ?, ?)",
                       [(*row[:2], bits) for row, bits in zip(keep, used) if bits])
    result.commit()
    result.execute("VACUUM")
    result.close()
    os.replace(temporary, args.output)
    print(f"{len(keep)} shaders in {args.output}")
    print(", ".join(f"{name} {sum(bits >> i & 1 for bits in used)}" for i, name in enumerate(GROUPS)) +
          f", without a sport {used.count(0)}")


if __name__ == "__main__":
    main()
