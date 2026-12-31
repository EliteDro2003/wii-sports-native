#include <port/PortEndian.h>

#include <cstring>

// Models, textures and animations (BRRES). The names of the structs are in the
// headers of nw4r/g3d/res.
//
// The lists of commands for the graphics chip stay in the order of the Wii. NW4R
// writes and reads them byte by byte, and Aurora expects them like this.

namespace {

/**
 * @brief The parts that all resources share
 */
class ModelFile : public PortEndian {
public:
    ModelFile(void* pBase, u32 size)
        : PortEndian(pBase, size), mpFile(static_cast<const char*>(pBase)) {}

    // Compares the four letters at the start of a resource
    bool IsKind(u32 offset, const char* pKind) const {
        return std::memcmp(mpFile + offset, pKind, 4) == 0;
    }

    //! The length in front of a name. The offset of the name is at base + field
    void Name(u32 base, u32 field) {
        const u32 offset = Word(base + field);
        if (offset != 0) {
            Word(base + offset - 4);
        }
    }

    //! List of names. The offsets count from the start of the list
    void NameList(u32 list, u32 count) {
        for (u32 i = 0; i < count; i++) {
            Name(list, i * 4);
        }
    }

    /**
     * @brief Turns a dictionary and calls a function for each entry
     */
    template <typename F> void Dictionary(u32 dic, F func) {
        Word(dic);
        const u32 count = Word(dic + 0x4);
        for (u32 i = 0; i <= count; i++) {
            const u32 node = dic + 0x8 + i * 0x10;
            Halves(node, 4);
            Name(dic, node + 0x8 - dic);
            const u32 data = Word(node + 0xC);
            if (i != 0 && data != 0) {
                func(dic + data);
            }
        }
    }

    //! ResAnmData
    void Value(u32 offset, bool constant) {
        const u32 keys = Word(offset);
        if (constant || keys == 0) {
            return;
        }
        const u32 count = Half(offset + keys);
        Words(offset + keys + 0x4, 1 + count * 3);
    }

    //! ResColorAnmData
    void Color(u32 offset, bool constant, u32 frames) {
        const u32 colors = Word(offset);
        if (!constant && colors != 0) {
            Words(offset + colors, frames + 1);
        }
    }

