#include <port/PortSound.h>

#include <revolution/AI.h>
#include <revolution/AX.h>
#include <revolution/AXFX.h>
#include <revolution/OS.h>

#include <cmath>
#include <cstring>

// The sound library of the Wii: its clock, and the voices and buses that the game
// asks for. PortSoundMixer.cpp plays them, PortSoundOutput.cpp hands the sound to
// Windows, and the effects are in src/revolution/AXFX.
//
// The game waits for sounds, so all of this also runs when nobody listens: a voice has
// to move through its samples and stop at the end, and the callback every 3 ms drives
// the sound thread with its sequences and fades.

namespace {

/******************************************************************************
 * Clock
 ******************************************************************************/
// Alarms are late when the game does not call the OS for a while. The missed frames
// follow, but not more than this at once.
const int FRAMES_AT_ONCE_MAX = 10;

bool sInitialized;
OSAlarm sAlarm;
s64 sNextFrame;
AIDMACallback spDmaCallback;
AXOutCallback spOutCallback;

/******************************************************************************
 * Voices
 ******************************************************************************/
AXVPB sVoices[AX_VOICE_MAX];
// The voice with the lowest number got its priority first
u32 sVoiceAge[AX_VOICE_MAX];
u32 sNextAge;

/******************************************************************************
 * Effect buses
 ******************************************************************************/
PortSoundAux sAuxBuses[PORT_SOUND_AUX_MAX];
u32 sMode = AX_OUTPUT_STEREO;
u16 sMasterVolume = AX_MAX_VOLUME;

/******************************************************************************
 * Speakers of the Wii Remotes
 ******************************************************************************/
// The game takes them when it calls the OS, so there can be some for a long picture
const s32 RMT_SAMPLES_MAX = AX_SAMPLES_PER_FRAME_RMT * 40;
s32 sRmtSamples;
s16 sRmtBuffers[AX_RMT_MAX][RMT_SAMPLES_MAX];

// Keeps the alarm of the sound away while it exists
class InterruptLock {
public:
    InterruptLock() : mOld(OSDisableInterrupts()) {}
    ~InterruptLock() {
        OSRestoreInterrupts(mOld);
    }

private:
    BOOL mOld;
};

// The time of one frame (3 ms), in ticks of the clock of the Wii
s64 GetFrameTicks() {
    return static_cast<s64>(OS_TIME_SPEED) * AX_SAMPLES_PER_FRAME /
           AX_SAMPLE_RATE;
}

// One frame of the library: 96 samples, or 3 ms
void ProcessFrame() {
    for (int i = 0; i < AX_VOICE_MAX; i++) {
        PortSoundMixerSync(&sVoices[i]);
    }

    s16 samples[AX_SAMPLES_PER_FRAME * 2];
    PortSoundMixerRun(sMode, sMasterVolume, sAuxBuses, samples);
    PortSoundOutputWrite(samples);

    if (sRmtSamples + AX_SAMPLES_PER_FRAME_RMT > RMT_SAMPLES_MAX) {
        AXRmtAdvancePtr(AX_SAMPLES_PER_FRAME_RMT); // Nobody took the oldest ones
    }
    for (int i = 0; i < AX_RMT_MAX; i++) {
        PortSoundMixerGetRemote(i, sRmtBuffers[i] + sRmtSamples);
    }
    sRmtSamples += AX_SAMPLES_PER_FRAME_RMT;

    if (spOutCallback != NULL) {
        spOutCallback();
    }
}

// Takes the place of the interrupt that asks for more sound. If the program was
// busy, this makes the missing frames at once, but only up to a limit
void AlarmHandler(OSAlarm* /* pAlarm */, OSContext* /* pCtx */) {
    const s64 period = GetFrameTicks();
    const s64 now = OSGetTime();

    for (int i = 0; i < FRAMES_AT_ONCE_MAX && sNextFrame <= now; i++) {
        sNextFrame += period;
        if (spDmaCallback != NULL) {
            spDmaCallback();
        }
    }

    if (sNextFrame <= now) {
        sNextFrame = now + period;
    }
}

// Sets a voice back for a new owner. A voice that still plays fades out
void SetVoice(AXVPB* pVoice, u32 prio, AXVoiceCallback pCallback,
              uintptr_t userContext) {
    if (pVoice->pb.state == AX_VOICE_RUN) {
        pVoice->depop = TRUE;
    }
    std::memset(&pVoice->pb, 0, sizeof(pVoice->pb));
    pVoice->priority = prio;
    pVoice->callback = pCallback;
    pVoice->userContext = userContext;
    pVoice->sync = AX_PBSYNC_ALL;
    sVoiceAge[pVoice->index] = sNextAge++;
}

} // namespace

