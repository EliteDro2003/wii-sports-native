#include <Pack/RPSystem.h>

#include <port/PortCrash.h>
#include <port/PortDisc.h>
#include <port/PortOptions.h>

#include <revolution/OS.h>

#include <cstdarg>
#include <cstdio>

// The start of the program. The game's own main has only the four calls of RPSysSystem. The port
// first sets up the messages for a crash, reads the options (see port/PortOptions.h), opens the disc
// image of the player, and shows the pages before the game.

// Does nothing in the original
void OSReport(const char* msg, ...) {
    std::va_list args;
    va_start(args, msg);
    std::vfprintf(stderr, msg, args);
    va_end(args);
}

#if defined(__MWERKS__)
void main(int /* argc */, char** /* argv */) {
#else
int main(int argc, char** argv) {
    PortCrashInitialize();
    PortDiscOpen(PortOptionsRead(argc, argv));
    PortOptionsBeforeGame();
#endif
    RPSysSystem::initialize();
    RPSysSystem::create();
    RP_GET_INSTANCE(RPSysSystem)->setup();
    RP_GET_INSTANCE(RPSysSystem)->mainLoop();
}
