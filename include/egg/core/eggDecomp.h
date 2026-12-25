#ifndef EGG_CORE_DECOMP_H
#define EGG_CORE_DECOMP_H
#include <egg/types_egg.h>

namespace EGG {

class Decomp {
public:
    enum ECompressKind {
        cCompress_None,
        cCompress_SZS,
        cCompress_ASH,
        cCompress_ASR
    };

    static ECompressKind checkCompressed(const u8* pData);
    static int getExpandSize(const u8* pData);

    static int decode(const u8* pSrc, u8* pDst);

    static int decodeSZS(const u8* pSrc, u8* pDst);
    static int decodeASH(const u8* pSrc, u8* pDst);
    static int decodeASR(const u8* pSrc, u8* pDst);

private:
    enum ETreeKind { cTreeLiteral, cTreeBackRef, cTreeMax };

    enum ENodeFlag {
        cNodeLeft = 1 << 14,
        cNodeRight = 1 << 15,
        cNodeIndexMask = cNodeLeft - 1
    };

    static const int cTreeStackSize = 256;
    static const int cNode9Min = 1 << 9;
    static const int cNode12Min = 1 << 11;

private:
    static int getBitsCode(const u8* pData, int size, int tree);
    static int getBit1c(const u8* pData, int tree);
    static int readTree9(const u8* pData, u16* pLeft, u16* pRight, u16* pStack);
    static int readTree12(const u8* pData, u16* pLeft, u16* pRight, u16* pStack);

private:
    static u8* sWorkArea;

    static int sStreamBit[cTreeMax];
    static int sNextNodeID[cTreeMax];
    static int sStreamByte[cTreeMax];
    static u32 sStreamData[cTreeMax];
};

} // namespace EGG

#endif
