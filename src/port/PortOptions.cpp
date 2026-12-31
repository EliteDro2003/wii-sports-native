#include <port/PortAurora.h>
#include <port/PortDevice.h>
#include <port/PortInterrupt.h>
#include <port/PortOptions.h>
#include <port/PortSettings.h>
#include <port/PortSound.h>
#include <port/PortVideo.h>

#include <revolution/OS.h>
#include <revolution/WPAD.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

/**
 * Parameters of the program. The pictures go to the current folder as
 * picture-000.bmp and so on.
 */

extern "C" {

// The same as in Aurora. It asks for the dots of a picture, which come a few
// pictures later
struct AuroraReadback {
    u64 key;
    void* pDest;
    u32 size;
    u8 found;
};

u64 AuroraReadbackCreateStream(void);
u8 AuroraReadbackCaptureColor(u64 stream, u64 key, u32* pWidth, u32* pHeight);
void VISetFrameBufferScale(f32 scale);
u8 AuroraReadbackGet(u64 stream, AuroraReadback* pReadback, u32 num);

} // extern "C"

bool gPortDebugMenu;
bool gPortStandardAspect;

namespace {

bool sRemoteWindow;
bool sNotices;
bool sBarBelow;

f32 sScale;
OSTime sInterval;
OSTime sNext;
u64 sStream;
u32 sWidth;
u32 sHeight;
u8* spDots; // Not NULL while a picture is on its way
int sNumber;

// A number in the header of a BMP file, with the low byte first
void Put32(u8* pDest, u32 value) {
    std::memcpy(pDest, &value, 4);
}

// Writes picture-000.bmp and so on into the current folder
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

// One line of the file for --play
struct Step {
    OSTime time;
    u32 buttons;
    f32 x;
    f32 y;
    f32 acc[6];   // What the sensors of the remote and the Nunchuk feel, in G
    bool nunchuk; // Whether there is one
};

const int STEP_MAX = 65536;
Step sSteps[STEP_MAX];
int sStepNum;
int sStepNext;
int sRemoteNum = 1; // Wii Remotes that do the steps
OSTime sStart;

// Turns the letters of a line into buttons. Other letters do nothing
u32 GetButtons(const char* pLetters) {
    const char LETTERS[] = "AB12PMHUDLRCZ";
    const u32 BUTTONS[] = {
        WPAD_BUTTON_A,    WPAD_BUTTON_B,     WPAD_BUTTON_1,    WPAD_BUTTON_2,
        WPAD_BUTTON_PLUS, WPAD_BUTTON_MINUS, WPAD_BUTTON_HOME, WPAD_BUTTON_UP,
        WPAD_BUTTON_DOWN, WPAD_BUTTON_LEFT,  WPAD_BUTTON_RIGHT,
        WPAD_BUTTON_FS_C, WPAD_BUTTON_FS_Z};
    u32 buttons = 0;
    for (; *pLetters != '\0'; pLetters++) {
        const char* pFound = std::strchr(LETTERS, *pLetters);
        if (pFound != NULL) {
            buttons |= BUTTONS[pFound - LETTERS];
        }
    }
    return buttons;
}

// Reads the file for --play. The header describes its lines
void ReadSteps(const char* pPath) {
    std::FILE* pFile = std::fopen(pPath, "r");
    if (pFile == NULL) {
        std::fprintf(stderr, "Cannot read %s\n", pPath);
        return;
    }
    char line[128];
    while (std::fgets(line, sizeof(line), pFile) != NULL) {
        double time;
        char letters[16];
        Step step;
        const int num = std::sscanf(line, "%lf %15s %f %f %f %f %f %f %f %f",
                                    &time, letters, &step.x, &step.y,
                                    &step.acc[0], &step.acc[1], &step.acc[2],
                                    &step.acc[3], &step.acc[4], &step.acc[5]);
        if (num <= 0) {
            continue; // Empty
        }
        if ((num != 4 && num != 7 && num != 10) || sStepNum == STEP_MAX) {
            std::fprintf(stderr, "Cannot use the steps from here: %s\n", line);
            break;
        }
        if (num == 4) {
            step.acc[0] = 0.0f;
            step.acc[1] = -1.0f; // Lies flat
            step.acc[2] = 0.0f;
        }
        step.nunchuk = num == 10;
        if (!step.nunchuk) {
            step.acc[3] = 0.0f;
            step.acc[4] = -1.0f;
            step.acc[5] = 0.0f;
        }
        step.time = static_cast<OSTime>(time * OS_TIME_SPEED);
        step.buttons = GetButtons(letters);
        sSteps[sStepNum++] = step;
    }
    std::fclose(pFile);
}

// Sets the remotes to the step of this moment. The buttons change at once, and
// the movement goes evenly to the next step
void Play() {
    if (sStepNum == 0) {
        return;
    }
    const OSTime now = OSGetTime();
    if (sStart == 0) {
        sStart = now;
    }
    while (sStepNext < sStepNum && now - sStart >= sSteps[sStepNext].time) {
        sStepNext++;
    }
    static const Step FIRST = {
        0, 0, 0.0f, 0.0f, {0.0f, -1.0f, 0.0f, 0.0f, -1.0f, 0.0f}, false};
    const Step& rStep = sStepNext == 0 ? FIRST : sSteps[sStepNext - 1];
    f32 acc[6];
    for (int i = 0; i < 6; i++) {
        acc[i] = rStep.acc[i];
    }
    if (sStepNext < sStepNum) {
        const Step& rNext = sSteps[sStepNext];
        const f32 part = static_cast<f32>(now - sStart - rStep.time) /
                         static_cast<f32>(rNext.time - rStep.time);
        for (int i = 0; i < 6; i++) {
            acc[i] += (rNext.acc[i] - acc[i]) * part;
        }
    }
    for (int i = 0; i < sRemoteNum; i++) {
        PortAuroraSetRemote(i, rStep.buttons, rStep.x, rStep.y, acc,
                            rStep.nunchuk ? acc + 3 : NULL);
    }
}

// The settings of the player, from wii-sports-config.exe
void ReadSettings(bool game, bool hasDisc, bool remotes) {
    PortSettings settings;
    PortSettingsLoad(settings);
    // The first start. Tests do not wait for anybody
    if (game && !gPortVideoHidden && gPortSpeed == 1 && sStepNum == 0) {
        if (!settings.found) {
            if (!PortSettingsShow(hasDisc)) {
                std::_Exit(0);
            }
            PortSettingsLoad(settings);
            // "Launch" goes on to the remotes, as it does later
            sRemoteWindow = remotes;
        }
        PortSettingsTerminal(settings.terminal);
    }
    gPortStandardAspect = settings.aspect == PORT_ASPECT_STD;
    // A test without the file gets the picture of the Wii
    if (gPortVideoHidden && !settings.found) {
        return;
    }
    const f32 ASPECTS[PORT_ASPECT_MAX] = {16.0f / 9.0f, 4.0f / 3.0f, 0.0f};
    PortAuroraSetScreen(settings.screenX, settings.screenY);
    PortAuroraSetWindow(settings.window, settings.width, settings.height,
                        ASPECTS[settings.aspect], settings.smooth);
}

} // namespace

