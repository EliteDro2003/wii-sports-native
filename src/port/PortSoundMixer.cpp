#include <port/PortAddress.h>
#include <port/PortSound.h>

#include <revolution/AX.h>

#include <cmath>
#include <cstring>

// The work of the sound chip (DSP): reads the samples of up to 96 voices, changes
// their speed and volume, and adds them up.
//
// On the Wii the chip works on its own copies of the voices. Once per frame the
// library copies what the game has marked with a sync flag, and copies back how far
// the chip got. This is the same here, because the game depends on it: it writes
// values that are not meant to be used, for example the volume of the last frame.
//
// Differences from the Wii:
// - An effect returns its sound in the same frame. On the Wii it takes 2 more.
// - The filters for the change of speed and the limiter are our own. The tables of
//   the chip are not part of the game.
// - The delay between the ears (ITD) and effects on the speakers of the Wii Remotes
//   are missing. The game does not use them.

namespace {

const int FRAME = AX_SAMPLES_PER_FRAME;

/******************************************************************************
 * Buses
 ******************************************************************************/
const int BUS_NUM = 1 + PORT_SOUND_AUX_MAX; // The first one is the main bus
const int CHAN_NUM = 3;                     // Left, right, surround

// The library also passes a fourth channel to effects
s32 sBuses[BUS_NUM][AX_DPL2_MAX][FRAME];

// The speakers of the Wii Remotes. The end of the last frame is in front of this one,
// because the filter for the lower speed needs it
const int RMT_FILTER = 64;
s32 sRmtBuses[AX_RMT_MAX][RMT_FILTER + FRAME];

// First bit of each bus in the mixer control. From there: left, right, change of
// both volumes, surround, change of its volume
const int BUS_SHIFTS[BUS_NUM] = {0, 16, 21, 26};

/******************************************************************************
 * Voices
 ******************************************************************************/
AXPB sVoices[AX_VOICE_MAX];

// What a voice leaves behind when it stops in the middle of a wave. It goes back to
// zero slowly, because a jump makes a click.
s32 sRests[BUS_NUM][CHAN_NUM];
const s32 REST_STEP = 20;

// Limits a value to 16 bits
int Clamp16(int value) {
    return value < -32768 ? -32768 : value > 32767 ? 32767 : value;
}

// AXPB stores signed numbers as u16
s16 ToSigned(u16 value) {
    return static_cast<s16>(value);
}

// AXPB splits numbers of 32 bits into two halves
u32 GetAddress(u16 hi, u16 lo) {
    return static_cast<u32>(hi) << 16 | lo;
}

// Index of a bus and channel in the last samples of a voice (AXPBDPOP)
int GetLastIndex(int bus, int chan) {
    return chan * BUS_NUM + bus;
}

// Adds the last values of a voice that stops to the rests. They go down to 0
// slowly, because a jump to 0 is a crack
void LeaveRest(AXPB& rPb) {
    s16* pLast = &rPb.dpop.aL;
    for (int bus = 0; bus < BUS_NUM; bus++) {
        for (int chan = 0; chan < CHAN_NUM; chan++) {
            sRests[bus][chan] += pLast[GetLastIndex(bus, chan)];
        }
    }
    std::memset(&rPb.dpop, 0, sizeof(rPb.dpop));
}

/******************************************************************************
 * Reading of samples
 ******************************************************************************/
class Reader {
public:
    // Goes on where the last frame ended
    explicit Reader(AXPB& rPb)
        : mPb(rPb),
          mFormat(rPb.addr.format),
          mCurrent(
              GetAddress(rPb.addr.currentAddressHi, rPb.addr.currentAddressLo)),
          mEnd(GetAddress(rPb.addr.endAddressHi, rPb.addr.endAddressLo)) {

        if (IsAdpcm()) {
            // Addresses of ADPCM count half bytes. 16 of them are one block, and the
            // first two are its header
            if (mEnd % AX_ADPCM_NIBBLES_PER_FRAME < 2) {
                mEnd += 2 - mEnd % AX_ADPCM_NIBBLES_PER_FRAME;
            }
        }
        FindData();
        if (IsAdpcm() && mCurrent % AX_ADPCM_NIBBLES_PER_FRAME < 2) {
            mCurrent -= mCurrent % AX_ADPCM_NIBBLES_PER_FRAME;
            ReadHeader();
        }
    }

