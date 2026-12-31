#include <port/PortEndian.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

// The class PortEndian, and the formats that need only a few lines each:
// archives, textures, lights, collision, maps, fonts and messages. Effects,
// layouts, models, sounds and the face library have files of their own
// (PortEndian*.cpp).
//
// A loader can call these functions twice for one file. Formats of NW4R have a
// mark for the byte order. For the others, a number that is always small tells
// it: in the wrong order it is huge.

/******************************************************************************
 * PortEndian
 ******************************************************************************/
PortEndian::PortEndian(void* pBase, u32 size)
    : mpBase(static_cast<u8*>(pBase)), mSize(size),
      mpDone(static_cast<u8*>(std::calloc(size / 8 + 1, 1))) {
    if (mpDone == NULL) {
        std::fprintf(stderr, "PortEndian: no memory\n");
        std::abort();
    }
}

PortEndian::~PortEndian() {
    std::free(mpDone);
}

// Marks bytes as turned. rTurn says whether they were not turned before
bool PortEndian::Take(u32 offset, u32 size, bool& rTurn) {
    if (offset > mSize || size > mSize - offset) {
        std::fprintf(stderr, "PortEndian: offset %x, but the file has %x bytes\n",
                     offset, mSize);
        return false;
    }
    // The names of a sound archive have numbers at odd offsets
    rTurn = (mpDone[offset / 8] & 1 << offset % 8) == 0;
    for (u32 i = offset; i < offset + size; i++) {
        mpDone[i / 8] |= 1 << i % 8;
    }
    return true;
}

// A byte has no order. This only checks the size of the file
u8 PortEndian::Byte(u32 offset) {
    return offset < mSize ? mpBase[offset] : 0;
}

u16 PortEndian::Half(u32 offset) {
    bool turn = false;
    if (!Take(offset, 2, turn)) {
        return 0;
    }
    u16& rValue = *reinterpret_cast<u16*>(mpBase + offset);
    if (turn) {
        rValue = ReadHalf(mpBase, offset);
    }
    return rValue;
}

u32 PortEndian::Word(u32 offset) {
    bool turn = false;
    if (!Take(offset, 4, turn)) {
        return 0;
    }
    u32& rValue = *reinterpret_cast<u32*>(mpBase + offset);
    if (turn) {
        rValue = ReadWord(mpBase, offset);
    }
    return rValue;
}

void PortEndian::Halves(u32 offset, u32 count) {
    for (u32 i = 0; i < count && offset + i * 2 < mSize; i++) {
        Half(offset + i * 2);
    }
}

void PortEndian::Words(u32 offset, u32 count) {
    for (u32 i = 0; i < count && offset + i * 4 < mSize; i++) {
        Word(offset + i * 4);
    }
}

// These two read the high byte first, wherever the number is
u16 PortEndian::ReadHalf(const void* pData, u32 offset) {
    const u8* p = static_cast<const u8*>(pData) + offset;
    return p[0] << 8 | p[1];
}

u32 PortEndian::ReadWord(const void* pData, u32 offset) {
    const u8* p = static_cast<const u8*>(pData) + offset;
    return static_cast<u32>(p[0]) << 24 | p[1] << 16 | p[2] << 8 | p[3];
}

bool PortEndian::IsTurnedFile(const void* pFile) {
    // The byte order mark reads FE FF in a file of the Wii
    return ReadHalf(pFile, 4) != 0xFEFF;
}

void PortEndian::FileHeader() {
    Word(0x0); // Signature
    Half(0x4); // Byte order
    Half(0x6); // Version
    Word(0x8); // File size
    Half(0xC); // Header size
    Half(0xE); // Number of blocks
}

void PortEndian::BlockHeaders() {
    u32 offset = Half(0xC);
    for (u32 i = 0; i < Half(0xE); i++) {
        Word(offset);
        const u32 size = Word(offset + 4);
        if (size < 8) {
            break;
        }
        offset += size;
    }
}

/******************************************************************************
 * Archives and textures
 ******************************************************************************/
void PortEndianArchive(void* pFile) {
    if (PortEndian::ReadWord(pFile, 0) != 0x55AA382D) {
        return;
    }
    PortEndian file(pFile, PortEndian::ReadWord(pFile, 4) +
                               PortEndian::ReadWord(pFile, 8));
    file.Words(0, 8);

    const u32 nodes = file.Word(0x4);
    const u32 count = file.Word(nodes + 8);
    file.Words(nodes, count * 3);
}

