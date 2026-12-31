#include "PortRemote.hpp"
#include "PortWindow.hpp"

#include <port/PortAurora.h>

#include <aurora/aurora.h>
#include <aurora/event.h>
#include <aurora/gfx.h>
#include <aurora/time.hpp>
#include <aurora/wpad.hpp>
#include <dolphin/gx.h>
#include <dolphin/gx/GXAurora.h>

#include "gfx/efb.hpp"
#include "gfx/pipeline_cache.hpp"
#include "gx/fifo.hpp"
#include "window.hpp"

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_timer.h>
#include <SDL3/SDL_video.h>

#include <algorithm>
#include <cstdio>
#include <mutex>
#include <string>

/**
 * This file is part of aurora.dll, see tools/aurora_build.py. The game cannot
 * use the C++ functions of Aurora, and the port does not need its headers.
 *
 * On the Wii, commands can arrive at any time. Aurora takes them only within a
 * frame. So one frame is always open here: PortAuroraPresent ends it and opens
 * the next one.
 */

namespace aurora::wpad::detail {
// Lets the remotes use another clock, for --speed
void set_clock(uint64_t (*clock)()); // In a header that is not public
}

namespace {

bool sStarted;
bool sFrame;

// From the settings of the player, before the window opens
struct WindowSettings {
    int type = PORT_AURORA_NORMAL;
    int width = 1280;
    int height = 720;
    float aspect = 0.0f;
    bool fixed = false; // Whether the size is for the picture, not for the window
    bool smooth = false;
};

WindowSettings sWindow;
SDL_Point sScreen;
SDL_Window* spWindow; // Until Aurora has it
bool sHidden;
bool sShowShaders;
unsigned int sFirstGroups;

// 0 if there is no such screen
SDL_DisplayID FindScreen() {
    int num = 0;
    SDL_DisplayID* pDisplays = SDL_GetDisplays(&num);
    SDL_DisplayID found = 0;
    for (int i = 0; i < num && found == 0; i++) {
        SDL_Rect rect;
        if (SDL_GetDisplayBounds(pDisplays[i], &rect) && rect.x == sScreen.x && rect.y == sScreen.y) {
            found = pDisplays[i];
        }
    }
    SDL_free(pDisplays);
    return found;
}

// The frame of the window also needs room on the screen
void FitWindow(SDL_Window* pWindow, SDL_DisplayID screen) {
    SDL_Rect room;
    int top = 0, left = 0, bottom = 0, right = 0;
    if (!SDL_GetDisplayUsableBounds(screen, &room)) {
        return;
    }
    SDL_GetWindowBordersSize(pWindow, &top, &left, &bottom, &right);
    const float maxWidth = static_cast<float>(room.w - left - right);
    const float maxHeight = static_cast<float>(room.h - top - bottom);
    const float scale = std::min({1.0f, maxWidth / sWindow.width, maxHeight / sWindow.height});
    const int width = static_cast<int>(sWindow.width * scale);
    const int height = static_cast<int>(sWindow.height * scale);
    if (scale < 1.0f) {
        SDL_SetWindowSize(pWindow, width, height);
    }
    SDL_SetWindowPosition(pWindow, room.x + left + (static_cast<int>(maxWidth) - width) / 2,
                          room.y + top + (static_cast<int>(maxHeight) - height) / 2);
    SDL_SyncWindow(pWindow);
}

const char* const NAME = "Wii Sports Native";

// The controller of a test. Aurora asks for it on a thread of its own
class TestRemote final : public aurora::wpad::ChannelProvider {
public:
    aurora::wpad::ChannelSample sample(uint32_t, uint64_t) override {
        const std::lock_guard lock(mMutex);
        return mSample;
    }

