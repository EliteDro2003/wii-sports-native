"""Puts redrawn pictures into the archive of the strap screen.

    python tools/strap_pictures.py ARCHIVE PICTURES OUT

ARCHIVE is strap.szs from the player's disc, PICTURES a folder with PNG files that
have the names of the pictures in the archive (ht_strap_00.png and so on), and OUT
the new archive. The game takes it from "pictures/strap.szs" next to the program.
The layout sets the size on the screen, so the pictures can have any size.

All of these files come from the game. Never put one of them in git.
"""

import multiprocessing
import os
import struct
import sys
import zlib

LEVELS = 4  # The picture and three smaller copies, for small windows
I8, RGBA8 = 1, 6


def unpack(data):
    """Yaz0"""
    size = struct.unpack(">I", data[4:8])[0]
    out = bytearray()
    at = 16
    while len(out) < size:
        flags = data[at]
        at += 1
        for bit in range(7, -1, -1):
            if len(out) >= size:
                break
            if flags >> bit & 1:
                out.append(data[at])
                at += 1
                continue
            code = data[at] << 8 | data[at + 1]
            at += 2
            back = (code & 0xFFF) + 1
            if code >> 12:
                num = (code >> 12) + 2
            else:
                num = data[at] + 18
                at += 1
            for _ in range(num):
                out.append(out[-back])
    return out


def pack(data):
    """Yaz0 without any compression"""
    parts = [b"Yaz0" + struct.pack(">I", len(data)) + bytes(8)]
    for at in range(0, len(data), 8):
        parts.append(b"\xff")
        parts.append(data[at:at + 8])
    return b"".join(parts)


def nodes(archive):
    """The place of each file's entry in a U8 archive, by its name"""
    root = struct.unpack(">I", archive[4:8])[0]
    num = struct.unpack(">I", archive[root + 8:root + 12])[0]
    out = {}
    for i in range(1, num):
        node = root + i * 12
        kind = struct.unpack(">I", archive[node:node + 4])[0]
        name = root + num * 12 + (kind & 0xFFFFFF)
        if kind >> 24 == 0:
            out[archive[name:archive.index(b"\0", name)].decode("ascii")] = node
    return out


def get(archive, node):
    """The file at this entry of an archive"""
    start, size = struct.unpack(">II", archive[node + 4:node + 12])
    return bytes(archive[start:start + size])


def replace(archive, node, data):
    """At the end. The old file stays in the archive, and nothing uses it"""
    archive.extend(bytes(-len(archive) % 32))
    archive[node + 4:node + 12] = struct.pack(">II", len(archive), len(data))
    archive.extend(data)


def read_png(path):
    """Width, height and RGBA, for 8 bits per color"""
    data = open(path, "rb").read()
    at, packed = 8, b""
    while at < len(data):
        size, kind = struct.unpack(">I4s", data[at:at + 8])
        if kind == b"IHDR":
            width, height, bits, color, _, _, lace = struct.unpack(">IIBBBBB", data[at + 8:at + 21])
        elif kind == b"IDAT":
            packed += data[at + 8:at + 8 + size]
        at += size + 12
    if bits != 8 or color not in (2, 6) or lace:
        sys.exit(f"{path}: not RGB or RGBA with 8 bits")
    num = 3 if color == 2 else 4
    raw = zlib.decompress(packed)
    stride = width * num
    old = bytearray(stride)
    rows = []
    for y in range(height):
        start = y * (stride + 1)
        kind = raw[start]
        row = bytearray(raw[start + 1:start + 1 + stride])
        if kind == 1:
            for i in range(num, stride):
                row[i] = row[i] + row[i - num] & 255
        elif kind == 2:
            row = bytearray(a + b & 255 for a, b in zip(row, old))
        elif kind == 3:
            for i in range(stride):
                row[i] = row[i] + ((row[i - num] if i >= num else 0) + old[i]) // 2 & 255
        elif kind == 4:
            for i in range(stride):
                a, c = (row[i - num], old[i - num]) if i >= num else (0, 0)
                b = old[i]
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                row[i] = row[i] + (a if pa <= pb and pa <= pc else b if pb <= pc else c) & 255
        rows.append(row)
        old = row
    pixels = b"".join(rows)
    if num == 3:
        out = bytearray(b"\xff" * (width * height * 4))
        for i in range(3):
            out[i::4] = pixels[i::3]
        pixels = bytes(out)
    return width, height, [pixels[i::4] for i in range(4)]


