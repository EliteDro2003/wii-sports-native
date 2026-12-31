#include <port/PortSound.h>

#include <atomic>
#include <cstdio>
#include <cstring>

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <audioclient.h>
#include <mmdeviceapi.h>
#include <process.h>

#pragma comment(lib, "ole32.lib")

// Plays the sound of the game on the PC (WASAPI).
//
// The game makes a frame when its clock says so. The device takes samples when its own
// clock says so, on a thread of its own. Between them is a ring with about 40 ms of
// sound. The two clocks are never exactly the same, so the thread plays a little
// faster or slower to keep the ring filled. The difference is too small to hear.
//
// Nothing here may call the game or its OS, or use operator new.

namespace {

const u32 CHANNELS = 2;
const u32 RING_SIZE = 0x4000; // About half a second
const u32 TARGET = AX_SAMPLE_RATE * 40 / 1000;
const u32 TOO_MUCH = TARGET * 3;
const u32 DEVICE_MS = 20;

bool sOpen;
s16 sRing[RING_SIZE][CHANNELS];
// These only grow. The game changes the first one, the thread the second one
std::atomic<u32> sWritten;
std::atomic<u32> sRead;

/******************************************************************************
 * WAV file
 ******************************************************************************/
std::FILE* spFile;
u32 sFileSize;

// A number in the header of a WAV file, with the low byte first
void Put32(u8* pDest, u32 value) {
    std::memcpy(pDest, &value, 4);
}

// Writes the header again with the size up to now
void WriteHeader() {
    u8 header[44] = {'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E',
                     'f', 'm', 't', ' ', 16, 0, 0, 0, 1, 0, CHANNELS, 0};
    const u32 frame = CHANNELS * sizeof(s16);
    Put32(header + 4, sFileSize + sizeof(header) - 8);
    Put32(header + 24, AX_SAMPLE_RATE);
    Put32(header + 28, AX_SAMPLE_RATE * frame);
    header[32] = frame;
    header[34] = 16;
    std::memcpy(header + 36, "data", 4);
    Put32(header + 40, sFileSize);

    std::fseek(spFile, 0, SEEK_SET);
    std::fwrite(header, 1, sizeof(header), spFile);
    std::fseek(spFile, 0, SEEK_END);
}

/******************************************************************************
 * From the ring to the device
 ******************************************************************************/
class Player {
public:
    Player()
        : mWaits(true), mGain(0.0f), mPart(0), mFill(static_cast<f32>(TARGET)) {
        std::memset(mLast, 0, sizeof(mLast));
    }

    // Takes num samples for Windows. The clock of the sound card is never
    // exactly that of the PC, so this plays up to 0.5% faster or slower to keep
    // the same reserve
    void Fill(s16* pOut, u32 num) {
        const u32 written = sWritten.load(std::memory_order_acquire);
        u32 read = sRead.load(std::memory_order_relaxed);
        u32 left = written - read;

        if (mWaits && left >= TARGET) {
            mWaits = false;
            mFill = static_cast<f32>(TARGET);
        }
        if (left > TOO_MUCH) {
            read += left - TARGET;
        }

        mFill += (static_cast<f32>(written - read) - mFill) * 0.01f;
        f32 change = (mFill - TARGET) / TARGET * 0.01f;
        change = change > 0.005f ? 0.005f : change < -0.005f ? -0.005f : change;
        const u32 step = static_cast<u32>(65536.0f * (1.0f + change));

        for (u32 i = 0; i < num; i++) {
            if (!mWaits) {
                mPart += step;
            }
            while (mPart >= 0x10000) {
                if (read == written) {
                    // Too late. Fades out, and starts again with a full ring
                    mWaits = true;
                    mPart = 0;
                    break;
                }
                for (u32 chan = 0; chan < CHANNELS; chan++) {
                    mLast[chan][0] = mLast[chan][1];
                    mLast[chan][1] = mLast[chan][2];
                    mLast[chan][2] = mLast[chan][3];
                    mLast[chan][3] = sRing[read % RING_SIZE][chan];
                }
                read++;
                mPart -= 0x10000;
            }

            const f32 gain = mWaits ? mGain - FADE : mGain + FADE;
            mGain = gain < 0.0f ? 0.0f : gain > 1.0f ? 1.0f : gain;
            for (u32 chan = 0; chan < CHANNELS; chan++) {
                const f32 value = GetBetween(mLast[chan]) * mGain;
                *pOut++ = static_cast<s16>(value < -32768.0f  ? -32768.0f
                                           : value > 32767.0f ? 32767.0f
                                                              : value);
            }
        }
        sRead.store(read, std::memory_order_release);
    }

private:
    // A curve through the second and the third sample
    f32 GetBetween(const f32* p) const {
        const f32 x = mPart / 65536.0f;
        return p[1] +
               0.5f * x *
                   (p[2] - p[0] +
                    x * (2.0f * p[0] - 5.0f * p[1] + 4.0f * p[2] - p[3] +
                         x * (3.0f * (p[1] - p[2]) + p[3] - p[0])));
    }

