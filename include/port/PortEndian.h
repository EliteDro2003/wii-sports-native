#ifndef PORT_ENDIAN_H
#define PORT_ENDIAN_H
#include <types.h>

// The files of the game have the byte order of the Wii. These functions turn the
// numbers of a file into the order of the PC, in the memory of the file. The
// loader of each format calls its function before it reads anything. A file that
// is already turned stays as it is, so a second call does no harm.
//
// Not turned: text with 8 bits, colors made of bytes, texels, palettes and sound
// samples.

#ifdef __cplusplus
extern "C" {
#endif

// One function for each format. The names behind them are those of the files
void PortEndianArchive(void* pFile);              // ARC
void PortEndianTexturePalette(void* pFile);       // TPL
void PortEndianFont(void* pFile);                 // RFNT
void PortEndianMessages(void* pFile);             // BMG
void PortEndianLayout(void* pFile);               // RLYT
void PortEndianLayoutAnimation(void* pFile);      // RLAN and the like
void PortEndianSoundArchiveHeader(void* pHeader); // RSAR
void PortEndianSoundArchiveInfo(void* pBlock, u32 size);
void PortEndianSoundArchiveNames(void* pBlock, u32 size);
void PortEndianSequence(void* pFile);     // RSEQ
void PortEndianBank(void* pFile);         // RBNK
void PortEndianWaveSound(void* pFile);    // RWSD
void PortEndianStreamHeader(void* pFile); // RSTM, only the header
void PortEndianStream(void* pFile);       // RSTM, up to the end of its first block
void PortEndianText(void* pText);           // Text with 16 bits, up to its zero
void PortEndianTextureImage(void* pFile);   // BTI
void PortEndianModels(void* pFile);         // BRRES
void PortEndianLights(void* pFile);         // PLIGHT, PLMAP, PBLM
void PortEndianCollision(void* pFile);      // KCL
void PortEndianMap(void* pFile);            // PMP, the objects of a Golf course
void PortEndianBowlingValues(void* pFile, u32 size); // BowExcelGlobal.bin
void PortEndianBowlingStages(void* pFile);  // BWCH
void PortEndianSmallWords(void* pData, u32 count); // A table of small numbers
void PortEndianEffects(void* pFile);        // BREFF
void PortEndianEffectTextures(void* pFile); // BREFT
void PortEndianFaceLibrary(void* pFile, u32 size); // RFL_Res, only the tables

// Parts of the face library and Miis have no mark that says if they are turned.
// Call these once for each copy.
void PortEndianFaceTexture(void* pTexture, u32 size);
void PortEndianFaceShape(void* pShape, u32 size, BOOL faceline, BOOL texCoords);
void PortEndianFaceData(void* pData); // RFLCharData

#ifdef __cplusplus
}

/**
 * @brief Turns the numbers of one file
 * @details Remembers which bytes it has turned. Parts of a file often share data.
 * Each function returns the number in the order of the PC. Offsets outside of the
 * file give 0 and a message.
 */
class PortEndian {
public:
    PortEndian(void* pBase, u32 size);
    ~PortEndian();

    //! One number with 1, 2 or 4 bytes
    u8 Byte(u32 offset);
    u16 Half(u32 offset);
    u32 Word(u32 offset);

    //! Several numbers, one behind the other
    void Halves(u32 offset, u32 count);
    void Words(u32 offset, u32 count);

    //! Reads a number of the Wii, and changes nothing
    static u16 ReadHalf(const void* pData, u32 offset);
    static u32 ReadWord(const void* pData, u32 offset);

    //! Whether the mark in the header of a file of NW4R says that it is turned
    static bool IsTurnedFile(const void* pFile);
    //! The first 16 bytes of all files of NW4R. Also turns the mark
    void FileHeader();
    //! Turns the headers of all blocks. Needs the file header first
    void BlockHeaders();

private:
    PortEndian(const PortEndian&);
    PortEndian& operator=(const PortEndian&);

    //! Marks bytes as turned. False if they are outside of the file
    bool Take(u32 offset, u32 size, bool& rTurn);

private:
    u8* mpBase;
    u32 mSize;
    u8* mpDone; // One bit for each byte
};
#endif

#endif
