#ifndef RVL_SDK_GX_DISPLAY_LIST_H
#define RVL_SDK_GX_DISPLAY_LIST_H
#include <types.h>

#include <revolution/GX/GXHardware.h>
#ifdef __cplusplus
extern "C" {
#endif

void GXBeginDisplayList(void* list, u32 size);
u32 GXEndDisplayList(void);
void GXCallDisplayList(void* list, u32 size);

// Aurora does not follow a pointer to a list, so the commands go into the pipe
static inline void GXFastCallDisplayList(void* list, u32 size) {
    PortAuroraWrite(list, size);
    PortAuroraPublish();
}

#ifdef __cplusplus
}
#endif
#endif