extern "C" {

/******************************************************************************
 * AI
 ******************************************************************************/
void AIInit(void* /* stack */) {}

AIDMACallback AIRegisterDMACallback(AIDMACallback callback) {
    InterruptLock lock;
    AIDMACallback old = spDmaCallback;
    spDmaCallback = callback;
    return old;
}

/******************************************************************************
 * AX
 ******************************************************************************/
void AXInit(void) {
    if (sInitialized) {
        return;
    }
    sInitialized = true;

    for (u32 i = 0; i < AX_VOICE_MAX; i++) {
        sVoices[i].index = i;
        sVoices[i].priority = AX_PRIORITY_FREE;
    }
    for (int i = 0; i < ARRAY_SIZE(sAuxBuses); i++) {
        sAuxBuses[i].volume = AX_MAX_VOLUME;
    }

    // Like on the Wii, the library is the first callback of the output. The game
    // puts its own callback before it for a reset.
    AIRegisterDMACallback(ProcessFrame);

    const s64 period = GetFrameTicks();
    sNextFrame = OSGetTime() + period;
    OSCreateAlarm(&sAlarm);
    OSSetPeriodicAlarm(&sAlarm, sNextFrame, period, AlarmHandler);
}

AXOutCallback AXRegisterCallback(AXOutCallback callback) {
    InterruptLock lock;
    AXOutCallback old = spOutCallback;
    spOutCallback = callback;
    return old;
}

void AXSetMode(u32 mode) {
    sMode = mode;
}

u32 AXGetMode(void) {
    return sMode;
}

void AXSetMasterVolume(u16 volume) {
    sMasterVolume = volume > AX_MAX_VOLUME ? AX_MAX_VOLUME : volume;
}

// The Wii drops voices when they take too long. Here they take no time.
void AXSetMaxDspCycles(u32 /* num */) {}

s32 AXGetMaxVoices(void) {
    return AX_VOICE_MAX;
}

AXVPB* AXAcquireVoice(u32 prio, AXVoiceCallback callback,
                      uintptr_t userContext) {
    InterruptLock lock;

    // A free voice, or the oldest one with the lowest priority below this one
    AXVPB* pVoice = NULL;
    for (int i = 0; i < AX_VOICE_MAX; i++) {
        AXVPB* p = &sVoices[i];

        if (p->priority == AX_PRIORITY_FREE) {
            pVoice = p;
            break;
        }
        if (p->priority < prio &&
            (pVoice == NULL || p->priority < pVoice->priority ||
             (p->priority == pVoice->priority &&
              sVoiceAge[i] < sVoiceAge[pVoice->index]))) {
            pVoice = p;
        }
    }

    if (pVoice == NULL) {
        return NULL;
    }

    // Tell the owner that the voice is gone
    if (pVoice->priority != AX_PRIORITY_FREE && pVoice->callback != NULL) {
        pVoice->callback(pVoice);
    }

    SetVoice(pVoice, prio, callback, userContext);
    return pVoice;
}

void AXFreeVoice(AXVPB* vpb) {
    InterruptLock lock;
    SetVoice(vpb, AX_PRIORITY_FREE, NULL, 0);
}

void AXSetVoicePriority(AXVPB* vpb, u32 prio) {
    InterruptLock lock;
    vpb->priority = prio;
    sVoiceAge[vpb->index] = sNextAge++;
}

// The mixer takes the change with the next frame. The same goes for all
// functions that change a voice: they set a flag in "sync"
void AXSetVoiceState(AXVPB* vpb, u16 state) {
    InterruptLock lock;
    if (vpb->pb.state == state) {
        return;
    }
    vpb->pb.state = state;
    vpb->sync |= AX_PBSYNC_STATE;
    if (state == AX_VOICE_STOP) {
        vpb->depop = TRUE;
    }
}

void AXSetVoiceAddr(AXVPB* vpb, AXPBADDR* addr) {
    InterruptLock lock;
    vpb->pb.addr = *addr;
    if (addr->format != AX_SAMPLE_FORMAT_DSP_ADPCM) {
        std::memset(&vpb->pb.adpcm, 0, sizeof(vpb->pb.adpcm));
    }
    vpb->sync &= ~(AX_PBSYNC_LOOP_FLAG | AX_PBSYNC_LOOP_ADDR |
                   AX_PBSYNC_END_ADDR | AX_PBSYNC_CURR_ADDR);
    vpb->sync |= AX_PBSYNC_ADDR | AX_PBSYNC_ADPCM;
}

// A filter of the form y = a * x + b * (last y), with the volume cut in half at the
// frequency. The factors have 15 bits for the fraction.
void AXGetLpfCoefs(u16 freq, u16* a, u16* b) {
    const f32 c =
        2.0f - std::cos(2.0f * static_cast<f32>(M_PI) * freq / AX_SAMPLE_RATE);
    const f32 factor = c - std::sqrt(c * c - 1.0f);

    *b = static_cast<u16>(factor * 32767.0f);
    *a = static_cast<u16>(32767 - *b);
}

/******************************************************************************
 * AX: effect buses
 ******************************************************************************/
#define DEFINE_AUX_FUNCTIONS(NAME, INDEX)                                      \
    void AXRegisterAux##NAME##Callback(AXAuxCallback callback,                 \
                                       void* context) {                        \
        InterruptLock lock;                                                    \
        sAuxBuses[INDEX].pCallback = callback;                                 \
        sAuxBuses[INDEX].pContext = context;                                   \
    }                                                                          \
    void AXGetAux##NAME##Callback(AXAuxCallback* callback, void** context) {   \
        InterruptLock lock;                                                    \
        *callback = sAuxBuses[INDEX].pCallback;                                \
        *context = sAuxBuses[INDEX].pContext;                                  \
    }                                                                          \
    u16 AXGetAux##NAME##ReturnVolume(void) {                                   \
        return sAuxBuses[INDEX].volume;                                        \
    }                                                                          \
    void AXSetAux##NAME##ReturnVolume(u16 volume) {                            \
        sAuxBuses[INDEX].volume = volume;                                      \
    }