    // acc and nunchuk are in G and in the axes of KPAD
    void Set(unsigned int buttons, float x, float y, const float acc[3], const float nunchuk[3]) {
        const std::lock_guard lock(mMutex);
        mSample.core.err = WPAD_ERR_NONE;
        mSample.core.dev = nunchuk != nullptr ? WPAD_DEV_FREESTYLE : WPAD_DEV_CORE;
        mSample.core.button = static_cast<u16>(buttons);
        // The sensor has other axes than KPAD. It ends at about 3.4 G
        mSample.core.accX = Raw(-acc[0], 106.0f, 360.0f);
        mSample.core.accY = Raw(acc[2], 106.0f, 360.0f);
        mSample.core.accZ = Raw(-acc[1], 106.0f, 360.0f);
        if (nunchuk != nullptr) { // Ends at about 2.1 G
            mSample.fs.fsAccX = Raw(-nunchuk[0], 204.0f, 428.0f);
            mSample.fs.fsAccY = Raw(nunchuk[2], 204.0f, 428.0f);
            mSample.fs.fsAccZ = Raw(-nunchuk[1], 204.0f, 428.0f);
        }
        const bool valid = x >= -1.0f && x <= 1.0f && y >= -1.0f && y <= 1.0f;
        mSample.pointer = {x, y, valid};
        mSample.synthesizedPointer = true;
        mSample.precisePointer = true;
    }

private:
    // From G to the numbers of the sensor
    static s16 Raw(float acc, float unit, float limit) {
        const float raw = acc * unit;
        return static_cast<s16>(raw < -limit ? -limit : raw > limit ? limit : raw);
    }

    std::mutex mMutex;
    aurora::wpad::ChannelSample mSample;
};

std::shared_ptr<TestRemote> sRemotes[4];

// Everything that Windows and SDL have for the window
PortAuroraResult HandleEvents() {
    PortAuroraResult result = PORT_AURORA_OK;
    PortRemoteUpdate();

    const AuroraEvent* pEvent = aurora_update();
    while (pEvent != nullptr && pEvent->type != AURORA_NONE) {
        if (pEvent->type == AURORA_EXIT) {
            result = PORT_AURORA_CLOSE;
        }
        pEvent++;
    }
    return result;
}

// Aurora can only draw while a frame is open. Waits until it gives one
PortAuroraResult OpenFrame() {
    PortAuroraResult result = PORT_AURORA_OK;

    while (true) {
        // A minimized window waits in here for the next event
        if (HandleEvents() != PORT_AURORA_OK) {
            result = PORT_AURORA_CLOSE;
        }

        sFrame = aurora_begin_frame();
        if (sFrame) {
            return result;
        }
        if (result != PORT_AURORA_OK) {
            return PORT_AURORA_CLOSE_NOW;
        }
        SDL_Delay(5);
    }
}

} // namespace

// Opens the window hidden, the first time. The caller shows it
SDL_Window* PortWindowOpen() {
    if (spWindow != nullptr) {
        return spWindow;
    }
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
        std::fprintf(stderr, "No window: %s\n", SDL_GetError());
        return nullptr;
    }
    // Opens on the right screen from the start. Moving a large window later failed once
    SDL_DisplayID screen = FindScreen();
    if (screen == 0) {
        screen = SDL_GetPrimaryDisplay();
    }
    // In full screen, this is the window that Windows shows when the player leaves it
    const bool full = sWindow.type == PORT_AURORA_FULLSCREEN;
    const int center = static_cast<int>(SDL_WINDOWPOS_CENTERED_DISPLAY(screen));
    const SDL_PropertiesID settings = SDL_CreateProperties();
    SDL_SetStringProperty(settings, SDL_PROP_WINDOW_CREATE_TITLE_STRING, NAME);
    SDL_SetNumberProperty(settings, SDL_PROP_WINDOW_CREATE_X_NUMBER, center);
    SDL_SetNumberProperty(settings, SDL_PROP_WINDOW_CREATE_Y_NUMBER, center);
    SDL_SetNumberProperty(settings, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, full ? 1280 : sWindow.width);
    SDL_SetNumberProperty(settings, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, full ? 720 : sWindow.height);
    // Like Aurora's own
    SDL_SetNumberProperty(settings, SDL_PROP_WINDOW_CREATE_FLAGS_NUMBER,
                          SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_HIDDEN | SDL_WINDOW_RESIZABLE);
    SDL_SetBooleanProperty(settings, SDL_PROP_WINDOW_CREATE_EXTERNAL_GRAPHICS_CONTEXT_BOOLEAN, true);
    spWindow = SDL_CreateWindowWithProperties(settings);
    SDL_DestroyProperties(settings);
    if (spWindow == nullptr) {
        std::fprintf(stderr, "No window: %s\n", SDL_GetError());
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
        return nullptr;
    }

    SDL_SetWindowMinimumSize(spWindow, 640, 480);
    if (sWindow.type == PORT_AURORA_BORDERLESS) {
        SDL_SetWindowBordered(spWindow, false);
        SDL_SetWindowResizable(spWindow, false);
        SDL_SetWindowSize(spWindow, sWindow.width, sWindow.height);
        SDL_SetWindowPosition(spWindow, center, center);
        SDL_SyncWindow(spWindow);
    } else if (full) {
        SDL_SetWindowFullscreen(spWindow, true);
        SDL_SyncWindow(spWindow);
    } else {
        FitWindow(spWindow, screen);
    }
    return spWindow;
}