// A TPL file: a table of pictures. The offsets lead to the header of the
// picture and to the header of its palette, which can be missing
void PortEndianTexturePalette(void* pFile) {
    if (PortEndian::ReadWord(pFile, 0) != 0x0020AF30) {
        return;
    }
    const u32 count = PortEndian::ReadWord(pFile, 4);
    const u32 table = PortEndian::ReadWord(pFile, 8);

    // The file does not say how long it is
    u32 size = table + count * 8;
    for (u32 i = 0; i < count; i++) {
        const u32 texture = PortEndian::ReadWord(pFile, table + i * 8);
        const u32 palette = PortEndian::ReadWord(pFile, table + i * 8 + 4);
        size = texture + 0x24 > size ? texture + 0x24 : size;
        size = palette + 0xC > size ? palette + 0xC : size;
    }

    PortEndian file(pFile, size);
    file.Words(0, 3);
    for (u32 i = 0; i < count; i++) {
        const u32 texture = file.Word(table + i * 8);
        const u32 palette = file.Word(table + i * 8 + 4);
        if (texture != 0) {
            file.Halves(texture, 2);
            file.Words(texture + 0x4, 7);
        }
        if (palette != 0) {
            file.Half(palette);
            file.Words(palette + 0x4, 2);
        }
    }
}

void PortEndianTextureImage(void* pFile) {
    // The picture starts close behind the header. The offset looks huge when it
    // is already turned
    const u32 offset = PortEndian::ReadWord(pFile, 0x1C);
    if (offset == 0 || offset > 0xFFFF) {
        return;
    }
    PortEndian file(pFile, 0x20);
    file.Halves(0x2, 2);
    file.Half(0xA);
    file.Word(0xC);
    file.Half(0x1A);
    file.Word(0x1C);
}

/******************************************************************************
 * Lights
 ******************************************************************************/
namespace {

// One file of lights at the offset "base". The four letters at its start tell
// the kind. A set (LGHT, LMAP) has more files inside, so this calls itself
void LightFile(PortEndian& rFile, const u8* pFile, u32 base) {
    const char* pKind = reinterpret_cast<const char*>(pFile + base);
    const u8 version = rFile.Byte(base + 0x8);
    const u32 size = rFile.Word(base + 0x4);
    const u32 data = base + 0x10;

    if (std::memcmp(pKind, "LGHT", 4) == 0) {
        const u32 START[] = {0x30, 0x48, 0x28};
        const u32 count = rFile.Half(data);
        if (version == 2) {
            rFile.Half(data + 0x2);
        }
        for (u32 i = 0; version <= 2 && i < count; i++) {
            LightFile(rFile, pFile, base + START[version] + i * 0x50);
        }
    } else if (std::memcmp(pKind, "LOBJ", 4) == 0) {
        rFile.Halves(data + 0x4, 2);
        rFile.Words(data + 0x8, 7);
        rFile.Words(data + 0x2C, 3);
    } else if (std::memcmp(pKind, "LMAP", 4) == 0) {
        const u32 count = rFile.Half(data);
        u32 texture = base + 0x20;
        for (u32 i = 0; i < count; i++) {
            LightFile(rFile, pFile, texture);
            texture += rFile.Word(texture + 0x4);
        }
    } else if (std::memcmp(pKind, "LTEX", 4) == 0) {
        const u32 count = rFile.Half(data);
        rFile.Word(data + 0x28);
        for (u32 i = 0; i < count; i++) {
            rFile.Word(data + 0x2C + i * 8);
        }
    } else if (std::memcmp(pKind, "PBLM", 4) == 0) {
        rFile.Word(data);
        rFile.Halves(data + 0xC, 2);
        rFile.Words(data + 0x10, 24);
        if (size >= 0xA4) { // Version 0 is shorter
            rFile.Words(data + 0x8C, 2);
        }
    }
}

} // namespace

void PortEndianLights(void* pFile) {
    // There is no mark. A size looks huge in the wrong order
    const u32 size = PortEndian::ReadWord(pFile, 0x4);
    if (size > 0xFFFFFF) {
        return;
    }
    // The size of a light map does not count its textures
    u32 end = size;
    const u8* pBytes = static_cast<const u8*>(pFile);
    if (std::memcmp(pBytes, "LMAP", 4) == 0) {
        end = 0x20;
        for (u32 i = PortEndian::ReadHalf(pFile, 0x10); i != 0; i--) {
            end += PortEndian::ReadWord(pFile, end + 0x4);
        }
    }
    PortEndian file(pFile, end);
    LightFile(file, pBytes, 0);
}

/******************************************************************************
 * Collision
 ******************************************************************************/
