#include <port/PortInterrupt.h>
#include <port/PortPipe.h>
#include <port/PortOptions.h>
#include <port/PortVideo.h>

#include <revolution/GX.h>
#include <revolution/OS.h>
#include <revolution/VI.h>

#include <cmath>

/**
 * The part of GX that Aurora does not have, or that needs more than Aurora
 * does. Aurora's own versions of the latter are in the DLL as AuroraGX...
 */

extern "C" {

GXFifoObj* AuroraGXInit(void* base, u32 size);
void AuroraGXCopyDisp(void* dest, GXBool clear);
void AuroraGXDrawDone(void);
GXDrawDoneCallback AuroraGXSetDrawDoneCallback(GXDrawDoneCallback callback);

} // extern "C"

namespace {

OSThread* spThread;
GXDrawDoneCallback spDrawDoneCallback;
GXDrawSyncCallback spDrawSyncCallback;
GXTexRegionCallback spTexRegionCallback;
GXTlutRegionCallback spTlutRegionCallback;

// The three functions below hand a message of Aurora to the callback of the
// game, or wait for Aurora. The first and the last run as interrupts
void RunDrawDone(void*) {
    if (spDrawDoneCallback != NULL) {
        spDrawDoneCallback();
    }
}

// On a thread of Aurora
void OnDrawDone() {
    PortInterruptPost(RunDrawDone, NULL);
}

void WaitForDrawDone(void*) {
    AuroraGXDrawDone();
}

void RunDrawSync(void* pArg) {
    if (spDrawSyncCallback != NULL) {
        spDrawSyncCallback(
            static_cast<u16>(reinterpret_cast<std::uintptr_t>(pArg)));
    }
}

// Runs everything that waits. Interrupts come only inside of OS functions
void RunInterrupts() {
    OSRestoreInterrupts(OSDisableInterrupts());
}

} // namespace

extern "C" {

/******************************************************************************
 * Start
 ******************************************************************************/

// The first call of the graphics. It also opens the window and starts Aurora
GXFifoObj* GXInit(void* base, u32 size) {
    PortVideoStart();
    spThread = OSGetCurrentThread();
    GXFifoObj* pFifo = AuroraGXInit(base, size);
    PortAuroraSetup();
    AuroraGXSetDrawDoneCallback(OnDrawDone);
    return pFifo;
}

OSThread* GXGetCurrentGXThread(void) {
    return spThread;
}

/******************************************************************************
 * End of a picture
 ******************************************************************************/

// The end of a picture. On the Wii this copies it to the memory that the TV
// shows. Here it goes to the window
void GXCopyDisp(void* dest, GXBool clear) {
    if (PortVideoIsBlack()) {
        PortAuroraClearBlack();
    }
    PortOptionsUpdate();
    AuroraGXCopyDisp(dest, clear);
    PortVideoPresent();
}

GXDrawDoneCallback GXSetDrawDoneCallback(GXDrawDoneCallback callback) {
    const GXDrawDoneCallback pOld = spDrawDoneCallback;
    spDrawDoneCallback = callback;
    return pOld;
}

void GXDrawDone(void) {
    PortInterruptWait(WaitForDrawDone, NULL);
    // The Wii calls the callback before the wait ends
    RunInterrupts();
}

/**
 * Aurora does not say how far it is. The game only measures the time with this,
 * so each mark counts as reached at once
 */
void GXSetDrawSync(u16 token) {
    PortInterruptPost(RunDrawSync, reinterpret_cast<void*>(
                                       static_cast<std::uintptr_t>(token)));
}

GXDrawSyncCallback GXSetDrawSyncCallback(GXDrawSyncCallback callback) {
    const GXDrawSyncCallback pOld = spDrawSyncCallback;
    spDrawSyncCallback = callback;
    return pOld;
}

/******************************************************************************
 * Texture memory of the Wii. Aurora manages its own
 ******************************************************************************/

void GXInitTlutRegion(GXTlutRegion*, u32, GXTlutSize) {}

GXTexRegionCallback GXSetTexRegionCallback(GXTexRegionCallback callback) {
    const GXTexRegionCallback pOld = spTexRegionCallback;
    spTexRegionCallback = callback;
    return pOld;
}

GXTlutRegionCallback GXSetTlutRegionCallback(GXTlutRegionCallback callback) {
    const GXTlutRegionCallback pOld = spTlutRegionCallback;
    spTlutRegionCallback = callback;
    return pOld;
}

/******************************************************************************
 * Settings
 ******************************************************************************/

/**
 * Fog depends on the depth, but at the side of the picture a point is further
 * away than its depth. The table has the ratio for ten columns from the center
 * to the side, 32 dots apart, with 8 bits after the point
 */
void GXInitFogAdjTable(GXFogAdjTable* table, u16 width, const Mtx44 proj) {
    const bool perspective = proj[3][3] == 0.0f;
    // Half of the width of the view at a depth of 1. Without perspective the
    // rays are parallel, and the Wii takes an angle of view of 60 degrees
    const f32 side =
        perspective ? 1.0f / proj[0][0] : 1.0f / (proj[0][0] * 1.7320508f);

    for (u32 i = 0; i < GX_FOG_ADJ_TABLE_SZ; i++) {
        const f32 x = static_cast<f32>((i + 1) * 32) * 2.0f / width * side;
        table->r[i] =
            static_cast<u32>(std::sqrt(1.0f + x * x) * 256.0f) & 0xFFF;
    }
}

// The object has the opposite direction, behind color, factors and position
void GXGetLightDir(const GXLightObj* light, f32* x, f32* y, f32* z) {
    const f32* pDir = reinterpret_cast<const f32*>(light) + 10;
    *x = -pDir[0];
    *y = -pDir[1];
    *z = -pDir[2];
}

// Which stages use a texture for the coordinates of another one
void __GXSetIndirectMask(u32 mask) {
    PortPipeCommand(GX_FIFO_CMD_LOAD_BP_REG,
                    0x0F << GX_BP_OPCODE_SHIFT | (mask & 0xFF));
}

/******************************************************************************
 * Screen modes
 ******************************************************************************/

#define SAMPLE_PATTERN                                                         \
    {{6, 6}, {6, 6}, {6, 6}, {6, 6}, {6, 6}, {6, 6},                           \
     {6, 6}, {6, 6}, {6, 6}, {6, 6}, {6, 6}, {6, 6}}

#define SCREEN_MODE(name, mode, height, y)                                     \
    GXRenderModeObj name = {mode,                                              \
                            640,                                               \
                            height,                                            \
                            height,                                            \
                            40,                                                \
                            y,                                                 \
                            640,                                               \
                            height,                                            \
                            VI_XFBMODE_DF,                                     \
                            GX_FALSE,                                          \
                            GX_FALSE,                                          \
                            SAMPLE_PATTERN,                                    \
                            {8, 8, 10, 12, 10, 8, 8}}

SCREEN_MODE(GXNtsc480IntDf, VI_TVMODE_NTSC_INT, 480, 0);
SCREEN_MODE(GXMpal480IntDf, VI_TVMODE_MPAL_INT, 480, 0);
SCREEN_MODE(GXEurgb60Hz480IntDf, VI_TVMODE_EURGB60_INT, 480, 0);
SCREEN_MODE(GXPal528IntDf, VI_TVMODE_PAL_INT, 528, 23);

} // extern "C"
