#include <port/PortAurora.h>
#include <port/PortOptions.h>
#include <port/PortVideo.h>

#include <revolution/OS.h>
#include <revolution/WPAD.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

/**
 * Parameters of the program. The pictures go to the current folder as
 * picture-000.bmp and so on.
 */

extern "C" {

struct AuroraReadback {
    u64 key;
    void* pDest;
    u32 size;
    u8 found;
};

u64 AuroraReadbackCreateStream(void);
u8 AuroraReadbackCaptureColor(u64 stream, u64 key, u32* pWidth, u32* pHeight);
u8 AuroraReadbackGet(u64 stream, AuroraReadback* pReadback, u32 num);

} // extern "C"

namespace {

OSTime sInterval;
OSTime sNext;
u64 sStream;
u32 sWidth;
u32 sHeight;
u8* spDots; // Not NULL while a picture is on its way
int sNumber;

void Put32(u8* pDest, u32 value) {
    std::memcpy(pDest, &value, 4);
}

void Save() {
    char name[32];
    std::snprintf(name, sizeof(name), "picture-%03d.bmp", sNumber++);
    std::FILE* pFile = std::fopen(name, "wb");
    if (pFile == NULL) {
        std::fprintf(stderr, "Cannot write %s\n", name);
        return;
    }

    const u32 size = sWidth * sHeight * 4;
    u8 header[54] = {'B', 'M'};
    Put32(header + 2, sizeof(header) + size);
    Put32(header + 10, sizeof(header));
    Put32(header + 14, 40);
    Put32(header + 18, sWidth);
    Put32(header + 22, 0 - sHeight); // From top to bottom
    header[26] = 1;
    header[28] = 32;
    Put32(header + 34, size);

    for (u32 i = 0; i < size; i += 4) {
        const u8 red = spDots[i];
        spDots[i] = spDots[i + 2];
        spDots[i + 2] = red;
    }
    std::fwrite(header, 1, sizeof(header), pFile);
    std::fwrite(spDots, 1, size, pFile);
    std::fclose(pFile);
}

struct Step {
    OSTime time;
    u32 buttons;
    f32 x;
    f32 y;
};

const int STEP_MAX = 256;
Step sSteps[STEP_MAX];
int sStepNum;
int sStepNext;
OSTime sStart;

u32 GetButtons(const char* pLetters) {
    const char LETTERS[] = "AB12PMHUDLR";
    const u32 BUTTONS[] = {
        WPAD_BUTTON_A,    WPAD_BUTTON_B,     WPAD_BUTTON_1,    WPAD_BUTTON_2,
        WPAD_BUTTON_PLUS, WPAD_BUTTON_MINUS, WPAD_BUTTON_HOME, WPAD_BUTTON_UP,
        WPAD_BUTTON_DOWN, WPAD_BUTTON_LEFT,  WPAD_BUTTON_RIGHT};
    u32 buttons = 0;
    for (; *pLetters != '\0'; pLetters++) {
        const char* pFound = std::strchr(LETTERS, *pLetters);
        if (pFound != NULL) {
            buttons |= BUTTONS[pFound - LETTERS];
        }
    }
    return buttons;
}

void ReadSteps(const char* pPath) {
    std::FILE* pFile = std::fopen(pPath, "r");
    if (pFile == NULL) {
        std::fprintf(stderr, "Cannot read %s\n", pPath);
        return;
    }
    double time;
    char letters[16];
    Step step;
    while (sStepNum < STEP_MAX &&
           std::fscanf(pFile, "%lf %15s %f %f", &time, letters, &step.x,
                       &step.y) == 4) {
        step.time = static_cast<OSTime>(time * OS_TIME_SPEED);
        step.buttons = GetButtons(letters);
        sSteps[sStepNum++] = step;
    }
    std::fclose(pFile);
}

void Play() {
    if (sStepNum == 0) {
        return;
    }
    const OSTime now = OSGetTime();
    if (sStart == 0) {
        sStart = now;
        PortAuroraSetRemote(0, 0.0f, 0.0f);
    }
    while (sStepNext < sStepNum && now - sStart >= sSteps[sStepNext].time) {
        const Step& rStep = sSteps[sStepNext++];
        PortAuroraSetRemote(rStep.buttons, rStep.x, rStep.y);
    }
}

} // namespace

const char* PortOptionsRead(int argc, char** argv) {
    const char* pPath = NULL;
    for (int i = 1; i < argc; i++) {
        if (std::strcmp(argv[i], "--hidden") == 0) {
            gPortVideoHidden = TRUE;
        } else if (std::strcmp(argv[i], "--pictures") == 0 && i + 1 < argc) {
            sInterval = static_cast<OSTime>(std::atof(argv[++i]) * OS_TIME_SPEED);
        } else if (std::strcmp(argv[i], "--play") == 0 && i + 1 < argc) {
            ReadSteps(argv[++i]);
        } else if (pPath == NULL) {
            pPath = argv[i];
        }
    }
    return pPath;
}

void PortOptionsUpdate(void) {
    Play();
    if (sInterval <= 0) {
        return;
    }

    if (spDots != NULL) {
        AuroraReadback readback = {1, spDots, sWidth * sHeight * 4, FALSE};
        if (AuroraReadbackGet(sStream, &readback, 1) && readback.found) {
            Save();
            std::free(spDots);
            spDots = NULL;
        }
        return;
    }

    const OSTime now = OSGetTime();
    if (now < sNext) {
        return;
    }
    sNext = now + sInterval;

    if (sStream == 0) {
        sStream = AuroraReadbackCreateStream();
    }
    if (AuroraReadbackCaptureColor(sStream, 1, &sWidth, &sHeight)) {
        spDots = static_cast<u8*>(std::malloc(sWidth * sHeight * 4));
    }
}
