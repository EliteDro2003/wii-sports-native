#include <types.h>

#include <revolution/AI.h>
#include <revolution/AX.h>
#include <revolution/AXFX.h>
#include <revolution/OS.h>

#include <cmath>
#include <cstring>

// The sound library of the Wii, without sound.
//
// The game waits for sounds: a voice has to move through its samples and stop at
// the end, and the callback every 3 ms drives the sound thread with its sequences
// and fades. All of that happens here. What is missing is the mixer: nothing reads
// the samples, and the effects do nothing.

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
struct AuxBus {
    AXAuxCallback pCallback;
    void* pContext;
    u16 volume;
};

AuxBus sAuxBuses[3];
s32 sAuxBuffers[AX_DPL2_MAX][AX_SAMPLES_PER_FRAME];

/******************************************************************************
 * Speakers of the Wii Remotes
 ******************************************************************************/
const s32 RMT_SAMPLES_MAX = AX_SAMPLES_PER_FRAME_RMT * 10;
s32 sRmtSamples;

AXFXAllocHook spFxAlloc;
AXFXFreeHook spFxFree;

class InterruptLock {
public:
    InterruptLock() : mOld(OSDisableInterrupts()) {}
    ~InterruptLock() {
        OSRestoreInterrupts(mOld);
    }

private:
    BOOL mOld;
};

s64 GetFrameTicks() {
    return static_cast<s64>(OS_TIME_SPEED) * AX_SAMPLES_PER_FRAME /
           AX_SAMPLE_RATE;
}

u32 GetAddress(u16 hi, u16 lo) {
    return static_cast<u32>(hi) << 16 | lo;
}

// The sound chip counts ADPCM in half bytes. 16 of them are one frame, and the first
// two are its header.
u32 AddressToSample(u32 address, u16 format) {
    if (format != AX_SAMPLE_FORMAT_DSP_ADPCM) {
        return address;
    }

    const u32 nibble = address % AX_ADPCM_NIBBLES_PER_FRAME;
    return address / AX_ADPCM_NIBBLES_PER_FRAME * AX_ADPCM_SAMPLES_PER_FRAME +
           (nibble > 2 ? nibble - 2 : 0);
}

u32 SampleToAddress(u32 sample, u16 format) {
    if (format != AX_SAMPLE_FORMAT_DSP_ADPCM) {
        return sample;
    }

    return sample / AX_ADPCM_SAMPLES_PER_FRAME * AX_ADPCM_NIBBLES_PER_FRAME +
           sample % AX_ADPCM_SAMPLES_PER_FRAME + 2;
}

// Moves a voice by the samples of one frame
void AdvanceVoice(AXPB& rPb) {
    if (rPb.state != AX_VOICE_RUN) {
        return;
    }

    // How far to go, with 16 bits for the fraction
    u64 step = static_cast<u64>(AX_SAMPLES_PER_FRAME) << 16;
    if (rPb.srcSelect != 2) { // 2 plays without conversion
        step = static_cast<u64>(GetAddress(rPb.src.ratioHi, rPb.src.ratioLo)) *
               AX_SAMPLES_PER_FRAME;
        step += rPb.src.currentAddressFrac;
        rPb.src.currentAddressFrac = static_cast<u16>(step & 0xFFFF);
    }
    u32 samples = static_cast<u32>(step >> 16);

    AXPBADDR& rAddr = rPb.addr;
    const u16 format = rAddr.format;
    const u32 end = AddressToSample(
        GetAddress(rAddr.endAddressHi, rAddr.endAddressLo), format);
    u32 current = AddressToSample(
        GetAddress(rAddr.currentAddressHi, rAddr.currentAddressLo), format);

    // The chip compares only for the end itself, so a voice behind it goes on
    if (current <= end && samples > end - current) {
        samples -= end - current + 1;
        // After the end, the chip always goes to the loop address. For sounds without
        // a loop, the game puts silence there and looks if the voice has arrived.
        current = AddressToSample(
            GetAddress(rAddr.loopAddressHi, rAddr.loopAddressLo), format);

        if (!rAddr.loopFlag) {
            samples = 0;
            rPb.state = AX_VOICE_STOP;
        } else if (current <= end) {
            samples %= end - current + 1;
        }
    }

    const u32 address = SampleToAddress(current + samples, format);
    rAddr.currentAddressHi = static_cast<u16>(address >> 16);
    rAddr.currentAddressLo = static_cast<u16>(address & 0xFFFF);
}