def halve(plane, width, height):
    """One color of a picture at half the size. Each dot is the mean of four"""
    out = bytearray()
    for y in range(height // 2):
        a = plane[y * 2 * width:y * 2 * width + width // 2 * 2]
        b = plane[(y * 2 + 1) * width:(y * 2 + 1) * width + width // 2 * 2]
        out += bytes((p + q + r + s + 2) // 4 for p, q, r, s in zip(a[::2], a[1::2], b[::2], b[1::2]))
    return bytes(out)


def encode(planes, width, height, form):
    """Blocks of the Wii: 8 x 4 dots, or 4 x 4 with two halves of 32 bytes"""
    block = 8 if form == I8 else 4
    wide = (width + block - 1) // block * block
    high = (height + 3) // 4 * 4
    grown = []
    for plane in planes:
        rows = [plane[y * width:(y + 1) * width] for y in range(height)]
        rows = [row + row[-1:] * (wide - width) for row in rows]
        grown.append(rows + rows[-1:] * (high - height))
    out = []
    for y in range(0, high, 4):
        for x in range(0, wide, block):
            if form == I8:
                out += [grown[0][y + i][x:x + 8] for i in range(4)]
                continue
            r, g, b, a = (b"".join(plane[y + i][x:x + 4] for i in range(4)) for plane in grown)
            part = bytearray(64)
            part[0:32:2], part[1:32:2], part[32:64:2], part[33:64:2] = a, r, g, b
            out.append(bytes(part))
    return b"".join(out)


def make(job):
    """Makes a TPL file from a PNG file, with smaller copies for a small picture on the screen.
    "old" is the file that it replaces, which tells the format"""
    name, path, old = job
    head = struct.unpack(">I", old[struct.unpack(">I", old[8:12])[0]:][:4])[0]
    form = I8 if struct.unpack(">I", old[head + 4:head + 8])[0] == I8 else RGBA8
    width, height, planes = read_png(path)
    size = f"{width} x {height}"
    if form == I8:
        planes = planes[:1]
    data = b""
    level = (width, height)
    for i in range(LEVELS):
        data += encode(planes, *level, form)
        if i < LEVELS - 1:
            planes = [halve(plane, *level) for plane in planes]
            level = (level[0] // 2, level[1] // 2)
    # One picture: its descriptor, its header, and the dots at 64. Smooth between the
    # copies. The layout code of the game cannot store an LOD bias below 0
    wrap = old[head + 12:head + 20]
    header = struct.pack(">HHII", height, width, form, 64) + wrap + struct.pack(">IIfBBBB", 5, 1, 0.0, 0, 0, LEVELS - 1, 0)
    top = struct.pack(">IIIII", 0x0020AF30, 1, 12, 20, 0) + header
    return name, top + bytes(64 - len(top)) + data, size


def main():
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    source, folder, target = sys.argv[1:]
    outer = unpack(open(source, "rb").read())
    place = nodes(outer)["strap.arc"]
    inner = bytearray(get(outer, place))
    files = nodes(inner)
    jobs = []
    for name in files:
        path = os.path.join(folder, name[:-4] + ".png")
        if name.endswith(".tpl") and os.path.exists(path):
            jobs.append((name, path, get(inner, files[name])))
    with multiprocessing.Pool(4) as pool:
        for name, data, size in pool.imap(make, jobs):
            replace(inner, files[name], data)
            print(f"{name}: {size}")
    replace(outer, place, bytes(inner))
    os.makedirs(os.path.dirname(os.path.abspath(target)), exist_ok=True)
    open(target, "wb").write(pack(bytes(outer)))
    print(f"{target}: {len(outer) / 1e6:.1f} MB")


if __name__ == "__main__":
    main()