const char* PortOptionsRead(int argc, char** argv) {
    const char* pPath = NULL;
    bool remotes = true;
    bool test = false;
    bool speaker = false;
    bool pair = false;
    for (int i = 1; i < argc; i++) {
        if (std::strcmp(argv[i], "--hidden") == 0) {
            gPortVideoHidden = TRUE;
        } else if (std::strcmp(argv[i], "--pictures") == 0 && i + 1 < argc) {
            sInterval = static_cast<OSTime>(std::atof(argv[++i]) * OS_TIME_SPEED);
        } else if (std::strcmp(argv[i], "--speed") == 0 && i + 1 < argc) {
            const int speed = std::atoi(argv[++i]);
            gPortSpeed = speed < 1 ? 1 : speed > 16 ? 16 : speed;
            PortAuroraSetSpeed(gPortSpeed);
        } else if (std::strcmp(argv[i], "--shaders") == 0) {
            PortAuroraShowShaders();
        } else if (std::strcmp(argv[i], "--debug-menu") == 0) {
            gPortDebugMenu = true;
        } else if (std::strcmp(argv[i], "--no-remote") == 0) {
            remotes = false;
        } else if (std::strcmp(argv[i], "--bar-below") == 0) {
            sBarBelow = true;
        } else if (std::strcmp(argv[i], "--remotes") == 0) {
            sRemoteWindow = true;
        } else if (std::strcmp(argv[i], "--notices") == 0) {
            sNotices = true;
        } else if (std::strcmp(argv[i], "--pair-remote") == 0) {
            pair = true;
        } else if (std::strcmp(argv[i], "--test-remote") == 0) {
            test = true;
        } else if (std::strcmp(argv[i], "--test-speaker") == 0) {
            test = true;
            speaker = true;
        } else if (std::strcmp(argv[i], "--pair-helper") == 0) {
            PortAuroraPairHelper();
            std::_Exit(0);
        } else if (std::strcmp(argv[i], "--wait-remotes") == 0 &&
                   i + 2 < argc) {
            std::_Exit(PortAuroraWaitRemotes(argv[i + 1],
                                             std::strtoul(argv[i + 2], NULL, 10))
                           ? 0
                           : 1);
        } else if (std::strcmp(argv[i], "--remote-miis") == 0 && i + 1 < argc) {
            PortDeviceSetMiis(argv[++i]);
        } else if (std::strcmp(argv[i], "--scale") == 0 && i + 1 < argc) {
            sScale = static_cast<f32>(std::atof(argv[++i]));
        } else if (std::strcmp(argv[i], "--play") == 0 && i + 1 < argc) {
            ReadSteps(argv[++i]);
        } else if (std::strcmp(argv[i], "--play-remotes") == 0 && i + 1 < argc) {
            sRemoteNum = std::min(std::max(std::atoi(argv[++i]), 1), 4);
        } else if (std::strcmp(argv[i], "--sound") == 0 && i + 1 < argc) {
            PortSoundOutputRecord(argv[++i]);
        } else if (pPath == NULL) {
            pPath = argv[i];
        }
    }

    ReadSettings(!test && !(pair && pPath == NULL), pPath != NULL, remotes);

    if (pair && !PortAuroraPairRemote(60)) {
        std::_Exit(1);
    }
    if (speaker) {
        std::_Exit(PortAuroraTestSpeaker() ? 0 : 1);
    }
    if (test || (pair && pPath == NULL)) {
        std::_Exit(PortAuroraTestRemote(60, sBarBelow) ? 0 : 1);
    }
    // The steps of a test take the place of a remote, and a remote cannot be faster
    if (remotes && !gPortVideoHidden && gPortSpeed == 1 && sStepNum == 0) {
        PortAuroraOpenRemotes(sBarBelow);
    }

    // Tests do not disturb the user, and a fast clock makes more than one can hear
    if (!gPortVideoHidden && gPortSpeed == 1) {
        PortSoundOutputOpen();
    }
    return pPath;
}

void PortOptionsBeforeGame() {
    // Nobody can press A in a test
    const bool test = gPortVideoHidden || gPortSpeed != 1 || sStepNum != 0;
    if ((sRemoteWindow || sNotices || !test) &&
        !PortAuroraRemoteWindow(gPortVideoHidden, sBarBelow, sRemoteWindow)) {
        std::fflush(NULL);
        std::_Exit(0);
    }
}

void PortOptionsUpdate(void) {
    if (sScale > 0.0f) {
        // Aurora forgets it when it starts, so not earlier than here
        VISetFrameBufferScale(sScale);
        sScale = 0.0f;
    }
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