    static constexpr f32 FADE = 1.0f / 128;

    bool mWaits; // For a full ring
    f32 mGain;
    u32 mPart; // Of the way to the next sample, with 16 bits
    f32 mFill; // Average
    f32 mLast[CHANNELS][4];
};

Player sPlayer;

// Gives back an object of Windows
template <typename T> void Release(T*& rpObject) {
    if (rpObject != NULL) {
        rpObject->Release();
        rpObject = NULL;
    }
}

// One device while it plays. It ends when the device is gone or when the player
// chooses another one
class Device {
public:
    explicit Device(IMMDeviceEnumerator* pEnumerator)
        : mpEnumerator(pEnumerator),
          mpDevice(NULL),
          mpClient(NULL),
          mpRender(NULL),
          mpId(NULL),
          mEvent(CreateEventW(NULL, FALSE, FALSE, NULL)) {}

    ~Device() {
        if (mpClient != NULL) {
            mpClient->Stop();
        }
        Release(mpRender);
        Release(mpClient);
        Release(mpDevice);
        CoTaskMemFree(mpId);
        CloseHandle(mEvent);
    }

    // Returns when the device is gone, or when another one is the default
    void Play() {
        UINT32 size;
        if (!Open() || FAILED(mpClient->GetBufferSize(&size)) ||
            !Send(size) || FAILED(mpClient->Start())) {
            return;
        }

        DWORD checked = GetTickCount();
        while (WaitForSingleObject(mEvent, 1000) == WAIT_OBJECT_0 &&
               Send(size)) {
            if (GetTickCount() - checked >= 1000) {
                checked = GetTickCount();
                if (!IsDefault()) {
                    return;
                }
            }
        }
    }

private:
    // Opens the default device. Windows converts to the format of the device
    bool Open() {
        if (mEvent == NULL ||
            FAILED(mpEnumerator->GetDefaultAudioEndpoint(eRender, eConsole,
                                                         &mpDevice)) ||
            FAILED(mpDevice->GetId(&mpId)) ||
            FAILED(mpDevice->Activate(__uuidof(IAudioClient), CLSCTX_ALL, NULL,
                                      reinterpret_cast<void**>(&mpClient)))) {
            return false;
        }

        WAVEFORMATEX format = {};
        format.wFormatTag = WAVE_FORMAT_PCM;
        format.nChannels = CHANNELS;
        format.nSamplesPerSec = AX_SAMPLE_RATE;
        format.wBitsPerSample = 16;
        format.nBlockAlign = CHANNELS * sizeof(s16);
        format.nAvgBytesPerSec = AX_SAMPLE_RATE * format.nBlockAlign;

        // Windows converts to the format of the device
        const DWORD flags = AUDCLNT_STREAMFLAGS_EVENTCALLBACK |
                            AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM |
                            AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;
        return SUCCEEDED(mpClient->Initialize(AUDCLNT_SHAREMODE_SHARED, flags,
                                              DEVICE_MS * 10000, 0, &format,
                                              NULL)) &&
               SUCCEEDED(mpClient->SetEventHandle(mEvent)) &&
               SUCCEEDED(mpClient->GetService(
                   __uuidof(IAudioRenderClient),
                   reinterpret_cast<void**>(&mpRender)));
    }