    ~Reader() {
        mPb.addr.currentAddressHi = static_cast<u16>(mCurrent >> 16);
        mPb.addr.currentAddressLo = static_cast<u16>(mCurrent & 0xFFFF);
    }

    // The next sample. 0 behind the end of a sound without a loop
    int Next() {
        if (mPb.state != AX_VOICE_RUN) {
            return 0;
        }

        const int sample = mpData != NULL ? Decode() : 0;
        if (mCurrent == mEnd) {
            Loop();
        } else {
            mCurrent++;
            if (IsAdpcm() && mCurrent % AX_ADPCM_NIBBLES_PER_FRAME == 0) {
                ReadHeader();
            }
        }
        return sample;
    }

private:
    bool IsAdpcm() const {
        return mFormat == AX_SAMPLE_FORMAT_DSP_ADPCM;
    }

    // The address of the byte. Voices count in samples, or in half bytes for
    // ADPCM
    u32 GetByte(u32 address) const {
        return IsAdpcm()                              ? address / 2
               : mFormat == AX_SAMPLE_FORMAT_PCM_S16 ? address * 2
                                                      : address;
    }

    // Needed again after a jump, because a loop can start in another block of
    // memory
    void FindData() {
        // The chip compares only for the end itself, so a voice behind it goes on.
        // Such a voice stays silent, because there may be no memory
        mFirstByte = GetByte(mCurrent);
        mpData = mCurrent <= mEnd ? static_cast<const u8*>(
                                        PortPointerFromAddress(mFirstByte))
                                  : NULL;
    }

    // The byte of the current sample
    const u8* GetData() const {
        return mpData + (GetByte(mCurrent) - mFirstByte);
    }

    // Each block of ADPCM starts with a byte that has the scale and the factors
    void ReadHeader() {
        if (mpData != NULL) {
            mPb.adpcm.pred_scale = *GetData();
        }
        mCurrent += 2;
    }

    // PCM with 16 or 8 bits, or the ADPCM of the Wii: each sample is a guess
    // from the two before it, plus the stored difference
    int Decode() {
        const u8* pData = GetData();
        if (mFormat == AX_SAMPLE_FORMAT_PCM_S16) {
            return ToSigned(static_cast<u16>(pData[0] << 8 | pData[1]));
        }
        if (!IsAdpcm()) {
            return static_cast<s8>(*pData) * 256;
        }

        AXPBADPCM& rAdpcm = mPb.adpcm;
        const int nibble = mCurrent % 2 == 0 ? *pData >> 4 : *pData & 0xF;
        const int scale = 1 << (rAdpcm.pred_scale & 0xF);
        const u16* pFactors = rAdpcm.a[rAdpcm.pred_scale >> 4 & 7];

        const s64 value =
            static_cast<s64>((nibble ^ 8) - 8) * scale * 2048 + 1024 +
            static_cast<s64>(ToSigned(pFactors[0])) * ToSigned(rAdpcm.yn1) +
            static_cast<s64>(ToSigned(pFactors[1])) * ToSigned(rAdpcm.yn2);
        const s64 sample = value >> 11;
        const int result = sample < -32768  ? -32768
                           : sample > 32767 ? 32767
                                            : static_cast<int>(sample);

        rAdpcm.yn2 = rAdpcm.yn1;
        rAdpcm.yn1 = static_cast<u16>(result);
        return result;
    }

    // After the end, the chip always goes to the loop address. For sounds without a
    // loop, the game puts silence there and looks if the voice has arrived.
    void Loop() {
        const AXPBADDR& rAddr = mPb.addr;
        mCurrent = GetAddress(rAddr.loopAddressHi, rAddr.loopAddressLo);

        if (!rAddr.loopFlag) {
            mPb.state = AX_VOICE_STOP;
            return;
        }
        if (IsAdpcm()) {
            mPb.adpcm.pred_scale = mPb.adpcmLoop.loop_pred_scale;
            // The data of a stream goes on behind the loop
            if (mPb.type != AX_VOICE_STREAM) {
                mPb.adpcm.yn1 = mPb.adpcmLoop.loop_yn1;
                mPb.adpcm.yn2 = mPb.adpcmLoop.loop_yn2;
            }
        }
        FindData();
    }

