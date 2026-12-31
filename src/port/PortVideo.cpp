#include <port/PortAurora.h>
#include <port/PortInterrupt.h>
#include <port/PortVideo.h>

#include <revolution/OS.h>
#include <revolution/VI.h>

/**
 * The screen timing (VI) and the window
 *
 * The game follows the TV: its main loop sleeps until the next retrace, 59.94
 * times per second. An alarm takes the place of the TV. It does not depend on
 * the screen of the PC, so the game has the same speed on all of them.
 *
 * The picture goes to the window as soon as the game has copied it (GXCopyDisp).
 * The buffers of the game (XFB) stay empty. They only tell the game which
 * picture would be on the TV.
 */

BOOL gPortVideoHidden;

namespace {

// 60000 / 1001 per second. That is no whole number of ticks
const s64 RETRACES = 60000;
const s64 RETRACE_SECONDS = 1001;

// How many missed retraces run after a long wait. The others only count
const s64 RETRACE_MAX = 10;

// What VI shows. A change goes through three of these: sSet from the functions,
// then sFlushed with VIFlush, and sShown with the next retrace
struct Screen {
    void* pBuffer;
    BOOL black;
};

OSThread* spThread; // has the window
bool sStarted;

OSAlarm sAlarm;
OSThreadQueue sQueue;
OSTime sStartTime;
s64 sDone;
s32 sRetraceCount;

Screen sSet = {NULL, TRUE};
Screen sFlushed = {NULL, TRUE};
Screen sShown = {NULL, TRUE};
bool sHasFlushed;
bool sBlackInWindow = true;

VIRetraceCallback spPreCallback;
VIRetraceCallback spPostCallback;

// One picture of the TV. The threads that wait in VIWaitForRetrace go on
void Retrace() {
    sRetraceCount++;

    if (spPreCallback != NULL) {
        spPreCallback(sRetraceCount);
    }

    if (sHasFlushed) {
        sHasFlushed = false;
        sShown = sFlushed;
    }

    if (spPostCallback != NULL) {
        spPostCallback(sRetraceCount);
    }
    OSWakeupThread(&sQueue);
}

void OnAlarm(OSAlarm*, OSContext*);

// Counts from the start and not from the last alarm, so that errors do not add
// up
void SetNextAlarm(OSTime now) {
    const s64 perStep = static_cast<s64>(OS_TIME_SPEED) * RETRACE_SECONDS;
    const OSTime next =
        sStartTime + ((sDone + 1) * perStep + RETRACES - 1) / RETRACES;
    OSSetAlarm(&sAlarm, next > now ? next - now : 1, OnAlarm);
}

// Makes the retraces that are due. After a long stop most of them only count
void OnAlarm(OSAlarm*, OSContext*) {
    const OSTime now = OSGetTime();
    const s64 perStep = static_cast<s64>(OS_TIME_SPEED) * RETRACE_SECONDS;
    const s64 due = (now - sStartTime) * RETRACES / perStep;

    s64 num = due - sDone;
    sDone = due;
    if (num > RETRACE_MAX) {
        sRetraceCount += static_cast<s32>(num - RETRACE_MAX);
        num = RETRACE_MAX;
    }
    for (; num > 0; num--) {
        Retrace();
    }
    SetNextAlarm(now);
}

// The player closed the window. That is the power button of the Wii: the game
// can end by itself
void Handle(PortAuroraResult result) {
    static bool sAsked;

    if (result == PORT_AURORA_OK) {
        return;
    }
    // A second try ends a game that does not answer
    if (result == PORT_AURORA_CLOSE_NOW || sAsked) {
        OSShutdownSystem();
    }
    sAsked = true;
    PortSystemPowerButton();
}

// These two run in PortInterruptWait, which takes only this kind of function
void Present(void* pResult) {
    *static_cast<PortAuroraResult*>(pResult) = PortAuroraPresent();
}

void Update(void* pResult) {
    *static_cast<PortAuroraResult*>(pResult) = PortAuroraUpdate();
}

// Interrupts run only inside of OS functions
void RunInterrupts() {
    OSRestoreInterrupts(OSDisableInterrupts());
}

} // namespace