namespace {

// Goes through a part of the octree. A block is the offset of eight more blocks,
// or with the top bit set the offset of a list. Both count from the start of the
// part. A list is a number without use, then prisms, up to a zero
u32 GetTreeEnd(const u8* pTree, u32 start, u32 count) {
    u32 end = start + count * 4;
    for (u32 i = 0; i < count; i++) {
        const u32 block = PortEndian::ReadWord(pTree, start + i * 4);
        u32 last;
        if (block & 0x80000000) {
            last = start + (block & 0x7FFFFFFF) + 2;
            while (PortEndian::ReadHalf(pTree, last) != 0) {
                last += 2;
            }
            last += 2;
        } else {
            last = GetTreeEnd(pTree, start + block, 8);
        }
        end = last > end ? last : end;
    }
    return end;
}

// A part of the octree. An entry with the highest bit is a list of triangles,
// and any other one leads to eight more entries
void Tree(PortEndian& rFile, u32 start, u32 count) {
    for (u32 i = 0; i < count; i++) {
        const u32 block = rFile.Word(start + i * 4);
        if (block & 0x80000000) {
            // The number without use can be the end of a block. Leave it alone
            u32 prism = start + (block & 0x7FFFFFFF);
            do {
                prism += 2;
            } while (rFile.Half(prism) != 0);
        } else {
            Tree(rFile, start + block, 8);
        }
    }
}

} // namespace

void PortEndianCollision(void* pFile) {
    // The positions follow the header. The offset looks huge when it is already
    // turned
    const u32 positions = PortEndian::ReadWord(pFile, 0x0);
    if (positions > 0xFFFFFF) {
        return;
    }
    const u32 normals = PortEndian::ReadWord(pFile, 0x4);
    const u32 prisms = PortEndian::ReadWord(pFile, 0x8) + 0x10;
    const u32 blocks = PortEndian::ReadWord(pFile, 0xC);
    const u32 shift = PortEndian::ReadWord(pFile, 0x2C);
    const u32 count = ((~PortEndian::ReadWord(pFile, 0x20) >> shift) + 1) *
                      ((~PortEndian::ReadWord(pFile, 0x24) >> shift) + 1) *
                      ((~PortEndian::ReadWord(pFile, 0x28) >> shift) + 1);

    PortEndian file(pFile, blocks + GetTreeEnd(static_cast<u8*>(pFile) + blocks,
                                               0, count));
    file.Words(0, 0x3C / 4);
    file.Words(positions, (normals - positions) / 4);
    file.Words(normals, (prisms - normals) / 4);
    for (u32 prism = prisms; prism + 0x10 <= blocks; prism += 0x10) {
        file.Word(prism);
        file.Halves(prism + 0x4, 6);
    }
    Tree(file, blocks, count);
}

/******************************************************************************
 * Tables
 ******************************************************************************/
void PortEndianBowlingValues(void* pFile, u32 size) {
    // The first value is 1.3. All of them have 32 bits
    if (size < 4 || PortEndian::ReadWord(pFile, 0) >> 24 != 0x3F) {
        return;
    }
    PortEndian(pFile, size).Words(0, size / 4);
}

void PortEndianBowlingStages(void* pFile) {
    // The version is a small number. The date of the file follows as text
    if (PortEndian::ReadWord(pFile, 0x4) > 0xFFFF) {
        return;
    }
    const u32 stages = PortEndian::ReadWord(pFile, 0x2C);
    const u32 count = PortEndian::ReadWord(pFile, 0x30);
    PortEndian file(pFile, stages + count * 0x150);
    file.Word(0x4);
    file.Words(0x28, (stages - 0x28) / 4 + count * 0x150 / 4);
}

void PortEndianMap(void* pFile) {
    // The objects start right after the header, so this offset is small
    const u32 objects = PortEndian::ReadWord(pFile, 0x40);
    if (objects > 0xFFFF) {
        return;
    }
    const u32 count = PortEndian::ReadHalf(pFile, 0x10);
    PortEndian file(pFile, objects + count * 0x58);
    file.Halves(0x8, 1);     // Flags
    file.Halves(0x10, 3);    // Numbers of objects, paths and points
    file.Words(0x40, 3);     // Offsets
    for (u32 i = 0; i < count; i++) {
        const u32 object = objects + i * 0x58;
        file.Word(object);             // Kind. The group after it is a byte
        file.Words(object + 0x8, 16);  // Place, size, directions and path
        file.Halves(object + 0x48, 2); // Parameters
    }
}

// Without a header, so the first number that is not 0 tells the order
void PortEndianSmallWords(void* pData, u32 count) {
    u32* pWords = static_cast<u32*>(pData);
    for (u32 i = 0; i < count; i++) {
        if (pWords[i] != 0) {
            // The first number is huge if the order is wrong
            if (pWords[i] <= 0xFFFF) {
                return;
            }
            break;
        }
    }
    for (u32 i = 0; i < count; i++) {
        pWords[i] = PortEndian::ReadWord(pWords, i * 4);
    }
}