    //! ResBoolAnmData
    void Bool(u32 offset, bool constant, u32 frames) {
        const u32 bits = Word(offset);
        if (!constant && bits != 0) {
            Words(offset + bits, frames / 32 + 1);
        }
    }

private:
    const char* mpFile;
};

// Whether a flag is set
bool Bit(u32 flags, u32 bit) {
    return (flags >> bit & 1) != 0;
}

/******************************************************************************
 * Models
 ******************************************************************************/
enum VertexKind { VERTEX_POS, VERTEX_NRM, VERTEX_CLR, VERTEX_TEX };

// A list of positions, normals, colors or texture coordinates. The values are
// turned too, because the game and Aurora read them in the order of the PC
void Vertices(ModelFile& rFile, u32 base, VertexKind kind) {
    const u32 size = rFile.Word(base);
    rFile.Words(base + 0x4, 6);
    rFile.Name(base, 0xC);
    rFile.Half(base + 0x1E);
    if (kind == VERTEX_POS) {
        rFile.Words(base + 0x20, 6);
    } else if (kind == VERTEX_TEX) {
        rFile.Words(base + 0x20, 4);
    }

    const u32 data = rFile.Word(base + 0x8);
    if (data == 0 || data >= size) {
        return;
    }
    const u32 type = rFile.Word(base + 0x18);
    if (kind == VERTEX_CLR) {
        if (type == 0 || type == 3) { // GX_RGB565, GX_RGBA4
            rFile.Halves(base + data, (size - data) / 2);
        }
    } else if (type == 2 || type == 3) { // GX_U16, GX_S16
        rFile.Halves(base + data, (size - data) / 2);
    } else if (type == 4) { // GX_F32
        rFile.Words(base + data, (size - data) / 4);
    }
}

// The display lists at its end stay as they are, see PortEndianModels
void Material(ModelFile& rFile, u32 base) {
    rFile.Words(base, 5);
    rFile.Name(base, 0x8);
    rFile.Word(base + 0x18); // Cull mode
    rFile.Words(base + 0x28, 5);

    // Texture matrices
    rFile.Words(base + 0x1A4, 42);
    for (u32 i = 0; i < 8; i++) {
        rFile.Words(base + 0x24C + i * 0x34 + 0x4, 12);
    }
    // Color channels
    for (u32 i = 0; i < 2; i++) {
        const u32 chan = base + 0x3EC + i * 0x14;
        rFile.Word(chan);
        rFile.Words(chan + 0xC, 2);
    }

    const u32 count = rFile.Word(base + 0x2C);
    const u32 textures = base + rFile.Word(base + 0x30);
    for (u32 i = 0; i < count; i++) {
        const u32 texture = textures + i * 0x34;
        rFile.Words(texture, 12);
        rFile.Name(texture, 0x0);
        rFile.Name(texture, 0x4);
    }
}

// Which vertices belong together, and which matrices they use. The drawing
// commands themselves stay as they are
void Shape(ModelFile& rFile, u32 base) {
    rFile.Words(base, 3);
    rFile.Words(base + 0x18, 12);
    rFile.Name(base, 0x38);
    rFile.Halves(base + 0x48, 12);

    const u32 used = rFile.Word(base + 0x60);
    if (used != 0) {
        rFile.Halves(base + used + 0x4, rFile.Word(base + used));
    }
}

// The parts of a model are in dictionaries: bones, vertices, materials, shapes
void Model(ModelFile& rFile, u32 base) {
    rFile.Words(base + 0x4, 15);
    rFile.Name(base, 0x3C);

    const u32 info = base + 0x40;
    rFile.Words(info, 8);
    rFile.Words(info + 0x24, 7);
    const u32 nodes = info + rFile.Word(info + 0x24);
    rFile.Words(nodes + 0x4, rFile.Word(nodes));

    const auto part = [&](u32 field, auto func) {
        const u32 dic = rFile.Word(base + field);
        if (dic != 0) {
            rFile.Dictionary(base + dic, func);
        }
    };
    const auto textures = [&](u32 offset) {
        rFile.Words(offset + 0x4, rFile.Word(offset) * 2);
    };
    part(0x10, [&](u32) {}); // Byte code
    part(0x14, [&](u32 node) {
        rFile.Words(node, 0xD0 / 4);
        rFile.Name(node, 0x8);
    });
    part(0x18, [&](u32 offset) { Vertices(rFile, offset, VERTEX_POS); });
    part(0x1C, [&](u32 offset) { Vertices(rFile, offset, VERTEX_NRM); });
    part(0x20, [&](u32 offset) { Vertices(rFile, offset, VERTEX_CLR); });
    part(0x24, [&](u32 offset) { Vertices(rFile, offset, VERTEX_TEX); });
    part(0x28, [&](u32 offset) { Material(rFile, offset); });
    part(0x2C, [&](u32 offset) { rFile.Words(offset, 3); }); // TEV
    part(0x30, [&](u32 offset) { Shape(rFile, offset); });
    part(0x34, textures);
    part(0x38, textures);
}

/******************************************************************************
 * Textures
 ******************************************************************************/
void Texture(ModelFile& rFile, u32 base) {
    rFile.Words(base + 0x4, 6);
    rFile.Name(base, 0x14);
    rFile.Halves(base + 0x1C, 2);
    rFile.Words(base + 0x20, 6);
}

// Only the header. The colors stay as they are
void Palette(ModelFile& rFile, u32 base) {
    rFile.Words(base + 0x4, 6);
    rFile.Name(base, 0x14);
    rFile.Half(base + 0x1C);
    rFile.Words(base + 0x20, 2);
}

/******************************************************************************
 * Animations
 ******************************************************************************/
//! The header that most animations share. Returns the number of frames
u32 AnimationHeader(ModelFile& rFile, u32 base, u32 words) {
    rFile.Words(base + 0x4, 6);
    rFile.Name(base, 0x14);
    rFile.Halves(base + 0x1C, 2);
    rFile.Words(base + 0x20, words);
    return rFile.Half(base + 0x1C);
}

// The formats of ResAnmChr. FVS has a value and a slope for each key, with 32,
// 48 or 96 bits. CV has a value for each picture, with 8, 16 or 32 bits
enum ChrFormat {
    CHR_CONST,
    CHR_FVS32,
    CHR_FVS48,
    CHR_FVS96,
    CHR_CV8,
    CHR_CV16,
    CHR_CV32,
};

/**
 * @param node Offset of the bone. The offsets of its values start here
 * @param field Offset of the field with the value, or with the offset of its keys
 * @param constant Whether the field has the value itself
 * @param frames Length of the animation
 */
void ChrValue(ModelFile& rFile, u32 node, u32 field, u32 format, bool constant,
              u32 frames) {
    const u32 offset = rFile.Word(field);
    if (constant || format == CHR_CONST) {
        return;
    }
    const u32 data = node + offset;

    if (format >= CHR_CV8) {
        if (format == CHR_CV32) {
            rFile.Words(data, frames + 1);
            return;
        }
        rFile.Words(data, 2);
        if (format == CHR_CV16) {
            rFile.Halves(data + 0x8, frames + 1);
        }
        return;
    }

    const u32 count = rFile.Half(data);
    rFile.Word(data + 0x4);
    if (format == CHR_FVS96) {
        rFile.Words(data + 0x8, count * 3);
        return;
    }
    rFile.Words(data + 0x8, 2);
    if (format == CHR_FVS48) {
        rFile.Halves(data + 0x10, count * 3);
    } else {
        rFile.Words(data + 0x10, count);
    }
}

// Movement of the bones
void AnmChr(ModelFile& rFile, u32 base) {
    const u32 frames = AnimationHeader(rFile, base, 2);

    rFile.Dictionary(base + rFile.Word(base + 0x10), [&](u32 node) {
        rFile.Name(node, 0x0);
        const u32 flags = rFile.Word(node + 0x4);
        u32 field = node + 0x8;

        // Scale, rotation, translation
        const u32 formats[3] = {flags >> 25 & 3, flags >> 27 & 7, flags >> 30};
        for (u32 i = 0; i < 3; i++) {
            if (!Bit(flags, 22 + i)) {
                continue;
            }
            // One value for all axes
            const u32 axes = i == 0 && Bit(flags, 4) ? 1 : 3;
            for (u32 j = 0; j < axes; j++) {
                ChrValue(rFile, node, field, formats[i],
                         Bit(flags, 13 + i * 3 + j), frames);
                field += 4;
            }
        }
    });
}

// Which bones are visible, one bit for each picture
void AnmVis(ModelFile& rFile, u32 base) {
    const u32 frames = AnimationHeader(rFile, base, 1);

    rFile.Dictionary(base + rFile.Word(base + 0x10), [&](u32 node) {
        rFile.Name(node, 0x0);
        if (!Bit(rFile.Word(node + 0x4), 1)) {
            rFile.Words(node + 0x8, frames / 32 + 1);
        }
    });
}

// Colors of the materials
void AnmClr(ModelFile& rFile, u32 base) {
    const u32 frames = AnimationHeader(rFile, base, 1);

    rFile.Dictionary(base + rFile.Word(base + 0x10), [&](u32 mat) {
        rFile.Name(mat, 0x0);
        u32 flags = rFile.Word(mat + 0x4);
        u32 field = mat + 0x8;
        for (; flags != 0; flags >>= 2) {
            if (Bit(flags, 0)) {
                rFile.Word(field);
                rFile.Color(field + 0x4, Bit(flags, 1), frames);
                field += 8;
            }
        }
    });
}

// Which texture a material has at which time
void AnmTexPat(ModelFile& rFile, u32 base) {
    rFile.Words(base + 0x4, 10);
    rFile.Name(base, 0x24);
    rFile.Halves(base + 0x2C, 4);
    rFile.Word(base + 0x34);
    // The other two lists are empty. ResAnmTexPat::Bind fills them
    rFile.NameList(base + rFile.Word(base + 0x14), rFile.Half(base + 0x30));
    rFile.NameList(base + rFile.Word(base + 0x18), rFile.Half(base + 0x32));

    rFile.Dictionary(base + rFile.Word(base + 0x10), [&](u32 mat) {
        rFile.Name(mat, 0x0);
        u32 flags = rFile.Word(mat + 0x4);
        u32 field = mat + 0x8;
        for (; flags != 0; flags >>= 4) {
            if (!Bit(flags, 0)) {
                continue;
            }
            if (Bit(flags, 1)) {
                rFile.Halves(field, 2);
            } else {
                const u32 data = mat + rFile.Word(field);
                const u32 count = rFile.Half(data);
                rFile.Word(data + 0x4);
                for (u32 i = 0; i < count; i++) {
                    rFile.Word(data + 0x8 + i * 8);
                    rFile.Halves(data + 0xC + i * 8, 2);
                }
            }
            field += 4;
        }
    });
}

// Scale, rotation and place of the textures
void AnmTexSrt(ModelFile& rFile, u32 base) {
    AnimationHeader(rFile, base, 2);

    const auto texture = [&](u32 tex) {
        const u32 flags = rFile.Word(tex);
        u32 field = tex + 0x4;
        const auto value = [&](u32 constant) {
            rFile.Value(field, Bit(flags, constant));
            field += 4;
        };
        if (!Bit(flags, 1)) {
            value(5);
            if (!Bit(flags, 4)) {
                value(6);
            }
        }
        if (!Bit(flags, 2)) {
            value(7);
        }
        if (!Bit(flags, 3)) {
            value(8);
            value(9);
        }
    };

    rFile.Dictionary(base + rFile.Word(base + 0x10), [&](u32 mat) {
        rFile.Name(mat, 0x0);
        u32 field = mat + 0xC;
        for (u32 i = 0; i < 2; i++) {
            u32 flags = rFile.Word(mat + 0x4 + i * 4);
            for (; flags != 0; flags >>= 1) {
                if (Bit(flags, 0)) {
                    texture(mat + rFile.Word(field));
                    field += 4;
                }
            }
        }
    });
}

// Mixes the vertices of several shapes
void AnmShp(ModelFile& rFile, u32 base) {
    rFile.Words(base + 0x4, 7);
    rFile.Name(base, 0x18);
    rFile.Halves(base + 0x20, 2);
    rFile.Word(base + 0x24);
    rFile.NameList(base + rFile.Word(base + 0x14), rFile.Half(base + 0x22));

    rFile.Dictionary(base + rFile.Word(base + 0x10), [&](u32 anm) {
        rFile.Word(anm);
        rFile.Name(anm, 0x4);
        rFile.Halves(anm + 0x8, 2);
        const u32 count = rFile.Half(anm + 0xA);
        const u32 constants = rFile.Word(anm + 0xC);
        rFile.Halves(anm + rFile.Word(anm + 0x10), count);
        for (u32 i = 0; i < count; i++) {
            rFile.Value(anm + 0x14 + i * 4, i < 32 && Bit(constants, i));
        }
    });
}

/******************************************************************************
 * Scenes
 ******************************************************************************/
//! A value of an animation, and the bit of the flags that says it is constant
struct SceneValue {
    u8 bit;
    u8 field;
};
const SceneValue LIGHT_VALUES[] = {
    {19, 0x24}, {20, 0x28}, {21, 0x2C}, {24, 0x34}, {25, 0x38}, {26, 0x3C},
    {27, 0x50}, {28, 0x44}, {29, 0x48}, {31, 0x58},
};
const SceneValue FOG_VALUES[] = {{29, 0x1C}, {30, 0x20}};
const SceneValue CAMERA_VALUES[] = {
    {17, 0x20}, {18, 0x24}, {19, 0x28}, {20, 0x2C}, {21, 0x30},
    {22, 0x34}, {23, 0x54}, {24, 0x58}, {25, 0x44}, {26, 0x48},
    {27, 0x4C}, {28, 0x50}, {29, 0x38}, {30, 0x3C}, {31, 0x40},
};

template <u32 N>
// Turns all values of a table that a part of a scene has
void SceneValues(ModelFile& rFile, u32 base, u32 flags,
                 const SceneValue (&rValues)[N]) {
    for (u32 i = 0; i < N; i++) {
        rFile.Value(base + rValues[i].field, Bit(flags, rValues[i].bit));
    }
}

// Lights, fog and cameras of a scene
void AnmScn(ModelFile& rFile, u32 base) {
    rFile.Words(base + 0x4, 11);
    rFile.Name(base, 0x28);
    rFile.Halves(base + 0x30, 2);
    rFile.Word(base + 0x34);
    rFile.Halves(base + 0x38, 5);
    const u32 frames = rFile.Half(base + 0x30);

    rFile.Dictionary(base + rFile.Word(base + 0x10), [&](u32 dic) {
        rFile.Dictionary(dic, [&](u32) {});
    });

    const auto each = [&](u32 field, u32 number, u32 size, auto func) {
        const u32 array = rFile.Word(base + field);
        const u32 count = rFile.Half(base + number);
        for (u32 i = 0; array != 0 && i < count; i++) {
            func(base + array + i * size);
        }
    };
    each(0x14, 0x38, 0x4C, [&](u32 set) {
        rFile.Words(set, 6);
        rFile.Name(set, 0x8);
        rFile.Name(set, 0x14);
        rFile.Half(set + 0x18);
        rFile.NameList(set + 0x1C, 8);
        rFile.Halves(set + 0x3C, 8);
    });
    each(0x18, 0x3A, 0x1C, [&](u32 light) {
        rFile.Words(light, 7);
        rFile.Name(light, 0x8);
        rFile.Color(light + 0x18, Bit(rFile.Word(light + 0x14), 31), frames);
    });
    each(0x1C, 0x3C, 0x5C, [&](u32 light) {
        rFile.Words(light, 0x5C / 4);
        rFile.Name(light, 0x8);
        const u32 flags = rFile.Word(light + 0x1C);
        rFile.Bool(light + 0x20, Bit(flags, 23), frames);
        rFile.Color(light + 0x30, Bit(flags, 22), frames);
        rFile.Color(light + 0x54, Bit(flags, 30), frames);
        SceneValues(rFile, light, flags, LIGHT_VALUES);
    });
    each(0x20, 0x3E, 0x28, [&](u32 fog) {
        rFile.Words(fog, 0x28 / 4);
        rFile.Name(fog, 0x8);
        const u32 flags = rFile.Word(fog + 0x14);
        rFile.Color(fog + 0x24, Bit(flags, 31), frames);
        SceneValues(rFile, fog, flags, FOG_VALUES);
    });
    each(0x24, 0x40, 0x5C, [&](u32 camera) {
        rFile.Words(camera, 0x5C / 4);
        rFile.Name(camera, 0x8);
        SceneValues(rFile, camera, rFile.Word(camera + 0x18), CAMERA_VALUES);
    });
}

// The four letters of a resource, and the function for it
struct Kind {
    const char* pName;
    void (*pFunc)(ModelFile& rFile, u32 base);
};
const Kind KINDS[] = {
    {"MDL0", Model},     {"TEX0", Texture},   {"PLT0", Palette},
    {"CHR0", AnmChr},    {"VIS0", AnmVis},    {"CLR0", AnmClr},
    {"PAT0", AnmTexPat}, {"SRT0", AnmTexSrt}, {"SHP0", AnmShp},
    {"SCN0", AnmScn},
};

} // namespace

void PortEndianModels(void* pFile) {
    if (PortEndian::IsTurnedFile(pFile)) {
        return;
    }
    ModelFile file(pFile, PortEndian::ReadWord(pFile, 0x8));
    file.FileHeader();
    const u32 root = file.Half(0xC);
    file.Words(root, 2);

    // A dictionary of groups. Each group is a dictionary of resources
    file.Dictionary(root + 0x8, [&](u32 group) {
        file.Dictionary(group, [&](u32 base) {
            for (const Kind& rKind : KINDS) {
                if (file.IsKind(base, rKind.pName)) {
                    rKind.pFunc(file, base);
                }
            }
        });
    });
}
