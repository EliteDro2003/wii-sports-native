#include <port/PortAddress.h>
#include <port/PortInterrupt.h>
#include <port/PortOptions.h>
#include <port/PortVideo.h>

#include <revolution/BASE.h>
#include <revolution/OS.h>
#include <revolution/SC.h>

#include <cstdio>
#include <cstdlib>

// Small parts of the Wii SDK: the memory of the console, settings, error reports,
// reset and power, and special registers of the processor.

extern "C" {
__declspec(dllimport) void* __stdcall GetCurrentProcess(void);
__declspec(dllimport) int __stdcall TerminateProcess(void* process,
                                                     unsigned int code);
}

namespace {

/******************************************************************************
 * Memory
 ******************************************************************************/
// The Wii has 24 MB of MEM1 and 64 MB of MEM2, and the program and the system take
// a part of them. The areas are larger here, because objects with pointers are
// larger on a 64-bit PC.
const size_t MEM1_SIZE = 48 * 1024 * 1024;
const size_t MEM2_SIZE = 128 * 1024 * 1024;

// One of the two memories of the Wii. The heaps of the game take it from both
// ends
struct Arena {
    size_t size;
    u8* pLo;
    u8* pHi;
};

Arena sMem1 = {MEM1_SIZE};
Arena sMem2 = {MEM2_SIZE};
bool sProgramRegistered;

// The game asks for its memory at the start, before it creates threads
Arena& GetArena(Arena& rArena) {
    if (rArena.pLo == NULL) {
        if (!sProgramRegistered) {
            sProgramRegistered = true;
            PortAddressRegisterProgram();
        }

        void* pMemory = std::calloc(1, rArena.size + 32);
        if (pMemory == NULL) {
            std::fprintf(stderr, "PortSystem: no memory for the game\n");
            std::abort();
        }

        rArena.pLo = static_cast<u8*>(ROUND_UP_PTR(pMemory, 32));
        rArena.pHi = rArena.pLo + rArena.size;
        PortAddressRegister(rArena.pLo, rArena.size);
    }
    return rArena;
}

/******************************************************************************
 * Errors, reset and power
 ******************************************************************************/
OSErrorHandler sErrorHandlers[OS_ERROR_MAX];
OSStateCallback spResetCallback;
OSStateCallback spPowerCallback;

void Exit();

u32 sMsr;

// The destructors of the game must not run: its threads still exist
void Exit() {
    PortVideoStop();
    std::fflush(NULL);

    // Not _Exit: the DLLs would clean up after each other in the wrong order,
    // and Direct3D's shader compiler stops the program there
    TerminateProcess(GetCurrentProcess(), 0);
}

// The game saves and shuts down in its callback. Runs as an interrupt
void RunPowerCallback(void*) {
    if (spPowerCallback != NULL) {
        spPowerCallback();
    } else {
        Exit();
    }
}

} // namespace

void PortSystemPowerButton(void) {
    PortInterruptPost(RunPowerCallback, NULL);
}

