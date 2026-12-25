#include <port/PortAurora.h>

#include <aurora/aurora.h>
#include <aurora/event.h>
#include <dolphin/gx.h>
#include <dolphin/gx/GXAurora.h>

#include "gx/fifo.hpp"

#include <SDL3/SDL_timer.h>

/**
 * This file is part of aurora.dll, see tools/aurora_build.py. The game cannot
 * use the C++ functions of Aurora, and the port does not need its headers.
 *
 * On the Wii, commands can arrive at any time. Aurora takes them only within a
 * frame. So one frame is always open here: PortAuroraPresent ends it and opens
 * the next one.
 */

namespace {

bool sStarted;
bool sFrame;

const char* const NAME = "Wii Sports Native";

PortAuroraResult HandleEvents() {
    PortAuroraResult result = PORT_AURORA_OK;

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

    aurora_initialize(0, nullptr, &config);
    OpenFrame();
}

void PortAuroraSetup(void) {
    // The Wii stretches 640 x 456 dots to the whole screen, 4:3 or 16:9
    AuroraSetViewportPolicy(AURORA_VIEWPORT_STRETCH);
    // Otherwise things are missing until their shader is ready
    AuroraSetDrawsBlocking(true);
}

void PortAuroraStop(void) {
    if (!sStarted) {
        return;
    }
    sStarted = false;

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

} // extern "C"