void PortWindowClose() {
    if (spWindow != nullptr) {
        SDL_DestroyWindow(spWindow);
        spWindow = nullptr;
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
    }
}

extern "C" {

void PortAuroraSetWindow(int type, int width, int height, float aspect, int smooth) {
    sWindow = {type, width, height, aspect, true, smooth != 0};
}

void PortAuroraSetScreen(int x, int y) {
    sScreen = {x, y};
}

// Starts Aurora with the window of the pages before the game, if there is one
void PortAuroraStart(int hidden) {
    if (sStarted) {
        return;
    }
    sStarted = true;
    sHidden = hidden != 0;

    AuroraConfig config = {};
    config.appName = NAME;
    config.vsync = true;
    config.msaa = sWindow.smooth ? 4 : 1; // The graphics card can do no other number
    config.windowPosX = -1;
    config.windowPosY = -1;
    // Only for a window of Aurora's own, if its first way to draw does not work
    config.windowWidth = sWindow.width;
    config.windowHeight = sWindow.height;
    if (!hidden) {
        aurora::window::adopt_window(PortWindowOpen());
        spWindow = nullptr;
    }
    config.logLevel = LOG_WARNING;
    // GXCopyDisp decides what the screen shows, and it can clear the picture
    config.emulateXfb = true;
    config.pauseOnFocusLost = false;
    if (hidden) {
        config.surface.type = AURORA_SURFACE_HEADLESS;
        config.allowCpuAdapter = true;
    }

    // Shaders that are ready from the start do not stop the game later. Next to the
    // program, like the save data
    const char* pBase = SDL_GetBasePath();
    const std::string cache = std::string(pBase != nullptr ? pBase : "") + "cache";
    if (SDL_CreateDirectory(cache.c_str())) {
        config.cachePath = cache.c_str();
    }

    // Real Wii Remotes belong to PortRemote.cpp. SDL must not take one as a gamepad
    SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_WII, "0");
    SDL_SetHint(SDL_HINT_GAMECONTROLLER_IGNORE_DEVICES, "0x057e/0x0306,0x057e/0x0330");

    aurora_initialize(0, nullptr, &config);
    OpenFrame();
}

// Settings that GXInit would set back, so this comes after it
void PortAuroraSetup(void) {
    // The Wii stretches 640 x 456 dots to the whole screen, 4:3 or 16:9
    AuroraSetViewportPolicy(AURORA_VIEWPORT_STRETCH);
    if (sWindow.fixed) {
        const bool size = sHidden || sWindow.type == PORT_AURORA_FULLSCREEN;
        if (aurora::gfx::efb::set_content(sWindow.aspect, size ? sWindow.width : 0, size ? sWindow.height : 0)) {
            aurora::window::notify_frame_buffer_change();
        }
    }
    // Otherwise things are missing until their shader is ready
    AuroraSetDrawsBlocking(true);
}