extern "C" {

// The free part of the memory. The first call makes it
void* OSGetMEM1ArenaLo(void) {
    return GetArena(sMem1).pLo;
}

void* OSGetMEM1ArenaHi(void) {
    return GetArena(sMem1).pHi;
}

void* OSGetMEM2ArenaLo(void) {
    return GetArena(sMem2).pLo;
}

void* OSGetMEM2ArenaHi(void) {
    return GetArena(sMem2).pHi;
}

void OSSetMEM1ArenaLo(void* lo) {
    GetArena(sMem1).pLo = static_cast<u8*>(lo);
}

void OSSetMEM1ArenaHi(void* hi) {
    GetArena(sMem1).pHi = static_cast<u8*>(hi);
}

void OSSetMEM2ArenaLo(void* lo) {
    GetArena(sMem2).pLo = static_cast<u8*>(lo);
}

void OSSetMEM2ArenaHi(void* hi) {
    GetArena(sMem2).pHi = static_cast<u8*>(hi);
}

/******************************************************************************
 * Values that the Wii has at a fixed address
 ******************************************************************************/
// Name of the disc, magic number, version, size of MEM1. The rest is not used.
OSBootInfo OS_BOOT_INFO = {
    {{'R', 'S', 'P', 'E'}, {'0', '1'}, 0, 1}, OS_BOOT_MAGIC_BOOTROM, 1, 0x01800000};

// The clock of Aurora has the same speed
u32 OS_BUS_CLOCK_SPEED = 243000000;

/******************************************************************************
 * Reports and errors
 ******************************************************************************/
// The Wii prints the version of a library to the debugger
void OSRegisterVersion(const char* /* ver */) {}

void OSVReport(const char* msg, va_list argv) {
    std::vfprintf(stderr, msg, argv);
}

void OSPanic(const char* file, int line, const char* msg, ...) {
    va_list argv;
    va_start(argv, msg);
    std::vfprintf(stderr, msg, argv);
    va_end(argv);

    std::fprintf(stderr, " in \"%s\" on line %d.\n", file, line);
    std::abort();
}

// The handlers are for errors of the Wii's processor, so nothing calls them. A
// crash of the PC goes to Windows.
u32 __OSFpscrEnableBits;

// Nothing calls these handlers. A crash goes to PortCrash.cpp
OSErrorHandler OSSetErrorHandler(u16 error, OSErrorHandler handler) {
    if (error >= OS_ERROR_MAX) {
        return NULL;
    }

    OSErrorHandler old = sErrorHandlers[error];
    sErrorHandlers[error] = handler;
    return old;
}

// The PC needs neither of these two. Windows saves the numbers of a thread, and
// protects the memory
void OSFillFPUContext(OSContext* /* ctx */) {}

void OSProtectRange(u32 /* chan */, void* /* pAddr */, u32 /* nBytes */,
                    u32 /* control */) {}

/******************************************************************************
 * Reset and power
 ******************************************************************************/
// The buttons of the console. Closing the window is the power button, see Handle in
// PortVideo.cpp. Nothing presses reset.
OSStateCallback OSSetResetCallback(OSStateCallback callback) {
    OSStateCallback old = spResetCallback;
    spResetCallback = callback;
    return old;
}

OSStateCallback OSSetPowerCallback(OSStateCallback callback) {
    OSStateCallback old = spPowerCallback;
    spPowerCallback = callback;
    return old;
}

// There is no Wii Menu, so both end the program
void OSShutdownSystem(void) {
    Exit();
}

// There is no Wii Menu, so the program ends
void OSReturnToMenu(void) {
    Exit();
}

/******************************************************************************
 * Settings of the console
 ******************************************************************************/
void SCInit(void) {}

// The settings of the console. All but the shape of the picture are fixed
u32 SCCheckStatus(void) {
    return SC_STATUS_OK;
}

u8 SCGetAspectRatio(void) {
    return gPortStandardAspect ? SC_ASPECT_STD : SC_ASPECT_WIDE;
}

// Only for European consoles
u8 SCGetEuRgb60Mode(void) {
    return SC_EURGB_60_HZ;
}

u8 SCGetLanguage(void) {
    return SC_LANG_EN;
}

u8 SCGetProgressiveMode(void) {
    return SC_PROGRESSIVE;
}

u8 SCGetSoundMode(void) {
    return SC_SND_STEREO;
}

/******************************************************************************
 * Processor
 ******************************************************************************/
void PPCHalt(void) {
    std::fprintf(stderr, "The game stopped itself.\n");
    std::abort();
}

// Holds only what the game writes. Interrupts are in PortThread.cpp.
u32 PPCMfmsr(void) {
    return sMsr;
}

// Only keeps the value
void PPCMtmsr(u32 val) {
    sMsr = val;
}

// Waits until the graphics chip sees all writes. The PC needs nothing here.
void PPCSync(void) {}

} // extern "C"