// One frame of the library: 96 samples, or 3 ms
void ProcessFrame() {
    for (int i = 0; i < AX_VOICE_MAX; i++) {
        if (sVoices[i].priority != AX_PRIORITY_FREE) {
            AdvanceVoice(sVoices[i].pb);
        }
    }

    for (int i = 0; i < ARRAY_SIZE(sAuxBuses); i++) {
        if (sAuxBuses[i].pCallback != NULL) {
            void* chans[AX_DPL2_MAX];
            for (int j = 0; j < AX_DPL2_MAX; j++) {
                chans[j] = sAuxBuffers[j];
            }
            std::memset(sAuxBuffers, 0, sizeof(sAuxBuffers));
            sAuxBuses[i].pCallback(chans, sAuxBuses[i].pContext);
        }
    }

    sRmtSamples += AX_SAMPLES_PER_FRAME_RMT;
    if (sRmtSamples > RMT_SAMPLES_MAX) {
        sRmtSamples = RMT_SAMPLES_MAX;
    }

    if (spOutCallback != NULL) {
        spOutCallback();
    }
}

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

void SetVoice(AXVPB* pVoice, u32 prio, AXVoiceCallback pCallback,
              uintptr_t userContext) {
    std::memset(&pVoice->pb, 0, sizeof(pVoice->pb));
    pVoice->priority = prio;
    pVoice->callback = pCallback;
    pVoice->userContext = userContext;
    pVoice->sync = 0;
    pVoice->depop = 0;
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

// Surround needs the mixer
void AXSetMode(u32 /* mode */) {}
void AXSetMasterVolume(u16 /* volume */) {}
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

void AXSetVoiceState(AXVPB* vpb, u16 state) {
    InterruptLock lock;
    vpb->pb.state = state;
}

void AXSetVoiceAddr(AXVPB* vpb, AXPBADDR* addr) {
    InterruptLock lock;
    vpb->pb.addr = *addr;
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

s32 AXRmtGetSamples(s32 /* chan */, s16* out, s32 num) {
    InterruptLock lock;
    if (num > sRmtSamples) {
        num = sRmtSamples;
    }
    std::memset(out, 0, num * sizeof(s16));
    return num;
}

s32 AXRmtAdvancePtr(s32 num) {
    InterruptLock lock;
    if (num > sRmtSamples) {
        num = sRmtSamples;
    }
    sRmtSamples -= num;
    return num;
}

/******************************************************************************
 * AXFX: they need no memory and leave the sound as it is
 ******************************************************************************/
void AXFXSetHooks(AXFXAllocHook alloc, AXFXFreeHook free) {
    spFxAlloc = alloc;
    spFxFree = free;
}

void AXFXGetHooks(AXFXAllocHook* alloc, AXFXFreeHook* free) {
    *alloc = spFxAlloc;
    *free = spFxFree;
}

u32 AXFXChorusGetMemSize(const AXFX_CHORUS* /* fx */) {
    return 0;
}
BOOL AXFXChorusInit(AXFX_CHORUS* /* fx */) {
    return TRUE;
}
BOOL AXFXChorusShutdown(AXFX_CHORUS* /* fx */) {
    return TRUE;
}
BOOL AXFXChorusSettings(AXFX_CHORUS* /* fx */) {
    return TRUE;
}
void AXFXChorusCallback(void* /* chans */, void* /* context */) {}

u32 AXFXDelayGetMemSize(const AXFX_DELAY* /* fx */) {
    return 0;
}
BOOL AXFXDelayInit(AXFX_DELAY* /* fx */) {
    return TRUE;
}
void AXFXDelayShutdown(AXFX_DELAY* /* fx */) {}
BOOL AXFXDelaySettings(AXFX_DELAY* /* fx */) {
    return TRUE;
}
void AXFXDelayCallback(void* /* chans */, void* /* context */) {}

u32 AXFXReverbHiGetMemSize(AXFX_REVERBHI* /* fx */) {
    return 0;
}
BOOL AXFXReverbHiInit(AXFX_REVERBHI* /* fx */) {
    return TRUE;
}
BOOL AXFXReverbHiShutdown(AXFX_REVERBHI* /* fx */) {
    return TRUE;
}
BOOL AXFXReverbHiSettings(AXFX_REVERBHI* /* fx */) {
    return TRUE;
}
void AXFXReverbHiCallback(void* /* chans */, void* /* context */) {}

u32 AXFXReverbHiGetMemSizeDpl2(AXFX_REVERBHI_DPL2* /* fx */) {
    return 0;
}
BOOL AXFXReverbHiInitDpl2(AXFX_REVERBHI_DPL2* /* fx */) {
    return TRUE;
}
BOOL AXFXReverbHiShutdownDpl2(AXFX_REVERBHI_DPL2* /* fx */) {
    return TRUE;
}
BOOL AXFXReverbHiSettingsDpl2(AXFX_REVERBHI_DPL2* /* fx */) {
    return TRUE;
}
void AXFXReverbHiCallbackDpl2(void* /* chans */, void* /* context */) {}

} // extern "C"