    AXPB& mPb;
    const u16 mFormat;
    u32 mCurrent;
    u32 mEnd;
    const u8* mpData; // At mFirstByte
    u32 mFirstByte;
};

/******************************************************************************
 * Speed
 ******************************************************************************/
// Four samples around a point between the second and the third one. The game selects
// the filter that keeps sound up to 8, 12 or 16 kHz.
const int FILTER_NUM = 3;
const int FILTER_STEPS = 256;
f32 sFilters[FILTER_NUM][FILTER_STEPS][4];
bool sHasFilters;

// The factors that make values between two samples. The Wii has a table for
// this. These are calculated (a sinc with a window)
void MakeFilters() {
    sHasFilters = true;
    const f64 PI = 3.14159265358979323846;

    for (int filter = 0; filter < FILTER_NUM; filter++) {
        const f64 width = (filter + 2) / 4.0;
        for (int step = 0; step < FILTER_STEPS; step++) {
            f64 factors[4];
            f64 sum = 0.0;
            for (int i = 0; i < 4; i++) {
                const f64 x = i - 1 - static_cast<f64>(step) / FILTER_STEPS;
                const f64 angle = PI * x * width;
                const f64 window = 0.5 + 0.5 * std::cos(PI * x / 2.0);
                factors[i] =
                    (x == 0.0 ? 1.0 : std::sin(angle) / angle) * window;
                sum += factors[i];
            }
            for (int i = 0; i < 4; i++) {
                sFilters[filter][step][i] = static_cast<f32>(factors[i] / sum);
            }
        }
    }
}

// Reads one frame of a voice, and changes its speed to 32000 samples per second
void ReadFrame(AXPB& rPb, int* pSamples) {
    enum { SRC_4TAP, SRC_LINEAR, SRC_NONE };

    Reader reader(rPb);
    int last[4];
    for (int i = 0; i < 4; i++) {
        last[i] = ToSigned(rPb.src.last_samples[i]);
    }

    const bool changes = rPb.srcSelect != SRC_NONE;
    const u32 ratio =
        changes ? GetAddress(rPb.src.ratioHi, rPb.src.ratioLo) : 0x10000;
    const int filter =
        rPb.coefSelect < FILTER_NUM ? rPb.coefSelect : FILTER_NUM - 1;
    u32 part = changes ? rPb.src.currentAddressFrac : 0;

    for (int i = 0; i < FRAME; i++) {
        const u64 next = static_cast<u64>(part) + ratio;
        for (u32 num = static_cast<u32>(next >> 16); num > 0; num--) {
            last[0] = last[1];
            last[1] = last[2];
            last[2] = last[3];
            last[3] = reader.Next();
        }
        part = static_cast<u32>(next & 0xFFFF);

        if (rPb.srcSelect == SRC_4TAP) {
            const f32* pFactors =
                sFilters[filter][part * FILTER_STEPS >> 16];
            const f32 sum = last[0] * pFactors[0] + last[1] * pFactors[1] +
                            last[2] * pFactors[2] + last[3] * pFactors[3];
            pSamples[i] = Clamp16(static_cast<int>(std::floor(sum + 0.5f)));
        } else {
            pSamples[i] =
                last[1] + static_cast<int>(
                              static_cast<s64>(last[2] - last[1]) * part >> 16);
        }
    }

    if (changes) {
        rPb.src.currentAddressFrac = static_cast<u16>(part);
    }
    for (int i = 0; i < 4; i++) {
        rPb.src.last_samples[i] = static_cast<u16>(last[i]);
    }
}

/******************************************************************************
 * Volume and filters of a voice
 ******************************************************************************/
void ApplyVolume(AXPBVE& rVe, int* pSamples) {
    u16 volume = rVe.currentVolume;
    for (int i = 0; i < FRAME; i++) {
        pSamples[i] = Clamp16(static_cast<int>(
            static_cast<s64>(pSamples[i]) * volume >> 15));
        volume = static_cast<u16>(volume + rVe.currentDelta);
    }
    rVe.currentVolume = volume;
}

// A filter with one step, which takes away high tones
void ApplyLpf(AXPBLPF& rLpf, int* pSamples) {
    int last = ToSigned(rLpf.yn1);
    for (int i = 0; i < FRAME; i++) {
        const s64 sum = static_cast<s64>(rLpf.a0) * pSamples[i] +
                        static_cast<s64>(rLpf.b0) * last;
        last = Clamp16(static_cast<int>(sum >> 15));
        pSamples[i] = last;
    }
    rLpf.yn1 = static_cast<u16>(last);
}

// A filter with two steps. The game chooses its kind with the factors
void ApplyBiquad(AXPBBIQUAD& rBiquad, int* pSamples) {
    for (int i = 0; i < FRAME; i++) {
        const s64 sum =
            static_cast<s64>(ToSigned(rBiquad.b0)) * pSamples[i] +
            static_cast<s64>(ToSigned(rBiquad.b1)) * ToSigned(rBiquad.xn1) +
            static_cast<s64>(ToSigned(rBiquad.b2)) * ToSigned(rBiquad.xn2) +
            static_cast<s64>(ToSigned(rBiquad.a1)) * ToSigned(rBiquad.yn1) +
            static_cast<s64>(ToSigned(rBiquad.a2)) * ToSigned(rBiquad.yn2);
        const int result = Clamp16(static_cast<int>(sum >> 14));

        rBiquad.xn2 = rBiquad.xn1;
        rBiquad.xn1 = static_cast<u16>(pSamples[i]);
        rBiquad.yn2 = rBiquad.yn1;
        rBiquad.yn1 = static_cast<u16>(result);
        pSamples[i] = result;
    }
}

/******************************************************************************
 * Mixing
 ******************************************************************************/
// Adds the samples to one channel of a bus
void Add(const int* pSamples, u16* pVolume, bool changes, s32* pBus,
         s16* pLast) {
    u16 volume = pVolume[0];
    const u16 delta = changes ? pVolume[1] : 0;
    s32 value = 0;

    for (int i = 0; i < FRAME; i++) {
        value = static_cast<s32>(static_cast<s64>(pSamples[i]) * volume >> 15);
        pBus[i] += value;
        volume = static_cast<u16>(volume + delta);
    }
    pVolume[0] = volume;
    *pLast = static_cast<s16>(Clamp16(value));
}

// Adds a voice to the sound for the speakers of the remotes
void MixRemote(AXPB& rPb, const int* pSamples) {
    int samples[FRAME];
    std::memcpy(samples, pSamples, sizeof(samples));
    // Both are in the same place, and begin with the same number
    if (rPb.rmtIIR.biquad.on == AX_PB_BIQUAD_ON) {
        ApplyBiquad(rPb.rmtIIR.biquad, samples);
    } else if (rPb.rmtIIR.lpf.on == AX_PB_LPF_ON) {
        ApplyLpf(rPb.rmtIIR.lpf, samples);
    }

    const u16 volumes[AX_RMT_MAX] = {rPb.rmtMix.vMain0, rPb.rmtMix.vMain1,
                                     rPb.rmtMix.vMain2, rPb.rmtMix.vMain3};
    for (int chan = 0; chan < AX_RMT_MAX; chan++) {
        if (rPb.rmtMixerCtrl & AX_MIXER_CTRL_RMT_M0 << chan * 4) {
            for (int i = 0; i < FRAME; i++) {
                sRmtBuses[chan][RMT_FILTER + i] += static_cast<s32>(
                    static_cast<s64>(samples[i]) * volumes[chan] >> 15);
            }
        }
    }
}

// Plays one frame of a voice into all buses that it uses
void MixVoice(AXPB& rPb) {
    int samples[FRAME];
    ReadFrame(rPb, samples);

    ApplyVolume(rPb.ve, samples);
    if (rPb.lpf.on == AX_PB_LPF_ON) {
        ApplyLpf(rPb.lpf, samples);
    }
    if (rPb.biquad.on == AX_PB_BIQUAD_ON) {
        ApplyBiquad(rPb.biquad, samples);
    }

    if (rPb.remote) {
        MixRemote(rPb, samples);
    }

    std::memset(&rPb.dpop, 0, sizeof(rPb.dpop));
    s16* pLast = &rPb.dpop.aL;
    u16* pVolumes = &rPb.mix.vL;

    for (int bus = 0; bus < BUS_NUM; bus++) {
        const u32 ctrl = rPb.mixerCtrl >> BUS_SHIFTS[bus];
        // Volume and change: left and right of all buses, then surround of all
        const int volumes[CHAN_NUM] = {bus * 4, bus * 4 + 2,
                                       BUS_NUM * 4 + bus * 2};
        const u32 use[CHAN_NUM] = {AX_MIXER_CTRL_L, AX_MIXER_CTRL_R,
                                   AX_MIXER_CTRL_S};
        const u32 change[CHAN_NUM] = {AX_MIXER_CTRL_DELTA, AX_MIXER_CTRL_DELTA,
                                      AX_MIXER_CTRL_DELTA_S};

        for (int chan = 0; chan < CHAN_NUM; chan++) {
            if (ctrl & use[chan]) {
                Add(samples, pVolumes + volumes[chan], ctrl & change[chan],
                    sBuses[bus][chan], pLast + GetLastIndex(bus, chan));
            }
        }
    }
}

// See LeaveRest
void AddRests() {
    for (int bus = 0; bus < BUS_NUM; bus++) {
        for (int chan = 0; chan < CHAN_NUM; chan++) {
            s32 rest = sRests[bus][chan];
            for (int i = 0; i < FRAME && rest != 0; i++) {
                sBuses[bus][chan][i] += rest;
                rest = rest > REST_STEP    ? rest - REST_STEP
                       : rest < -REST_STEP ? rest + REST_STEP
                                           : 0;
            }
            sRests[bus][chan] = rest;
        }
    }
}

/******************************************************************************
 * Limiter: turns loud moments down, so that they are not cut off
 ******************************************************************************/
const int LIMIT_FRAMES = 10; // Until the volume is back
f32 sLimit = 1.0f;

// Makes a loud frame softer as a whole, in place of cutting off its peaks
void Limit(s32 (*pSamples)[2], s16* pOut) {
    s32 peak = 0;
    for (int i = 0; i < FRAME; i++) {
        for (int chan = 0; chan < 2; chan++) {
            const s32 value =
                pSamples[i][chan] < 0 ? -pSamples[i][chan] : pSamples[i][chan];
            peak = value > peak ? value : peak;
        }
    }

    f32 target = peak > 32767 ? 32767.0f / peak : 1.0f;
    const f32 back = sLimit + 1.0f / LIMIT_FRAMES;
    target = target > back ? back : target;

    // Down within a third of the frame, up over all of it
    const int num = target < sLimit ? FRAME / 3 : FRAME;
    const f32 step = (target - sLimit) / num;
    for (int i = 0; i < FRAME; i++) {
        const f32 factor = i < num ? sLimit + step * i : target;
        for (int chan = 0; chan < 2; chan++) {
            pOut[i * 2 + chan] = static_cast<s16>(
                factor == 1.0f
                    ? Clamp16(pSamples[i][chan])
                    : Clamp16(static_cast<int>(pSamples[i][chan] * factor)));
        }
    }
    sLimit = target;
}

} // namespace

