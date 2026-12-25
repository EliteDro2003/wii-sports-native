#include <port/PortEndian.h>

// The library of Mii parts (RFL_Res.dat) and the data of single Miis

namespace {

const u32 ARCHIVE_NUM = 18; // RFLiArcID_Max
const u32 FACE_DATA_SIZE = 0x4A;

} // namespace

void PortEndianFaceLibrary(void* pFile, u32 size) {
    // The first offset is small. It looks huge when it is already turned
    if (size < (ARCHIVE_NUM + 1) * 4 || PortEndian::ReadWord(pFile, 4) >= size) {
        return;
    }
    PortEndian file(pFile, size);
    file.Halves(0, 2);
    for (u32 i = 0; i < ARCHIVE_NUM; i++) {
        const u32 archive = file.Word((i + 1) * 4);
        const u32 files = file.Half(archive);
        file.Half(archive + 2);
        file.Words(archive + 4, files + 1);
    }
}

void PortEndianFaceTexture(void* pTexture, u32 size) {
    if (size < 0x20) {
        return;
    }
    PortEndian file(pTexture, size);
    file.Halves(0x2, 2);
    file.Half(0xA);
    file.Word(0xC);
    file.Half(0x1A);
    file.Word(0x1C);
}

void PortEndianFaceShape(void* pShape, u32 size, BOOL faceline, BOOL texCoords) {
    // An empty shape has only its name and a zero
    if (size < 6) {
        return;
    }
    PortEndian file(pShape, size);
    file.Word(0);
    u32 offset = 4;
    if (faceline) {
        file.Words(offset, 9); // Places of the nose, the beard and the hair
        offset += 9 * 4;
    }

    const u32 positions = file.Half(offset);
    offset += 2;
    if (positions == 0) {
        return;
    }
    file.Halves(offset, positions * 3);
    offset += positions * 6;

    const u32 normals = file.Half(offset);
    offset += 2;
    file.Halves(offset, normals * 3);
    offset += normals * 6;

    if (texCoords) {
        const u32 coords = file.Half(offset);
        file.Halves(offset + 2, coords * 2);
    }
    // The primitives behind them are bytes
}

void PortEndianFaceData(void* pData) {
    PortEndian file(pData, FACE_DATA_SIZE);
    file.Halves(0, 1 + 10);     // Birthday and name
    file.Words(0x18, 2);        // ID. The library compares it as two numbers
    file.Halves(0x20, 11 + 10); // Face and name of the creator
}
