#include <port/PortDisc.h>
#include <port/PortInterrupt.h>
#include <port/PortPath.h>
#include <port/PortSettings.h>

#include <revolution/DVD.h>
#include <revolution/OS.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

// The disc image of the player. Aurora reads it. Its callbacks come from another
// thread, so they go through PortInterruptPost.

extern "C" {
// Functions of Aurora, see tools/aurora_build.py
bool aurora_dvd_open(const char* disc_path);
const u8* DVDGetDOLLocation(s32* out_size);
BOOL AuroraDVDReadAsyncPrio(DVDFileInfo* info, void* dst, s32 size, s32 offset,
                            DVDAsyncCallback callback, s32 prio);
s32 AuroraDVDCancel(DVDCommandBlock* block);
BOOL AuroraDVDClose(DVDFileInfo* info);
}

namespace {

/******************************************************************************
 * Reads that have not called back yet
 ******************************************************************************/
struct Request {
    DVDFileInfo* pInfo; // NULL: not used
    DVDAsyncCallback callback;
    s32 result;
    u32 number;
};

const int REQUEST_MAX = 64;
Request sRequests[REQUEST_MAX];
u32 sNextNumber;
SRWLOCK sLock = SRWLOCK_INIT;

// Runs the callback of a read that is done. This is an interrupt, so it runs on
// a thread of the game
void Finish(void* pArg) {
    const u32 number = static_cast<u32>(reinterpret_cast<uintptr_t>(pArg));

    Request request = {};
    AcquireSRWLockExclusive(&sLock);
    for (Request& rRequest : sRequests) {
        if (rRequest.pInfo != NULL && rRequest.number == number) {
            request = rRequest;
            rRequest.pInfo = NULL;
            break;
        }
    }
    ReleaseSRWLockExclusive(&sLock);

    // A cancelled read is not there any more
    if (request.callback != NULL) {
        request.callback(request.result, request.pInfo);
    }
}

// On a thread of Aurora
void OnRead(s32 result, DVDFileInfo* pInfo) {
    u32 number = 0;
    AcquireSRWLockExclusive(&sLock);
    for (Request& rRequest : sRequests) {
        if (rRequest.pInfo == pInfo) {
            rRequest.result = result;
            number = rRequest.number;
            break;
        }
    }
    ReleaseSRWLockExclusive(&sLock);

    if (number != 0) {
        PortInterruptPost(Finish,
                          reinterpret_cast<void*>(uintptr_t(number)));
    }
}

// Drops all reads of a file. Their callbacks do not come any more
void Forget(const void* pInfo) {
    AcquireSRWLockExclusive(&sLock);
    for (Request& rRequest : sRequests) {
        if (rRequest.pInfo == pInfo) {
            rRequest.pInfo = NULL;
        }
    }
    ReleaseSRWLockExclusive(&sLock);
}

/******************************************************************************
 * A thread that waits for its read
 ******************************************************************************/
struct Wait {
    DVDFileInfo* pInfo;
    s32 result;
    bool done;
    Wait* pNext;
};

Wait* spWaits;
OSThreadQueue sWaitQueue;

// Wakes the thread that waits in DVDReadPrio
void OnWaitDone(s32 result, DVDFileInfo* pInfo) {
    for (Wait* pWait = spWaits; pWait != NULL; pWait = pWait->pNext) {
        if (pWait->pInfo == pInfo) {
            pWait->result = result;
            pWait->done = true;
        }
    }
    OSWakeupThread(&sWaitQueue);
}

/******************************************************************************
 * The program of the disc
 ******************************************************************************/
const u8* spProgram;
u32 sProgramSize;

// Reads a number of the program on the disc (main.dol)
u32 GetWord(u32 offset) {
    const u8* p = spProgram + offset;
    return p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3];
}

[[noreturn]] void Stop(const char* pMessage) {
    std::fprintf(stderr, "%s\n", pMessage);
    std::fflush(NULL);
    MessageBoxA(NULL, pMessage, "Wii Sports Native", MB_OK | MB_ICONERROR);
    std::_Exit(1);
}

// Aurora takes the path as UTF-8
bool Open(const wchar_t* pPath) {
    char path[PORT_PATH_MAX * 3];
    return WideCharToMultiByte(CP_UTF8, 0, pPath, -1, path, sizeof(path), NULL,
                               NULL) > 0 &&
           aurora_dvd_open(path);
}

} // namespace

