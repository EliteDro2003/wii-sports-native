#include "PortRemote.hpp"

#include <port/PortAurora.h>

#include <aurora/aurora.h>
#include <aurora/event.h>
#include <aurora/time.hpp>
#include <aurora/wpad.hpp>
#include <dolphin/gx.h>
#include <dolphin/gx/GXAurora.h>

#include "gx/fifo.hpp"

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_timer.h>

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
void set_clock(uint64_t (*clock)()); // In a header that is not public
}

namespace {

bool sStarted;
bool sFrame;

const char* const NAME = "Wii Sports Native";

// The controller of a test. Aurora asks for it on a thread of its own
class TestRemote final : public aurora::wpad::ChannelProvider {
public:
    aurora::wpad::ChannelSample sample(uint32_t, uint64_t) override {
        const std::lock_guard lock(mMutex);
        return mSample;
    }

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
    static s16 Raw(float acc, float unit, float limit) {
        const float raw = acc * unit;
        return static_cast<s16>(raw < -limit ? -limit : raw > limit ? limit : raw);
    }

    std::mutex mMutex;
    aurora::wpad::ChannelSample mSample;
};

std::shared_ptr<TestRemote> sRemotes[4];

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

extern "C" {

void PortAuroraStart(int hidden) {
    if (sStarted) {
        return;
    }
    sStarted = true;

    AuroraConfig config = {};
    config.appName = NAME;
    config.vsync = true;
    config.windowPosX = -1;
    config.windowPosY = -1;
    config.windowWidth = 1280;
    config.windowHeight = 720;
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

void PortAuroraSetup(void) {
    // The Wii stretches 640 x 456 dots to the whole screen, 4:3 or 16:9
    AuroraSetViewportPolicy(AURORA_VIEWPORT_STRETCH);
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

PortAuroraResult PortAuroraPresent(void) {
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