// The mixer has its own copy of each voice. Only the parts with a flag come
// from the game. The rest goes back, so the game sees how far the sound is
void PortSoundMixerSync(AXVPB* pVoice) {
    AXPB& rTo = sVoices[pVoice->index];
    AXPB& rFrom = pVoice->pb;
    const u32 sync = pVoice->sync;

    if (pVoice->depop) {
        LeaveRest(rTo);
    }
    pVoice->sync = 0;
    pVoice->depop = FALSE;

    if (pVoice->priority == AX_PRIORITY_FREE) {
        rTo.state = AX_VOICE_STOP;
        return;
    }
    if (sync & AX_PBSYNC_ALL) {
        const AXPBDPOP last = rTo.dpop;
        rTo = rFrom;
        rTo.dpop = last;
        return;
    }

    if (sync & AX_PBSYNC_SELECT) {
        rTo.srcSelect = rFrom.srcSelect;
        rTo.coefSelect = rFrom.coefSelect;
    }
    if (sync & AX_PBSYNC_MIXER_CTRL) {
        rTo.mixerCtrl = rFrom.mixerCtrl;
    }
    if (sync & AX_PBSYNC_STATE) {
        rTo.state = rFrom.state;
    } else {
        rFrom.state = rTo.state;
    }
    if (sync & AX_PBSYNC_TYPE) {
        rTo.type = rFrom.type;
    }
    if (sync & AX_PBSYNC_MIX) {
        rTo.mix = rFrom.mix;
    }

    if (sync & AX_PBSYNC_VE_DELTA) {
        rFrom.ve.currentVolume = rTo.ve.currentVolume;
        rTo.ve.currentDelta = rFrom.ve.currentDelta;
    } else if (sync & AX_PBSYNC_VE) {
        rTo.ve = rFrom.ve;
    } else {
        rFrom.ve.currentVolume = rTo.ve.currentVolume;
    }

    // All of the address, or single parts of it
    if (sync & (AX_PBSYNC_ADDR | AX_PBSYNC_LOOP_FLAG)) {
        rTo.addr.loopFlag = rFrom.addr.loopFlag;
    }
    if (sync & (AX_PBSYNC_ADDR | AX_PBSYNC_LOOP_ADDR)) {
        rTo.addr.loopAddressHi = rFrom.addr.loopAddressHi;
        rTo.addr.loopAddressLo = rFrom.addr.loopAddressLo;
    }
    if (sync & (AX_PBSYNC_ADDR | AX_PBSYNC_END_ADDR)) {
        rTo.addr.endAddressHi = rFrom.addr.endAddressHi;
        rTo.addr.endAddressLo = rFrom.addr.endAddressLo;
    }
    if (sync & AX_PBSYNC_ADDR) {
        rTo.addr.format = rFrom.addr.format;
    }
    if (sync & (AX_PBSYNC_ADDR | AX_PBSYNC_CURR_ADDR)) {
        rTo.addr.currentAddressHi = rFrom.addr.currentAddressHi;
        rTo.addr.currentAddressLo = rFrom.addr.currentAddressLo;
    } else {
        rFrom.addr.currentAddressHi = rTo.addr.currentAddressHi;
        rFrom.addr.currentAddressLo = rTo.addr.currentAddressLo;
    }

    if (sync & AX_PBSYNC_ADPCM) {
        rTo.adpcm = rFrom.adpcm;
    }
    if (sync & AX_PBSYNC_ADPCM_LOOP) {
        rTo.adpcmLoop = rFrom.adpcmLoop;
    }

    if (sync & AX_PBSYNC_SRC_RATIO) {
        rTo.src.ratioHi = rFrom.src.ratioHi;
        rTo.src.ratioLo = rFrom.src.ratioLo;
    } else if (sync & AX_PBSYNC_SRC) {
        rTo.src = rFrom.src;
    }

    if (sync & AX_PBSYNC_LPF_COEFS) {
        rTo.lpf.a0 = rFrom.lpf.a0;
        rTo.lpf.b0 = rFrom.lpf.b0;
    } else if (sync & AX_PBSYNC_LPF) {
        rTo.lpf = rFrom.lpf;
    }

    if (sync & AX_PBSYNC_BIQUAD_COEFS) {
        rTo.biquad.b0 = rFrom.biquad.b0;
        rTo.biquad.b1 = rFrom.biquad.b1;
        rTo.biquad.b2 = rFrom.biquad.b2;
        rTo.biquad.a1 = rFrom.biquad.a1;
        rTo.biquad.a2 = rFrom.biquad.a2;
    } else if (sync & AX_PBSYNC_BIQUAD) {
        rTo.biquad = rFrom.biquad;
    }

    if (sync & AX_PBSYNC_REMOTE) {
        rTo.remote = rFrom.remote;
    }
    if (sync & AX_PBSYNC_RMT_MIXER_CTRL) {
        rTo.rmtMixerCtrl = rFrom.rmtMixerCtrl;
    }
    if (sync & AX_PBSYNC_RMTMIX) {
        rTo.rmtMix = rFrom.rmtMix;
    }
    if (sync & AX_PBSYNC_RMTIIR_BIQUAD_COEFS) {
        rTo.rmtIIR.biquad.b0 = rFrom.rmtIIR.biquad.b0;
        rTo.rmtIIR.biquad.b1 = rFrom.rmtIIR.biquad.b1;
        rTo.rmtIIR.biquad.b2 = rFrom.rmtIIR.biquad.b2;
        rTo.rmtIIR.biquad.a1 = rFrom.rmtIIR.biquad.a1;
        rTo.rmtIIR.biquad.a2 = rFrom.rmtIIR.biquad.a2;
    } else if (sync & AX_PBSYNC_RMTIIR) {
        rTo.rmtIIR = rFrom.rmtIIR;
    }
}

