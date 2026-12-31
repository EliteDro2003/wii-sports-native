#include <port/PortEndian.h>

#include <cstdio>

// Effects (BREFF) and their textures (BREFT). The names of the structs are in
// ef_res_emitter.h, ef_particle.h, ef_res_animcurve.h and ef_animcurve.cpp.
//
// The offsets and sizes in the name table of a file stay in the order of the Wii.
// ef_resource.cpp reads them byte by byte.

namespace {

// How the values of a curve are stored
enum CurveType {
    CURVE_U8 = 0,
    CURVE_F32 = 3,
    CURVE_TEXTURE = 4,
    CURVE_CHILD = 5,
    CURVE_ROTATE = 6,
};

const u32 KEY_HEAD_SIZE = 0xC;
const u32 TABLE_HEAD_SIZE = 0x4;
const u32 CURVE_HEADER_SIZE = 0x20;

// The fields that push particles around, see FieldGravity and the others
struct Field {
    u8 target;
    u8 words;
    u8 halves;
};
const Field FIELDS[] = {
    {32, 4, 0}, // Gravity
    {33, 1, 0}, // Speed
    {34, 4, 0}, // Magnet
    {35, 5, 0}, // Newton
    {36, 6, 0}, // Vortex
    {38, 4, 0}, // Spin
    {39, 2, 1}, // Random
};

/**
 * @brief Turns the headers up to the name table
 *
 * @return Offset of the name table
 */
u32 Header(PortEndian& rFile) {
    rFile.FileHeader();
    const u32 block = rFile.Half(0xC);
    rFile.Words(block, 2);

    const u32 project = block + 8;
    const u32 names = project + rFile.Word(project);
    rFile.Words(project + 0x4, 2);
    rFile.Half(project + 0xC);

    rFile.Word(names);
    rFile.Half(names + 0x4);
    return names;
}

// Of a file that is not turned yet
u32 GetFileSize(const void* pFile) {
    return PortEndian::ReadWord(pFile, 8);
}

/**
 * @brief Goes to the next file in the name table
 *
 * @return Offset of the file
 */
u32 NextFile(const void* pFile, u32 names, u32& rEntry) {
    rEntry += 2 + PortEndian::ReadHalf(pFile, rEntry);
    const u32 offset = names + PortEndian::ReadWord(pFile, rEntry);
    rEntry += 8;
    return offset;
}

// Number of the highest bit, from 1. The curves reserve room up to there
u32 HighestBit(u8 bits) {
    u32 num = 0;
    for (; bits != 0; bits >>= 1) {
        num++;
    }
    return num;
}

/**
 * @param table Offset of the table with the keys
 * @param values How many values each key has
 */
void Keys(PortEndian& rFile, u32 table, u8 type, u32 values) {
    u32 size;
    switch (type) {
    case CURVE_U8:
        size = (KEY_HEAD_SIZE + values + 1) & ~1;
        break;
    case CURVE_F32:
        size = KEY_HEAD_SIZE + values * 4;
        break;
    case CURVE_ROTATE:
        size = KEY_HEAD_SIZE + 3 * 4;
        break;
    case CURVE_TEXTURE:
        size = KEY_HEAD_SIZE + 4;
        break;
    default: // CURVE_CHILD
        size = KEY_HEAD_SIZE + 10;
        break;
    }

    const u32 count = rFile.Half(table);
    for (u32 i = 0; i < count; i++) {
        const u32 key = table + TABLE_HEAD_SIZE + i * size;
        const u32 value = key + KEY_HEAD_SIZE;
        rFile.Half(key);
        if (rFile.Byte(key + 2) != 0) {
            rFile.Half(value); // Number of a random range, not a value
            continue;
        }
        switch (type) {
        case CURVE_F32:
            rFile.Words(value, values);
            break;
        case CURVE_ROTATE:
            rFile.Words(value, 3);
            break;
        case CURVE_TEXTURE:
            rFile.Half(value + 0x2);
            break;
        case CURVE_CHILD:
            rFile.Half(value);
            rFile.Half(value + 0x8);
            break;
        }
    }
}

/**
 * @param table Offset of the table with the ranges, or with the random values
 * @param isRange Whether it is the first of the two
 */
void Randoms(PortEndian& rFile, u32 table, u8 type, u32 values, bool isRange) {
    const u32 count = rFile.Half(table);
    for (u32 i = 0; i < count; i++) {
        const u32 data = table + TABLE_HEAD_SIZE;
        switch (type) {
        case CURVE_F32:
            rFile.Words(data + i * values * 8, values * 2);
            break;
        case CURVE_ROTATE:
            rFile.Words(data + i * 0x1C, 6);
            break;
        case CURVE_TEXTURE:
            rFile.Half(data + i * (isRange ? 8 : 4) + 0x2);
            break;
        case CURVE_CHILD:
            rFile.Half(data + i * 10);
            rFile.Half(data + i * 10 + 0x8);
            break;
        }
    }
}

// An animation of one value of the particles. It starts with 0xAC. Behind its
// header are up to five tables: keys, ranges, random values, names, and others
void Curve(PortEndian& rFile, u32 curve) {
    if (rFile.Byte(curve) != 0xAC) {
        std::fprintf(stderr, "PortEndian: unknown curve %02x in an effect\n",
                     rFile.Byte(curve));
        return;
    }
    const u8 target = rFile.Byte(curve + 0x1);
    const u8 type = rFile.Byte(curve + 0x2);
    const u32 values = HighestBit(rFile.Byte(curve + 0x3));
    rFile.Halves(curve + 0x6, 2);

    // The sizes of the tables, one behind the other
    const u32 keySize = rFile.Word(curve + 0xC);
    const u32 rangeSize = rFile.Word(curve + 0x10);
    const u32 randomSize = rFile.Word(curve + 0x14);
    const u32 nameSize = rFile.Word(curve + 0x18);
    const u32 infoSize = rFile.Word(curve + 0x1C);

    u32 table = curve + CURVE_HEADER_SIZE;
    if (keySize != 0) {
        Keys(rFile, table, type, values);
    }
    table += keySize;
    if (rangeSize != 0) {
        Randoms(rFile, table, type, values, true);
    }
    table += rangeSize;
    if (randomSize != 0) {
        Randoms(rFile, table, type, values, false);
    }
    table += randomSize;
    if (nameSize != 0) {
        const u32 count = rFile.Half(table);
        u32 name = table + TABLE_HEAD_SIZE + count * 4;
        for (u32 i = 0; i < count; i++) {
            name += 2 + rFile.Half(name);
        }
    }
    table += nameSize;
    if (infoSize != 0 && type == CURVE_F32) {
        for (u32 i = 0; i < sizeof(FIELDS) / sizeof(FIELDS[0]); i++) {
            if (FIELDS[i].target == target) {
                rFile.Words(table, FIELDS[i].words);
                rFile.Halves(table + FIELDS[i].words * 4, FIELDS[i].halves);
            }
        }
    }
}

// One effect: the emitter (EmitterDesc), how its particles are drawn
// (EmitterDrawSetting), the particles themselves, and their curves
void Emitter(PortEndian& rFile, u32 emitter) {
    rFile.Word(emitter);
    const u32 size = rFile.Word(emitter + 0x4);

    const u32 desc = emitter + 0x8; // EmitterDesc
    rFile.Words(desc, 2);
    rFile.Halves(desc + 0x8, 2);
    rFile.Word(desc + 0x10);
    rFile.Halves(desc + 0x14, 3);
    rFile.Words(desc + 0x1C, 6);
    rFile.Half(desc + 0x34);
    rFile.Words(desc + 0x38, 19);
    rFile.Word(desc + 0x88);

    const u32 draw = desc + 0x94; // EmitterDrawSetting
    rFile.Half(draw);
    rFile.Half(draw + 0x66);
    rFile.Words(draw + 0x74, 10); // Light and matrix
    rFile.Word(draw + 0xA8);

    const u32 particle = desc + size + 4; // ParticleParameterDesc
    const u32 particleSize = rFile.Word(particle - 4);
    rFile.Words(particle + 0x10, 25);
    rFile.Half(particle + 0x74);
    rFile.Words(particle + 0x7C, 3);
    u32 name = particle + 0x88;
    for (u32 i = 0; i < 3; i++) {
        name += 2 + rFile.Half(name);
    }

    // Two lists of curves, for particles and for the emitter. Each has two
    // numbers, then room for the offsets, then the sizes
    const u32 list0 = particle + particleSize;
    const u32 num0 = rFile.Half(list0);
    rFile.Half(list0 + 2);
    rFile.Words(list0 + 4, num0 * 2);

    const u32 list1 = list0 + 4 + num0 * 8;
    const u32 num1 = rFile.Half(list1);
    rFile.Half(list1 + 2);
    rFile.Words(list1 + 4, num1 * 2);

    u32 curve = list1 + 4 + num1 * 8;
    for (u32 i = 0; i < num0; i++) {
        Curve(rFile, curve);
        curve += rFile.Word(list0 + 4 + (num0 + i) * 4);
    }
    for (u32 i = 0; i < num1; i++) {
        Curve(rFile, curve);
        curve += rFile.Word(list1 + 4 + (num1 + i) * 4);
    }
}

} // namespace

void PortEndianEffects(void* pFile) {
    if (PortEndian::IsTurnedFile(pFile)) {
        return;
    }
    PortEndian file(pFile, GetFileSize(pFile));
    const u32 names = Header(file);
    u32 entry = names + 8;
    for (u32 i = 0; i < file.Half(names + 0x4); i++) {
        Emitter(file, NextFile(pFile, names, entry));
    }
}

void PortEndianEffectTextures(void* pFile) {
    if (PortEndian::IsTurnedFile(pFile)) {
        return;
    }
    PortEndian file(pFile, GetFileSize(pFile));
    const u32 names = Header(file);
    u32 entry = names + 8;
    for (u32 i = 0; i < file.Half(names + 0x4); i++) {
        const u32 texture = NextFile(pFile, names, entry); // TextureData
        file.Word(texture);
        file.Halves(texture + 0x4, 2);
        file.Word(texture + 0x8);
        file.Half(texture + 0xE);
        file.Word(texture + 0x10);
        file.Words(texture + 0x18, 2);
    }
}