DEFINE_AUX_FUNCTIONS(A, 0)
DEFINE_AUX_FUNCTIONS(B, 1)
DEFINE_AUX_FUNCTIONS(C, 2)

/******************************************************************************
 * AX: speakers of the Wii Remotes
 ******************************************************************************/
s32 AXRmtGetSamplesLeft(void) {
    return sRmtSamples;
}

// The sound for the speaker of a remote, with 6000 samples per second. The game
// reads it here and says with AXRmtAdvancePtr how much it took
s32 AXRmtGetSamples(s32 chan, s16* out, s32 num) {
    InterruptLock lock;
    if (num > sRmtSamples) {
        num = sRmtSamples;
    }
    std::memcpy(out, sRmtBuffers[chan], num * sizeof(s16));
    return num;
}

s32 AXRmtAdvancePtr(s32 num) {
    InterruptLock lock;
    if (num > sRmtSamples) {
        num = sRmtSamples;
    }
    sRmtSamples -= num;
    for (int i = 0; i < AX_RMT_MAX; i++) {
        std::memmove(sRmtBuffers[i], sRmtBuffers[i] + num,
                     sRmtSamples * sizeof(s16));
    }
    return num;
}

/******************************************************************************
 * AXFX: memory for the effects. The game sets both functions before it starts one
 ******************************************************************************/
AXFXAllocHook __AXFXAlloc;
AXFXFreeHook __AXFXFree;

void AXFXSetHooks(AXFXAllocHook alloc, AXFXFreeHook free) {
    __AXFXAlloc = alloc;
    __AXFXFree = free;
}

void AXFXGetHooks(AXFXAllocHook* alloc, AXFXFreeHook* free) {
    *alloc = __AXFXAlloc;
    *free = __AXFXFree;
}

} // extern "C"
