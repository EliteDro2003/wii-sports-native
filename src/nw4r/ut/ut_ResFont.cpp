#include <nw4r/ut.h>

#include <port/PortEndian.h>

namespace nw4r {
namespace ut {
ResFont::ResFont() {}

ResFont::~ResFont() {}

bool ResFont::SetResource(void* pBuffer) {
    BinaryFileHeader* pHeader = static_cast<BinaryFileHeader*>(pBuffer);
    FontInformation* pInfo = NULL;

    if (!IsManaging(NULL)) {
        return false;
    }

    PortEndianFont(pBuffer);

    if (pHeader->version == NW4R_FILE_VERSION(1, 4)) {
        if (!IsValidBinaryFile(pHeader, SIGNATURE, NW4R_FILE_VERSION(1, 4),
                               2)) {
            return false;
        }
    } else if (!IsValidBinaryFile(pHeader, SIGNATURE, NW4R_FILE_VERSION(1, 2),
                                  2)) {
        return false;
    }

    pInfo = FindInformation(pHeader);

    if (pInfo == NULL) {
        return false;
    }

    SetResourceBuffer(pHeader, pInfo);
    InitReaderFunc(GetEncoding());

    return true;
}

/**
 * @brief Finds the information block, and tests that all blocks are known
 * @details The Wii also turned the offsets of the file into pointers here, and
 * marked the file as unpacked (RFNU). The port keeps the file as it is.
 */
FontInformation* ResFont::FindInformation(BinaryFileHeader* pHeader) {
    BinaryBlockHeader* pBlock = reinterpret_cast<BinaryBlockHeader*>(
        reinterpret_cast<char*>(pHeader) + pHeader->headerSize);

    FontInformation* pInfo = NULL;

    for (int i = 0; i < pHeader->dataBlocks; i++) {
        switch (pBlock->kind) {
        case SIGNATURE_FONTINFO: {
            pInfo = reinterpret_cast<FontInformation*>(pBlock + 1);
            break;
        }

        case SIGNATURE_TEXGLYPH:
        case SIGNATURE_CHARWIDTH:
        case SIGNATURE_CHARMAP:
        case SIGNATURE_GLGR: {
            break;
        }

        default: {
            return NULL;
        }
        }

        pBlock = reinterpret_cast<BinaryBlockHeader*>(
            reinterpret_cast<char*>(pBlock) + pBlock->size);
    }

    return pInfo;
}

} // namespace ut
} // namespace nw4r