// Without a path: game.iso next to the program, then the one from settings.ini
void PortDiscOpen(const char* pPath) {
    wchar_t path[PORT_PATH_MAX];
    bool open = false;
    bool chosen = false;
    if (pPath != NULL) {
        open = MultiByteToWideChar(CP_ACP, 0, pPath, -1, path,
                                   PORT_PATH_MAX) > 0 &&
               Open(path);
    } else {
        PortSettingsFindDisc();
        open = PortPathNextToProgram(path, L"game.iso") && Open(path);
        if (!open && PortSettingsGetDisc(path)) {
            chosen = true;
            open = Open(path);
        }
    }
    const DVDDiskID* pID = open ? DVDGetCurrentDiskID() : NULL;
    const bool right = open && std::memcmp(pID->game, "RSPE", 4) == 0 &&
                       std::memcmp(pID->company, "01", 2) == 0 &&
                       pID->version == 1;
    if (chosen && !right) {
        // So that the player can choose again
        PortSettingsSetDisc(L"");
    }
    if (!open) {
        Stop("The disc image cannot be read. Choose it with \"Launch\" in "
             "wii-sports-config.exe, give its path as a parameter, or put it "
             "next to the program as game.iso.");
    }
    if (!right) {
        Stop("This is another disc. The game needs Wii Sports for the USA, "
             "Revision 1 (RSPE01).");
    }

    s32 size = 0;
    spProgram = DVDGetDOLLocation(&size);
    sProgramSize = size;
    if (spProgram == NULL || size < 0x100) {
        Stop("The disc image has no program.");
    }

    OSInitThreadQueue(&sWaitQueue);
}

// A DOL file has 18 sections. Its header has their offsets in the file at 0,
// their addresses on the Wii at 0x48, and their sizes at 0x90
const void* PortDiscGetProgramData(u32 address, u32 size) {
    const int SECTION_MAX = 18;
    for (int i = 0; i < SECTION_MAX && spProgram != NULL; i++) {
        const u32 offset = GetWord(i * 4);
        const u32 start = GetWord(0x48 + i * 4);
        const u32 length = GetWord(0x90 + i * 4);
        if (address >= start && address - start < length &&
            size <= length - (address - start) &&
            offset + (address - start) + size <= sProgramSize) {
            return spProgram + offset + (address - start);
        }
    }
    Stop("The program on the disc is not the expected one.");
}

extern "C" {

// Aurora calls back on a thread of its own, which must not run code of the
// game. So the callback of the game waits in a list until Finish runs it
BOOL DVDReadAsyncPrio(DVDFileInfo* info, void* dst, s32 size, s32 offset,
                      DVDAsyncCallback callback, s32 prio) {
    if (callback == NULL) {
        return AuroraDVDReadAsyncPrio(info, dst, size, offset, NULL, prio);
    }

    Request* pRequest = NULL;
    AcquireSRWLockExclusive(&sLock);
    for (Request& rRequest : sRequests) {
        if (rRequest.pInfo == NULL) {
            pRequest = &rRequest;
            pRequest->pInfo = info;
            pRequest->callback = callback;
            pRequest->number = ++sNextNumber != 0 ? sNextNumber : ++sNextNumber;
            break;
        }
    }
    ReleaseSRWLockExclusive(&sLock);

    if (pRequest == NULL) {
        return FALSE;
    }
    if (!AuroraDVDReadAsyncPrio(info, dst, size, offset, OnRead, prio)) {
        Forget(info);
        return FALSE;
    }
    return TRUE;
}

// Other threads of the game run while this one waits
s32 DVDReadPrio(DVDFileInfo* info, void* dst, s32 size, s32 offset, s32 prio) {
    const BOOL enabled = OSDisableInterrupts();

    Wait wait = {info, DVD_RESULT_FATAL_ERROR, false, spWaits};
    spWaits = &wait;
    if (DVDReadAsyncPrio(info, dst, size, offset, OnWaitDone, prio)) {
        while (!wait.done) {
            OSSleepThread(&sWaitQueue);
        }
    }

    Wait** ppWait = &spWaits;
    while (*ppWait != &wait) {
        ppWait = &(*ppWait)->pNext;
    }
    *ppWait = wait.pNext;

    OSRestoreInterrupts(enabled);
    return wait.result;
}

s32 DVDCancel(DVDCommandBlock* block) {
    // The block is the first member of its file
    const s32 result = AuroraDVDCancel(block);
    Forget(block);
    return result;
}

// Aurora cancels at once, so the callback comes before this returns
BOOL DVDCancelAsync(DVDCommandBlock* block, DVDCommandCallback callback) {
    DVDCancel(block);
    if (callback != NULL) {
        const BOOL enabled = OSDisableInterrupts();
        callback(DVD_RESULT_GOOD, block);
        OSRestoreInterrupts(enabled);
    }
    return TRUE;
}

BOOL DVDClose(DVDFileInfo* info) {
    const BOOL result = AuroraDVDClose(info);
    Forget(info);
    return result;
}

} // extern "C"
