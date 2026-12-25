#ifndef RVL_SDK_OS_FAST_CAST_H
#define RVL_SDK_OS_FAST_CAST_H
#include <types.h>
#ifdef __cplusplus
extern "C" {
#endif

#define OS_GQR_TYPE_U8 4
#define OS_GQR_TYPE_U16 5
#define OS_GQR_TYPE_S8 6
#define OS_GQR_TYPE_S16 7

// The Wii converts with quantization registers (GQR). The port converts in plain
// code, so there is nothing to set up.
static inline void OSInitFastCast(void) {}

static inline void OSSetGQR6(u32 type, u32 scale) {
    (void)type;
    (void)scale;
}

static inline void OSSetGQR7(u32 type, u32 scale) {
    (void)type;
    (void)scale;
}

// Like psq_st: rounds toward zero, and limits the value to the target type.
// (NaN gives the lower limit, so that the result is always defined.)
static inline s32 __OSQuantize(f32 x, s32 min, s32 max) {
    if (!(x > (f32)min)) {
        return min;
    }
    if (x >= (f32)max) {
        return max;
    }
    return (s32)x;
}

/******************************************************************************
 *
 * Convert from U8
 *
 ******************************************************************************/
static inline f32 __OSu8tof32(const u8* in) {
    return (f32)*in;
}

static inline void OSu8tof32(u8* in, volatile f32* out) {
    *out = __OSu8tof32(in);
}

/******************************************************************************
 *
 * Convert from U16
 *
 ******************************************************************************/
static inline f32 __OSu16tof32(const u16* in) {
    return (f32)*in;
}

static inline void OSu16tof32(u16* in, volatile f32* out) {
    *out = __OSu16tof32(in);
}

/******************************************************************************
 *
 * Convert from S16
 *
 ******************************************************************************/
static inline f32 __OSs16tof32(const s16* in) {
    return (f32)*in;
}

static inline void OSs16tof32(s16* in, volatile f32* out) {
    *out = __OSs16tof32(in);
}

/******************************************************************************
 *
 * Convert from F32
 *
 ******************************************************************************/
static inline u8 __OSf32tou8(f32 arg) {
    return (u8)__OSQuantize(arg, 0, 255);
}

static inline void OSf32tou8(f32* in, volatile u8* out) {
    *out = __OSf32tou8(*in);
}

static inline u16 __OSf32tou16(f32 arg) {
    return (u16)__OSQuantize(arg, 0, 65535);
}

static inline void OSf32tou16(f32* in, volatile u16* out) {
    *out = __OSf32tou16(*in);
}

static inline s16 __OSf32tos16(f32 arg) {
    return (s16)__OSQuantize(arg, -32768, 32767);
}

static inline void OSf32tos16(f32* in, volatile s16* out) {
    *out = __OSf32tos16(*in);
}

#ifdef __cplusplus
}
#endif
#endif
