#include <port/PortEndian.h>

// Layouts of NW4R LYT. The structures are in nw4r/lyt.

namespace {

// What all kinds of panes have in common
void Pane(PortEndian& rFile, u32 pane) {
    rFile.Words(pane + 0x24, 10); // Position, rotation, scale and size
}

// Each set has four corners with two numbers
void TextureCoords(PortEndian& rFile, u32 offset, u32 count) {
    rFile.Words(offset, count * 4 * 2);
}

// A list with a count, and offsets from the first entry to the names
void Names(PortEndian& rFile, u32 block) {
    const u32 count = rFile.Half(block + 0x8);
    for (u32 i = 0; i < count; i++) {
        rFile.Word(block + 0xC + i * 8);
    }
}

// The header says how many parts of each kind follow. They come in a fixed
// order, one behind the other, and parts that are not there take no space
void Material(PortEndian& rFile, u32 material) {
    rFile.Halves(material + 0x14, 3 * 4); // Colors of the TEV registers

    // Numbers of the parts, see MaterialResourceNum. Only the parts with numbers
    // of more than one byte matter here
    const u32 bits = rFile.Word(material + 0x3C);
    const u32 maps = bits & 0xF;
    const u32 matrices = bits >> 4 & 0xF;
    const u32 coords = bits >> 8 & 0xF;
    const bool swap = bits >> 12 & 1;
    const u32 indirectMatrices = bits >> 13 & 0x3;
    const bool channel = bits >> 25 & 1;
    const bool color = bits >> 27 & 1;

    u32 offset = material + 0x40;
    for (u32 i = 0; i < maps; i++) {
        rFile.Half(offset + i * 4);
    }
    offset += maps * 4;

    rFile.Words(offset, matrices * 5);
    offset += matrices * 0x14;

    offset += coords * 4;
    offset += channel ? 4 : 0;
    offset += color ? 4 : 0;
    offset += swap ? 4 : 0;
    rFile.Words(offset, indirectMatrices * 5);
}

} // namespace

// Panes, pictures, windows, text boxes, materials, and the names of textures
// and fonts. The other blocks have only names
void PortEndianLayout(void* pFile) {
    if (PortEndian::IsTurnedFile(pFile)) {
        return;
    }
    PortEndian file(pFile, PortEndian::ReadWord(pFile, 8));
    file.FileHeader();
    file.BlockHeaders();

    u32 block = file.Half(0xC);
    for (u32 i = 0; i < file.Half(0xE); i++) {
        switch (file.Word(block)) {
        case FOURCC('l', 'y', 't', '1'): {
            file.Words(block + 0xC, 2);
            break;
        }
        case FOURCC('t', 'x', 'l', '1'):
        case FOURCC('f', 'n', 'l', '1'): {
            Names(file, block);
            break;
        }
        case FOURCC('m', 'a', 't', '1'): {
            const u32 count = file.Half(block + 0x8);
            for (u32 j = 0; j < count; j++) {
                Material(file, block + file.Word(block + 0xC + j * 4));
            }
            break;
        }
        case FOURCC('p', 'a', 'n', '1'):
        case FOURCC('b', 'n', 'd', '1'): {
            Pane(file, block);
            break;
        }
        case FOURCC('p', 'i', 'c', '1'): {
            Pane(file, block);
            file.Words(block + 0x4C, 4); // Vertex colors
            file.Half(block + 0x5C);
            TextureCoords(file, block + 0x60, file.Byte(block + 0x5E));
            break;
        }
        case FOURCC('t', 'x', 't', '1'): {
            Pane(file, block);
            file.Halves(block + 0x4C, 4);
            file.Words(block + 0x58, 7);
            file.Halves(block + file.Word(block + 0x58),
                        file.Half(block + 0x4E) / 2);
            break;
        }
        case FOURCC('w', 'n', 'd', '1'): {
            Pane(file, block);
            file.Words(block + 0x4C, 4);

            const u32 content = block + file.Word(block + 0x60);
            file.Words(content, 4);
            file.Half(content + 0x10);
            TextureCoords(file, content + 0x14, file.Byte(content + 0x12));

            const u32 frames = block + file.Word(block + 0x64);
            for (u32 j = 0; j < file.Byte(block + 0x5C); j++) {
                file.Half(block + file.Word(frames + j * 4));
            }
            break;
        }
        case FOURCC('g', 'r', 'p', '1'): {
            file.Half(block + 0x18);
            break;
        }
        }
        block += file.Word(block + 4);
    }
}

// All kinds of animations of a layout have this one format
void PortEndianLayoutAnimation(void* pFile) {
    if (PortEndian::IsTurnedFile(pFile)) {
        return;
    }
    PortEndian file(pFile, PortEndian::ReadWord(pFile, 8));
    file.FileHeader();
    file.BlockHeaders();

    u32 block = file.Half(0xC);
    for (u32 i = 0; i < file.Half(0xE); i++) {
        if (file.Word(block) == FOURCC('p', 'a', 'i', '1')) {
            file.Half(block + 0x8);
            file.Words(block + 0x14, file.Half(block + 0xC)); // File names

            const u32 contents = block + file.Word(block + 0x10);
            for (u32 j = 0; j < file.Half(block + 0xE); j++) {
                const u32 content = block + file.Word(contents + j * 4);
                for (u32 k = 0; k < file.Byte(content + 0x14); k++) {
                    const u32 info = content + file.Word(content + 0x18 + k * 4);
                    const u32 kind = file.Word(info);
                    // Steps have a frame and a number, curves three floats
                    const bool step = kind == FOURCC('R', 'L', 'V', 'I') ||
                                      kind == FOURCC('R', 'L', 'T', 'P');

                    for (u32 l = 0; l < file.Byte(info + 0x4); l++) {
                        const u32 target = info + file.Word(info + 0x8 + l * 4);
                        const u32 count = file.Half(target + 0x4);
                        const u32 keys = target + file.Word(target + 0x8);
                        if (step) {
                            for (u32 m = 0; m < count; m++) {
                                file.Word(keys + m * 8);
                                file.Half(keys + m * 8 + 4);
                            }
                        } else {
                            file.Words(keys, count * 3);
                        }
                    }
                }
            }
        }
        block += file.Word(block + 4);
    }
}