    // Whether it is still the one that the player chose in Windows
    bool IsDefault() const {
        IMMDevice* pDevice = NULL;
        LPWSTR pId = NULL;
        bool same = false;
        if (SUCCEEDED(mpEnumerator->GetDefaultAudioEndpoint(eRender, eConsole,
                                                            &pDevice)) &&
            SUCCEEDED(pDevice->GetId(&pId))) {
            same = lstrcmpW(pId, mpId) == 0;
        }
        CoTaskMemFree(pId);
        Release(pDevice);
        return same;
    }

    // Fills the free part of the buffer. False if the device is gone
    bool Send(UINT32 size) {
        UINT32 waiting;
        if (FAILED(mpClient->GetCurrentPadding(&waiting))) {
            return false;
        }
        const UINT32 num = size - waiting;
        if (num == 0) {
            return true;
        }

        BYTE* pData;
        if (FAILED(mpRender->GetBuffer(num, &pData))) {
            return false;
        }
        sPlayer.Fill(reinterpret_cast<s16*>(pData), num);
        return SUCCEEDED(mpRender->ReleaseBuffer(num, 0));
    }

    IMMDeviceEnumerator* mpEnumerator;
    IMMDevice* mpDevice;
    IAudioClient* mpClient;
    IAudioRenderClient* mpRender;
    LPWSTR mpId;
    HANDLE mEvent;
};

// The thread of the sound. After a device is gone, it tries again until there
// is one
unsigned __stdcall Run(void*) {
    IMMDeviceEnumerator* pEnumerator = NULL;
    if (FAILED(CoInitializeEx(NULL, COINIT_MULTITHREADED)) ||
        FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), NULL, CLSCTX_ALL,
                                __uuidof(IMMDeviceEnumerator),
                                reinterpret_cast<void**>(&pEnumerator)))) {
        std::fprintf(stderr, "Windows has no sound\n");
        return 0;
    }

    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
    for (;;) {
        {
            Device device(pEnumerator);
            device.Play();
        }
        Sleep(200);
    }
}

} // namespace

void PortSoundOutputOpen(void) {
    if (sOpen) {
        return;
    }
    const uintptr_t thread = _beginthreadex(NULL, 0, Run, NULL, 0, NULL);
    if (thread == 0) {
        std::fprintf(stderr, "Cannot start the thread for the sound\n");
        return;
    }
    CloseHandle(reinterpret_cast<HANDLE>(thread));
    sOpen = true;
}

void PortSoundOutputRecord(const char* pPath) {
    spFile = std::fopen(pPath, "wb");
    if (spFile == NULL) {
        std::fprintf(stderr, "Cannot write %s\n", pPath);
        return;
    }
    WriteHeader();
}

void PortSoundOutputWrite(const s16* pSamples) {
    const u32 size = AX_SAMPLES_PER_FRAME * CHANNELS * sizeof(s16);

    if (spFile != NULL) {
        std::fwrite(pSamples, 1, size, spFile);
        sFileSize += size;
        // Nobody closes the file, so it has to be right all the time
        if (sFileSize / size % 100 == 0) {
            WriteHeader();
            std::fflush(spFile);
        }
    }

    if (sOpen) {
        const u32 written = sWritten.load(std::memory_order_relaxed);
        const u32 used = written - sRead.load(std::memory_order_acquire);
        if (used + AX_SAMPLES_PER_FRAME > RING_SIZE) {
            return; // No device takes it
        }
        for (u32 i = 0; i < AX_SAMPLES_PER_FRAME; i++) {
            std::memcpy(sRing[(written + i) % RING_SIZE],
                        pSamples + i * CHANNELS, CHANNELS * sizeof(s16));
        }
        sWritten.store(written + AX_SAMPLES_PER_FRAME,
                       std::memory_order_release);
    }
}
