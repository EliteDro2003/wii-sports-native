#include <revolution/OS.h>
#include <revolution/TPL.h>

#include <port/PortEndian.h>

#define TPL_VERSION 2142000

void TPLBind(const TPLPalette* pal) {
    PortEndianTexturePalette((void*)pal);

    // clang-format off
#line 25
    OS_ASSERT(pal->versionNumber == TPL_VERSION, "invalid version number for texture palette");
    // clang-format on
}

TPLDescriptor TPLGet(TPLPalette* pal, u32 id) {
    PortEndianTexturePalette(pal);

    char* base = (char*)pal;
    const TPLFileDescriptor* file =
        (const TPLFileDescriptor*)(base + pal->descriptorArray) +
        id % pal->numDescriptors;
    TPLDescriptor desc = {NULL, NULL, NULL, NULL};

    if (file->textureHeader != 0) {
        desc.textureHeader = (TPLHeader*)(base + file->textureHeader);
        desc.textureData = base + desc.textureHeader->data;
    }

    if (file->CLUTHeader != 0) {
        desc.CLUTHeader = (TPLClutHeader*)(base + file->CLUTHeader);
        desc.CLUTData = base + desc.CLUTHeader->data;
    }

    return desc;
}
