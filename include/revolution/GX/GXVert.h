#ifndef RVL_SDK_GX_VERT_H
#define RVL_SDK_GX_VERT_H
#include <types.h>

#include <revolution/GX/GXHardware.h>
#ifdef __cplusplus
extern "C" {
#endif

static inline void GXCmd1u8(u8 uc) {
    PortPipe8(uc);
}

static inline void GXCmd1u16(u16 us) {
    PortPipe16(us);
}

static inline void GXCmd1u32(u32 ul) {
    PortPipe32(ul);
}

static inline void GXPosition3f32(f32 x, f32 y, f32 z) {
    PortPipe3xF32(x, y, z);
}

static inline void GXPosition3u8(u8 x, u8 y, u8 z) {
    PortPipe3x8(x, y, z);
}

static inline void GXPosition3s8(s8 x, s8 y, s8 z) {
    PortPipe3x8(x, y, z);
}

static inline void GXPosition3u16(u16 x, u16 y, u16 z) {
    PortPipe3x16(x, y, z);
}

static inline void GXPosition3s16(s16 x, s16 y, s16 z) {
    PortPipe3x16(x, y, z);
}

static inline void GXPosition2f32(f32 x, f32 y) {
    PortPipe2xF32(x, y);
}

static inline void GXPosition2u8(u8 x, u8 y) {
    PortPipe2x8(x, y);
}

static inline void GXPosition2s8(s8 x, s8 y) {
    PortPipe2x8(x, y);
}

static inline void GXPosition2u16(u16 x, u16 y) {
    PortPipe2x16(x, y);
}

static inline void GXPosition2s16(s16 x, s16 y) {
    PortPipe2x16(x, y);
}

static inline void GXPosition1x16(u16 us) {
    PortPipe16(us);
}

static inline void GXPosition1x8(u8 uc) {
    PortPipe8(uc);
}

static inline void GXNormal3f32(f32 x, f32 y, f32 z) {
    PortPipe3xF32(x, y, z);
}

static inline void GXNormal3u16(s16 x, s16 y, s16 z) {
    PortPipe3x16(x, y, z);
}

static inline void GXNormal3s16(s16 x, s16 y, s16 z) {
    PortPipe3x16(x, y, z);
}

static inline void GXNormal3u8(u8 x, u8 y, u8 z) {
    PortPipe3x8(x, y, z);
}

static inline void GXNormal3s8(s8 x, s8 y, s8 z) {
    PortPipe3x8(x, y, z);
}

static inline void GXNormal1x16(u16 us) {
    PortPipe16(us);
}

static inline void GXNormal1x8(u8 uc) {
    PortPipe8(uc);
}

static inline void GXColor4u8(u8 r, u8 g, u8 b, u8 a) {
    PortPipe32((u32)r << 24 | (u32)g << 16 | (u32)b << 8 | a);
}

static inline void GXColor1u32(u32 color) {
    PortPipe32(color);
}

static inline void GXColor3u8(u8 r, u8 g, u8 b) {
    PortPipe3x8(r, g, b);
}

static inline void GXColor1u16(u16 us) {
    PortPipe16(us);
}

static inline void GXColor1x16(u16 us) {
    PortPipe16(us);
}

static inline void GXColor1x8(u8 uc) {
    PortPipe8(uc);
}

static inline void GXTexCoord2f32(f32 x, f32 y) {
    PortPipe2xF32(x, y);
}

static inline void GXTexCoord2s16(s16 x, s16 y) {
    PortPipe2x16(x, y);
}

static inline void GXTexCoord2u16(u16 x, u16 y) {
    PortPipe2x16(x, y);
}

static inline void GXTexCoord2s8(s8 x, s8 y) {
    PortPipe2x8(x, y);
}

static inline void GXTexCoord2u8(u8 x, u8 y) {
    PortPipe2x8(x, y);
}

static inline void GXTexCoord1f32(f32 f) {
    PortPipe32(PortPipeBits(f));
}

static inline void GXTexCoord1s16(s16 s) {
    PortPipe16(s);
}

static inline void GXTexCoord1u16(u16 us) {
    PortPipe16(us);
}

static inline void GXTexCoord1s8(s8 c) {
    PortPipe8(c);
}

static inline void GXTexCoord1u8(u8 uc) {
    PortPipe8(uc);
}

static inline void GXTexCoord1x16(u16 us) {
    PortPipe16(us);
}

static inline void GXTexCoord1x8(u8 uc) {
    PortPipe8(uc);
}

#ifdef __cplusplus
}
#endif
#endif