void PortVideoStart(void) {
    if (spThread == NULL) {
        spThread = OSGetCurrentThread();
        PortAuroraStart(gPortVideoHidden);
    }
}

void PortVideoStop(void) {
    if (spThread != NULL && spThread == OSGetCurrentThread()) {
        spThread = NULL;
        PortAuroraStop();
    }
}

void PortVideoPresent(void) {
    sBlackInWindow = sShown.black;
    PortAuroraResult result;
    PortInterruptWait(Present, &result);
    Handle(result);
}

BOOL PortVideoIsBlack(void) {
    return sShown.black;
}

extern "C" {

void AuroraGXCopyDisp(void* dest, u8 clear);

/******************************************************************************
 * Timing
 ******************************************************************************/

// Starts the alarm that takes the place of the TV
void VIInit(void) {
    if (sStarted) {
        return;
    }
    PortVideoStart();

    const BOOL enabled = OSDisableInterrupts();
    sStarted = true;
    OSInitThreadQueue(&sQueue);
    OSCreateAlarm(&sAlarm);
    sStartTime = OSGetTime();
    SetNextAlarm(sStartTime);
    OSRestoreInterrupts(enabled);
}

void VIWaitForRetrace(void) {
    const BOOL enabled = OSDisableInterrupts();
    const s32 count = sRetraceCount;
    do {
        OSSleepThread(&sQueue);
    } while (count == sRetraceCount);
    OSRestoreInterrupts(enabled);

    if (spThread != OSGetCurrentThread()) {
        return;
    }
    if (sShown.black && !sBlackInWindow) {
        // The game waits with a black screen and draws nothing more
        PortAuroraClearBlack();
        AuroraGXCopyDisp(NULL, FALSE);
        PortVideoPresent();
    } else {
        // Waits as long as the user moves the window
        PortAuroraResult result;
        PortInterruptWait(Update, &result);
        Handle(result);
    }
}

s32 VIGetRetraceCount(void) {
    RunInterrupts();
    return sRetraceCount;
}

VIRetraceCallback VISetPreRetraceCallback(VIRetraceCallback callback) {
    const BOOL enabled = OSDisableInterrupts();
    const VIRetraceCallback pOld = spPreCallback;
    spPreCallback = callback;
    OSRestoreInterrupts(enabled);
    return pOld;
}

VIRetraceCallback VISetPostRetraceCallback(VIRetraceCallback callback) {
    const BOOL enabled = OSDisableInterrupts();
    const VIRetraceCallback pOld = spPostCallback;
    spPostCallback = callback;
    OSRestoreInterrupts(enabled);
    return pOld;
}

/******************************************************************************
 * Settings. VIFlush hands them over to the next retrace
 ******************************************************************************/

void VISetNextFrameBuffer(void* fb) {
    sSet.pBuffer = fb;
}

void* VIGetCurrentFrameBuffer(void) {
    return sShown.pBuffer;
}

void VISetBlack(BOOL black) {
    sSet.black = black;
}

void VIFlush(void) {
    const BOOL enabled = OSDisableInterrupts();
    sFlushed = sSet;
    sHasFlushed = true;
    OSRestoreInterrupts(enabled);
}

/******************************************************************************
 * The TV: 60 Hz, progressive, with a component cable. PortSystem.cpp has the
 * settings of the Wii that belong to it
 ******************************************************************************/

// A US console with a progressive picture. The answers fit to the settings in
// PortSystem.cpp
VITVFormat VIGetTvFormat(void) {
    return VI_TVFORMAT_NTSC;
}

VIScanMode VIGetScanMode(void) {
    return VI_SCANMODE_PROG;
}

u32 VIGetDTVStatus(void) {
    return 1;
}

// Only for the video signal of the Wii
void VISetTrapFilter(u8) {}

// The Wii gets darker when nobody plays. A PC has its own way for that
BOOL VIEnableDimming(BOOL enable) {
    static BOOL sDimming = TRUE;
    const BOOL old = sDimming;
    sDimming = enable;
    return old;
}

} // extern "C"