void PortAuroraCopySmall(int on) {
    AuroraSetCopyUnscaled(on != 0);
}

void PortAuroraStop(void) {
    if (!sStarted) {
        return;
    }
    sStarted = false;
    PortRemoteEnd();

    if (sFrame) {
        aurora_end_frame();
        sFrame = false;
    }
    aurora_shutdown();
}

void PortAuroraShadersUsedBy(unsigned int group) {
    aurora::gfx::set_pipeline_group(group);
}

void PortAuroraShadersFirst(unsigned int groups) {
    // The menu says it again for every picture until it is gone
    if (groups == sFirstGroups) {
        return;
    }
    sFirstGroups = groups;
    aurora::gfx::prioritize_pipelines(groups);
    if (sShowShaders) {
        std::fprintf(stderr, "[shaders] %.2f s: 0x%x comes first, %zu are waiting\n",
                     static_cast<double>(SDL_GetTicksNS()) / 1e9, groups,
                     aurora::gfx::count_waiting_pipelines(groups));
    }
}

void PortAuroraShowShaders(void) {
    sShowShaders = true;
}

// Ends the frame, which shows it, and opens the next one
PortAuroraResult PortAuroraPresent(void) {
    if (sShowShaders) {
        static Uint64 sLast, sNext;
        static size_t sWaiting = SIZE_MAX;
        static uint32_t sMade;
        const Uint64 now = SDL_GetTicksNS();
        const uint32_t made = aurora_get_stats()->createdPipelines;
        const double seconds = static_cast<double>(now) / 1e9;
        if (sLast != 0 && now - sLast > 50'000'000) {
            std::fprintf(stderr, "[shaders] %.2f s: a picture took %d ms, %u new shaders\n", seconds,
                         static_cast<int>((now - sLast) / 1'000'000), made - sMade);
        }
        sLast = now;
        sMade = made;
        if (now >= sNext) {
            sNext = now + 1'000'000'000;
            const size_t waiting = aurora_get_stats()->queuedPipelines;
            if (waiting != sWaiting) {
                std::fprintf(stderr, "[shaders] %.2f s: %u made, %zu left, %zu of 0x%x\n", seconds, made, waiting,
                             aurora::gfx::count_waiting_pipelines(sFirstGroups), sFirstGroups);
            }
            sWaiting = waiting;
        }
    }
    if (sFrame) {
        aurora_end_frame();
        sFrame = false;
    }
    return OpenFrame();
}

PortAuroraResult PortAuroraUpdate(void) {
    return HandleEvents();
}

void PortAuroraClearBlack(void) {
    const GXColor black = {0, 0, 0, 255};
    GXClear(GX_TRUE, GX_TRUE, GX_FALSE, black, 0);
}

void PortAuroraWrite(const void* data, unsigned int size) {
    aurora::gx::fifo::write_data(data, size);
}

void PortAuroraPublish(void) {
    aurora::gx::fifo::publish();
}

void PortAuroraSetRemote(int channel, unsigned int buttons, float x, float y,
                         const float acc[3], const float nunchuk[3]) {
    std::shared_ptr<TestRemote>& rRemote = sRemotes[channel];
    const bool first = rRemote == nullptr;
    if (first) {
        rRemote = std::make_shared<TestRemote>();
    }
    rRemote->Set(buttons, x, y, acc, nunchuk);
    if (first) {
        aurora::wpad::set_channel_provider(channel, rRemote);
    }
}

void PortAuroraSetSpeed(int speed) {
    aurora::time::set_scale(static_cast<float>(speed));
    // The remotes use the clock of the PC otherwise
    aurora::wpad::detail::set_clock([]() -> uint64_t {
        return aurora::time::game_clock::now().time_since_epoch().count();
    });
}

} // extern "C"