// 3 samples out of 16, without what is too high for the speaker
void PortSoundMixerGetRemote(int chan, s16* pOut) {
    static f32 filter[AX_SAMPLES_PER_FRAME_RMT][RMT_FILTER];
    static bool hasFilter = false;
    const f64 STEP = static_cast<f64>(FRAME) / AX_SAMPLES_PER_FRAME_RMT;
    if (!hasFilter) {
        hasFilter = true;
        const f64 PI = 3.14159265358979323846;
        const f64 WIDTH = 0.85 / STEP; // Up to 2550 Hz
        for (int i = 0; i < AX_SAMPLES_PER_FRAME_RMT; i++) {
            const f64 part = i * STEP - static_cast<int>(i * STEP);
            f64 sum = 0.0;
            for (int j = 0; j < RMT_FILTER; j++) {
                const f64 x = j - RMT_FILTER / 2 - part;
                const f64 angle = PI * x * WIDTH;
                const f64 window = 0.5 + 0.5 * std::cos(2.0 * PI * x / (RMT_FILTER + 2));
                filter[i][j] = static_cast<f32>(
                    (angle == 0.0 ? 1.0 : std::sin(angle) / angle) * window);
                sum += filter[i][j];
            }
            for (int j = 0; j < RMT_FILTER; j++) {
                filter[i][j] /= static_cast<f32>(sum);
            }
        }
    }
    for (int i = 0; i < AX_SAMPLES_PER_FRAME_RMT; i++) {
        const s32* pIn = &sRmtBuses[chan][static_cast<int>(i * STEP)];
        f32 sum = 0.0f;
        for (int j = 0; j < RMT_FILTER; j++) {
            sum += pIn[j] * filter[i][j];
        }
        pOut[i] = static_cast<s16>(Clamp16(static_cast<int>(sum)));
    }
}