/******************************************************************************
 * Text
 ******************************************************************************/
void PortEndianText(void* pText) {
    // The first letter is a byte order mark, or one below 0x100
    u16* pLetter = static_cast<u16*>(pText);
    const u8 first = *static_cast<u8*>(pText);
    if (first != 0xFE && first != 0) {
        return;
    }
    for (; *pLetter != 0; pLetter++) {
        *pLetter = PortEndian::ReadHalf(pLetter, 0);
    }
}

// The blocks of a font: FINF (general), TGLP (pictures), CWDH (widths) and CMAP
// (which letter is where)
void PortEndianFont(void* pFile) {
    if (PortEndian::IsTurnedFile(pFile)) {
        return;
    }
    PortEndian file(pFile, PortEndian::ReadWord(pFile, 8));
    file.FileHeader();
    file.BlockHeaders();

    u32 block = file.Half(0xC);
    for (u32 i = 0; i < file.Half(0xE); i++) {
        if (file.Word(block) == FOURCC('F', 'I', 'N', 'F')) {
            const u32 info = block + 8;
            file.Half(info + 0x2);

            const u32 glyph = file.Word(info + 0x8);
            file.Word(glyph + 0x4);
            file.Halves(glyph + 0x8, 6);
            file.Word(glyph + 0x14);

            for (u32 width = file.Word(info + 0xC); width != 0;
                 width = file.Word(width + 0x4)) {
                file.Halves(width, 2);
            }

            for (u32 map = file.Word(info + 0x10); map != 0;
                 map = file.Word(map + 0x8)) {
                const u32 begin = file.Half(map);
                const u32 end = file.Half(map + 0x2);
                file.Half(map + 0x6);
                switch (file.Half(map + 0x4)) {
                case 0: // First glyph
                    file.Half(map + 0xC);
                    break;
                case 1: // A glyph for each character
                    file.Halves(map + 0xC, end - begin + 1);
                    break;
                case 2: // Pairs of character and glyph
                    file.Halves(map + 0xE, file.Half(map + 0xC) * 2);
                    break;
                }
            }
        }
        block += file.Word(block + 4);
    }
}

namespace {

// A tag is 1A, one byte for its length, three for its ID, and parameters. The
// parameters stay as they are: some are bytes, others are numbers
void Text(PortEndian& rFile, u32 offset, u32 end) {
    while (offset + 2 <= end) {
        if (rFile.Half(offset) == 0x1A && offset + 6 <= end) {
            const u32 length = rFile.Byte(offset + 2);
            rFile.Halves(offset + 2, 2);
            // Small text above other text (FF 00 07) has text as a parameter
            if (rFile.Half(offset + 2) % 0x100 == 0xFF &&
                rFile.Half(offset + 4) == 0x7 && length > 8) {
                rFile.Halves(offset + 8, (length - 8) / 2);
            }
            offset += length < 6 ? 6 : length;
        } else {
            offset += 2;
        }
    }
}

} // namespace

// The text itself has 16 bits for each letter, so it is turned too
void PortEndianMessages(void* pFile) {
    if (PortEndian::ReadWord(pFile, 0) != FOURCC('M', 'E', 'S', 'G')) {
        return;
    }
    PortEndian file(pFile, PortEndian::ReadWord(pFile, 8));
    file.Words(0, 4);

    u32 block = 0x20;
    for (u32 i = 0; i < file.Word(0xC); i++) {
        const u32 kind = file.Word(block);
        const u32 size = file.Word(block + 4);
        const u32 data = block + 8;

        switch (kind) {
        case FOURCC('I', 'N', 'F', '1'): {
            const u32 count = file.Half(data);
            const u32 entrySize = file.Half(data + 0x2);
            file.Half(data + 0x4);
            for (u32 j = 0; j < count; j++) {
                // Offset, attribute and the scale of RPSysMessage. Bytes follow
                const u32 entry = data + 0x8 + j * entrySize;
                file.Words(entry, entrySize >= 0x8 ? 2 : 1);
                if (entrySize >= 0xA) {
                    file.Half(entry + 0x8);
                }
            }
            break;
        }
        case FOURCC('D', 'A', 'T', '1'): {
            if (file.Byte(0x10) == 1 || file.Byte(0x10) == 2) {
                Text(file, data, block + size);
            }
            break;
        }
        case FOURCC('M', 'I', 'D', '1'): {
            file.Words(data + 0x8, file.Half(data));
            break;
        }
        }
        if (size < 8) {
            break;
        }
        block += size;
    }
}
