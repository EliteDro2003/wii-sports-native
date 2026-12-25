#ifndef RP_UTILITY_KCL_H
#define RP_UTILITY_KCL_H
#include <Pack/types_pack.h>

#include <nw4r/math.h>

#include <port/PortEndian.h>

//! @addtogroup rp_utility
//! @{

// NOTE: No official symbols exist for these types. Names are guesses.

/**
 * @brief One KCL collision prism
 */
struct RPUtlKclPrism {
    f32 height;    // at 0x0
    u16 posIndex;  // at 0x4
    u16 faceIndex; // at 0x6
    u16 edge0;     // at 0x8
    u16 edge1;     // at 0xA
    u16 edge2;     // at 0xC
    u16 attribute; // at 0xE
};

/**
 * @brief Header of a KCL file
 *
 * @details The first four members are offsets from the start of the header.
 */
struct RPUtlKclFile {
    u32 positionsOffset;       // at 0x0
    u32 normalsOffset;         // at 0x4
    u32 prismsOffset;          // at 0x8, one entry before the first prism
    u32 blocksOffset;          // at 0xC
    f32 thickness;             // at 0x10
    nw4r::math::_VEC3 areaMin; // at 0x14
    u32 maskX;                 // at 0x20
    u32 maskY;                 // at 0x24
    u32 maskZ;                 // at 0x28
    u32 blockShift;            // at 0x2C
    u32 yShift;                // at 0x30
    u32 zShift;                // at 0x34
    f32 sphereRadius;          // at 0x38
};
static_assert(sizeof(RPUtlKclFile) == 0x3C, "The layout of the file is fixed");

/**
 * @brief KCL collision header in memory, with pointers into the file
 */
struct RPUtlKclHeader {
    nw4r::math::VEC3* pPositions;
    nw4r::math::VEC3* pNormals;
    RPUtlKclPrism* pPrisms;
    u8* pBlocks;
    f32 thickness;
    nw4r::math::_VEC3 areaMin;
    u32 maskX;
    u32 maskY;
    u32 maskZ;
    u32 blockShift;
    u32 yShift;
    u32 zShift;
    f32 sphereRadius;

    /**
     * @brief Takes over the header of a file
     *
     * @param pFile KCL file. It must stay in memory.
     */
    void Set(RPUtlKclFile* pFile) {
        PortEndianCollision(pFile);
        u8* pBase = reinterpret_cast<u8*>(pFile);
        pPositions = reinterpret_cast<nw4r::math::VEC3*>(
            pBase + pFile->positionsOffset);
        pNormals =
            reinterpret_cast<nw4r::math::VEC3*>(pBase + pFile->normalsOffset);
        pPrisms = reinterpret_cast<RPUtlKclPrism*>(pBase + pFile->prismsOffset);
        pBlocks = pBase + pFile->blocksOffset;
        thickness = pFile->thickness;
        areaMin = pFile->areaMin;
        maskX = pFile->maskX;
        maskY = pFile->maskY;
        maskZ = pFile->maskZ;
        blockShift = pFile->blockShift;
        yShift = pFile->yShift;
        zShift = pFile->zShift;
        sphereRadius = pFile->sphereRadius;
    }
};

//! @}

#endif