// Voices, then the effects of the buses, then the volume and the limit
void PortSoundMixerRun(u32 mode, u16 volume, const PortSoundAux* pAux,
                       s16* pOut) {
    if (!sHasFilters) {
        MakeFilters();
    }

    std::memset(sBuses, 0, sizeof(sBuses));
    for (int i = 0; i < AX_RMT_MAX; i++) {
        std::memmove(sRmtBuses[i], sRmtBuses[i] + FRAME, RMT_FILTER * sizeof(s32));
        std::memset(sRmtBuses[i] + RMT_FILTER, 0, FRAME * sizeof(s32));
    }
    for (int i = 0; i < AX_VOICE_MAX; i++) {
        if (sVoices[i].state == AX_VOICE_RUN) {
            MixVoice(sVoices[i]);
        }
    }
    AddRests();

    s32(&rMain)[AX_DPL2_MAX][FRAME] = sBuses[0];
    for (int i = 0; i < PORT_SOUND_AUX_MAX; i++) {
        if (pAux[i].pCallback == NULL) {
            continue; // The sound of this bus is lost, as on the Wii
        }

        void* chans[AX_DPL2_MAX];
        for (int chan = 0; chan < AX_DPL2_MAX; chan++) {
            chans[chan] = sBuses[1 + i][chan];
        }
        pAux[i].pCallback(chans, pAux[i].pContext);

        for (int chan = 0; chan < CHAN_NUM; chan++) {
            for (int j = 0; j < FRAME; j++) {
                rMain[chan][j] += static_cast<s32>(
                    static_cast<s64>(sBuses[1 + i][chan][j]) * pAux[i].volume >>
                    15);
            }
        }
    }

    // A decoder for surround finds what is opposite on both sides. The game asks for
    // it only if the settings of the Wii do, and those say stereo
    const int right = mode == AX_OUTPUT_STEREO ? 1 : -1;
    s32 samples[FRAME][2];
    for (int i = 0; i < FRAME; i++) {
        const s64 surround = rMain[2][i];
        samples[i][0] =
            static_cast<s32>((rMain[0][i] + surround) * volume >> 15);
        samples[i][1] =
            static_cast<s32>((rMain[1][i] + surround * right) * volume >> 15);
    }
    Limit(samples, pOut);
}
