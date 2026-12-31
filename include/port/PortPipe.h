#ifndef PORT_PIPE_H
#define PORT_PIPE_H
#include <types.h>

#include <port/PortAurora.h>

/**
 * @brief The graphics pipe
 * @details On the Wii it is one address (WGPIPE), and what the program writes
 * there goes to the graphics chip. Here it goes to Aurora. The chip and Aurora
 * expect the high byte first.
 *
 * Between GXBeginDisplayList and GXEndDisplayList it goes into the list.
 */

#ifdef __cplusplus
extern "C" {
#endif

// The bits of a float as a number
static inline u32 PortPipeBits(f32 x) {
    union {
        f32 f;
        u32 u;
    } bits;
    bits.f = x;
    return bits.u;
}

// The graphics chip reads the high byte first
static inline void PortPipePut16(u8* pDst, u32 x) {
    pDst[0] = (u8)(x >> 8);
    pDst[1] = (u8)x;
}

static inline void PortPipePut32(u8* pDst, u32 x) {
    pDst[0] = (u8)(x >> 24);
    pDst[1] = (u8)(x >> 16);
    pDst[2] = (u8)(x >> 8);
    pDst[3] = (u8)x;
}

// One write to the pipe. The name says how many values it has, and how many
// bits each
static inline void PortPipe8(u8 x) {
    PortAuroraWrite(&x, sizeof(x));
}

static inline void PortPipe16(u16 x) {
    u8 data[2];
    PortPipePut16(data, x);
    PortAuroraWrite(data, sizeof(data));
}

static inline void PortPipe32(u32 x) {
    u8 data[4];
    PortPipePut32(data, x);
    PortAuroraWrite(data, sizeof(data));
}

static inline void PortPipe2x8(u8 x, u8 y) {
    u8 data[2];
    data[0] = x;
    data[1] = y;
    PortAuroraWrite(data, sizeof(data));
}

static inline void PortPipe3x8(u8 x, u8 y, u8 z) {
    u8 data[3];
    data[0] = x;
    data[1] = y;
    data[2] = z;
    PortAuroraWrite(data, sizeof(data));
}

static inline void PortPipe2x16(u16 x, u16 y) {
    u8 data[4];
    PortPipePut16(data, x);
    PortPipePut16(data + 2, y);
    PortAuroraWrite(data, sizeof(data));
}

static inline void PortPipe3x16(u16 x, u16 y, u16 z) {
    u8 data[6];
    PortPipePut16(data, x);
    PortPipePut16(data + 2, y);
    PortPipePut16(data + 4, z);
    PortAuroraWrite(data, sizeof(data));
}

static inline void PortPipe2xF32(f32 x, f32 y) {
    u8 data[8];
    PortPipePut32(data, PortPipeBits(x));
    PortPipePut32(data + 4, PortPipeBits(y));
    PortAuroraWrite(data, sizeof(data));
}

static inline void PortPipe3xF32(f32 x, f32 y, f32 z) {
    u8 data[12];
    PortPipePut32(data, PortPipeBits(x));
    PortPipePut32(data + 4, PortPipeBits(y));
    PortPipePut32(data + 8, PortPipeBits(z));
    PortAuroraWrite(data, sizeof(data));
}

// One command: a register and its new value
static inline void PortPipeCommand(u8 cmd, u32 data) {
    u8 bytes[5];
    bytes[0] = cmd;
    PortPipePut32(bytes + 1, data);
    PortAuroraWrite(bytes, sizeof(bytes));
}

#ifdef __cplusplus
}
#endif

#endif
