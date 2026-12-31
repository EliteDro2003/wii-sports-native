#include <port/PortInterrupt.h>
#include <port/PortPath.h>

#include <revolution/NAND.h>
#include <revolution/OS.h>

#include <cstdio>
#include <cstring>
#include <cwchar>

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

// The storage of the Wii (NAND) as a folder on the PC: "save", next to the
// program. The paths inside of it are the ones of the Wii.
//
// Every call works at once. The functions with a callback do too, and the
// callback comes later as an interrupt, because the game expects it after the
// function has returned.

namespace {

// Where the Wii keeps the files of this game: "RSPE" as numbers
const char* const HOME_DIR = "/title/00010000/52535045/data";

const int FILE_MAX = 16;

// An open file. NANDFileInfo::fd is its place in the list
struct File {
    HANDLE handle;
    bool safe; // changes go to a copy, which replaces the file when it closes
};

File sFiles[FILE_MAX];

// Path of the Wii without "..", which could leave the folder
bool GetWiiPath(char (&rOut)[256], const char* pPath) {
    if (pPath == NULL || pPath[0] == '\0' || std::strstr(pPath, "..") != NULL ||
        std::strpbrk(pPath, "\\:*?\"<>|") != NULL ||
        std::strlen(pPath) >= NAND_MAX_PATH) {
        return false;
    }

    if (pPath[0] == '/') {
        std::snprintf(rOut, sizeof(rOut), "%s", pPath);
    } else {
        std::snprintf(rOut, sizeof(rOut), "%s/%s", HOME_DIR, pPath);
    }

    const size_t length = std::strlen(rOut);
    if (length > 1 && rOut[length - 1] == '/') {
        rOut[length - 1] = '\0';
    }
    return true;
}

typedef wchar_t PathBuffer[PORT_PATH_MAX];

// The file of Windows for a path of the Wii, in the folder "save"
bool GetPath(PathBuffer& rOut, const char* pPath) {
    char wii[256];
    if (!GetWiiPath(wii, pPath)) {
        return false;
    }

    wchar_t relative[300];
    std::swprintf(relative, 300, L"save%hs", wii);
    for (wchar_t* p = relative; *p != L'\0'; p++) {
        if (*p == L'/') {
            *p = L'\\';
        }
    }
    return PortPathNextToProgram(rOut, relative);
}

// Creates the folders in front of the last name
void CreateParents(const wchar_t* pPath) {
    PathBuffer path;
    std::wcscpy(path, pPath);
    for (wchar_t* p = path + 3; *p != L'\0'; p++) {
        if (*p == L'\\') {
            *p = L'\0';
            CreateDirectoryW(path, NULL);
            *p = L'\\';
        }
    }
}

// The folders that every Wii has
void Prepare() {
    static bool sPrepared;
    if (sPrepared) {
        return;
    }
    sPrepared = true;

    const char* const paths[] = {"x", "/tmp/x", "/shared2/x"};
    for (const char* pPath : paths) {
        PathBuffer path;
        if (GetPath(path, pPath)) {
            CreateParents(path);
        }
    }
}

// The answer of the Wii for an error of Windows
s32 GetResult(DWORD error) {
    switch (error) {
    case ERROR_FILE_NOT_FOUND:
    case ERROR_PATH_NOT_FOUND:
        return NAND_RESULT_NOEXISTS;
    case ERROR_FILE_EXISTS:
    case ERROR_ALREADY_EXISTS:
        return NAND_RESULT_EXISTS;
    case ERROR_ACCESS_DENIED:
    case ERROR_WRITE_PROTECT:
        return NAND_RESULT_ACCESS;
    case ERROR_SHARING_VIOLATION:
    case ERROR_LOCK_VIOLATION:
        return NAND_RESULT_OPENFD;
    case ERROR_DISK_FULL:
    case ERROR_HANDLE_DISK_FULL:
        return NAND_RESULT_MAXBLOCKS;
    case ERROR_DIR_NOT_EMPTY:
        return NAND_RESULT_NOTEMPTY;
    default:
        return NAND_RESULT_UNKNOWN;
    }
}

// NULL if the file is not open
File* GetFile(const NANDFileInfo* pInfo) {
    if (pInfo == NULL || pInfo->fd < 0 || pInfo->fd >= FILE_MAX ||
        sFiles[pInfo->fd].handle == NULL) {
        return NULL;
    }
    return &sFiles[pInfo->fd];
}

s32 Create(const char* pPath, bool folder) {
    Prepare();
    PathBuffer path;
    if (!GetPath(path, pPath)) {
        return NAND_RESULT_INVALID;
    }

    if (folder) {
        return CreateDirectoryW(path, NULL) ? NAND_RESULT_OK
                                            : GetResult(GetLastError());
    }

    const HANDLE handle = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_NEW,
                                      FILE_ATTRIBUTE_NORMAL, NULL);
    if (handle == INVALID_HANDLE_VALUE) {
        return GetResult(GetLastError());
    }
    CloseHandle(handle);
    return NAND_RESULT_OK;
}

s32 Delete(const char* pPath) {
    Prepare();
    PathBuffer path;
    if (!GetPath(path, pPath)) {
        return NAND_RESULT_INVALID;
    }

    const DWORD attributes = GetFileAttributesW(path);
    if (attributes == INVALID_FILE_ATTRIBUTES) {
        return GetResult(GetLastError());
    }
    // A folder has to be empty. The Wii deletes what is in it
    const BOOL done = attributes & FILE_ATTRIBUTE_DIRECTORY
                          ? RemoveDirectoryW(path)
                          : DeleteFileW(path);
    return done ? NAND_RESULT_OK : GetResult(GetLastError());
}

// Where a file with "safe" is written until it closes
void GetCopyPath(PathBuffer& rOut, const wchar_t* pPath) {
    std::swprintf(rOut, PORT_PATH_MAX, L"%ls.new", pPath);
}

/**
 * @param safe Whether changes go to a copy first. If the program ends in the
 * middle, the old file is still whole
 */
s32 Open(const char* pPath, NANDFileInfo* pInfo, u8 mode, bool safe) {
    Prepare();
    PathBuffer path;
    if (!GetPath(path, pPath) || mode < NAND_ACCESS_READ ||
        mode > NAND_ACCESS_RW) {
        return NAND_RESULT_INVALID;
    }

    int fd = 0;
    while (fd < FILE_MAX && sFiles[fd].handle != NULL) {
        fd++;
    }
    if (fd == FILE_MAX) {
        return NAND_RESULT_MAXFD;
    }

    safe = safe && mode != NAND_ACCESS_READ;
    if (safe) {
        PathBuffer copy;
        GetCopyPath(copy, path);
        if (!CopyFileW(path, copy, FALSE)) {
            return GetResult(GetLastError());
        }
        std::wcscpy(path, copy);
    }

    const DWORD access = (mode & NAND_ACCESS_READ ? GENERIC_READ : 0) |
                         (mode & NAND_ACCESS_WRITE ? GENERIC_WRITE : 0);
    const HANDLE handle =
        CreateFileW(path, access, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                    FILE_ATTRIBUTE_NORMAL, NULL);
    if (handle == INVALID_HANDLE_VALUE) {
        return GetResult(GetLastError());
    }

    sFiles[fd].handle = handle;
    sFiles[fd].safe = safe;

    std::memset(pInfo, 0, sizeof(*pInfo));
    pInfo->fd = fd;
    pInfo->access = mode;
    std::strcpy(pInfo->openPath, pPath);
    return NAND_RESULT_OK;
}

// Puts the copy in the place of the file, if there is one
s32 Close(NANDFileInfo* pInfo) {
    File* pFile = GetFile(pInfo);
    if (pFile == NULL) {
        return NAND_RESULT_INVALID;
    }

    bool done = true;
    if (pInfo->access & NAND_ACCESS_WRITE) {
        done = FlushFileBuffers(pFile->handle);
    }
    done = CloseHandle(pFile->handle) && done;
    pFile->handle = NULL;
    pInfo->fd = -1;

    if (pFile->safe && done) {
        PathBuffer path, copy;
        GetPath(path, pInfo->openPath);
        GetCopyPath(copy, path);
        done = MoveFileExW(copy, path, MOVEFILE_REPLACE_EXISTING);
    }
    return done ? NAND_RESULT_OK : GetResult(GetLastError());
}

s32 Read(NANDFileInfo* pInfo, void* pDst, u32 size) {
    File* pFile = GetFile(pInfo);
    if (pFile == NULL) {
        return NAND_RESULT_INVALID;
    }
    DWORD done;
    if (!ReadFile(pFile->handle, pDst, size, &done, NULL)) {
        return GetResult(GetLastError());
    }
    return static_cast<s32>(done);
}

s32 Write(NANDFileInfo* pInfo, const void* pSrc, u32 size) {
    File* pFile = GetFile(pInfo);
    if (pFile == NULL) {
        return NAND_RESULT_INVALID;
    }
    DWORD done;
    if (!WriteFile(pFile->handle, pSrc, size, &done, NULL)) {
        return GetResult(GetLastError());
    }
    return static_cast<s32>(done);
}

s32 Seek(NANDFileInfo* pInfo, s32 offset, NANDSeekMode whence) {
    File* pFile = GetFile(pInfo);
    if (pFile == NULL) {
        return NAND_RESULT_INVALID;
    }

    LARGE_INTEGER size, position, zero = {};
    if (!GetFileSizeEx(pFile->handle, &size) ||
        !SetFilePointerEx(pFile->handle, zero, &position, FILE_CURRENT)) {
        return NAND_RESULT_UNKNOWN;
    }

    LARGE_INTEGER target;
    target.QuadPart = offset;
    if (whence == NAND_SEEK_CUR) {
        target.QuadPart += position.QuadPart;
    } else if (whence == NAND_SEEK_END) {
        target.QuadPart += size.QuadPart;
    }

    // The Wii cannot go behind the end
    if (target.QuadPart < 0 || target.QuadPart > size.QuadPart ||
        !SetFilePointerEx(pFile->handle, target, NULL, FILE_BEGIN)) {
        return NAND_RESULT_INVALID;
    }
    return static_cast<s32>(target.QuadPart);
}

s32 GetLength(NANDFileInfo* pInfo, u32* pLength) {
    File* pFile = GetFile(pInfo);
    LARGE_INTEGER size;
    if (pFile == NULL || !GetFileSizeEx(pFile->handle, &size)) {
        return NAND_RESULT_INVALID;
    }
    *pLength = static_cast<u32>(size.QuadPart);
    return NAND_RESULT_OK;
}

// Runs as an interrupt
void RunCallback(void* pArg) {
    NANDCommandBlock* pBlock = static_cast<NANDCommandBlock*>(pArg);
    pBlock->callback(pBlock->state, pBlock);
}

// All of the "Async" functions do their work at once. The callback gets the
// result later, as on the Wii, because the game does not expect it inside of
// the call
s32 Finish(s32 result, NANDAsyncCallback callback, NANDCommandBlock* pBlock) {
    pBlock->state = result;
    pBlock->callback = callback;
    if (callback != NULL) {
        PortInterruptPost(RunCallback, pBlock);
    }
    return NAND_RESULT_OK;
}

} // namespace

extern "C" {

s32 NANDCreate(const char* path, u8, u8) {
    return Create(path, false);
}

s32 NANDPrivateCreateAsync(const char* path, u8, u8, NANDAsyncCallback callback,
                           NANDCommandBlock* block) {
    return Finish(Create(path, false), callback, block);
}

s32 NANDPrivateCreateDirAsync(const char* path, u8, u8,
                              NANDAsyncCallback callback,
                              NANDCommandBlock* block) {
    return Finish(Create(path, true), callback, block);
}

s32 NANDDelete(const char* path) {
    return Delete(path);
}

s32 NANDPrivateDeleteAsync(const char* path, NANDAsyncCallback callback,
                           NANDCommandBlock* block) {
    return Finish(Delete(path), callback, block);
}

s32 NANDOpen(const char* path, NANDFileInfo* info, u8 mode) {
    return Open(path, info, mode, false);
}

s32 NANDPrivateOpen(const char* path, NANDFileInfo* info, u8 mode) {
    return Open(path, info, mode, false);
}

s32 NANDPrivateSafeOpenAsync(const char* path, NANDFileInfo* info, u8 access,
                             void*, u32, NANDAsyncCallback callback,
                             NANDCommandBlock* block) {
    return Finish(Open(path, info, access, true), callback, block);
}

s32 NANDClose(NANDFileInfo* info) {
    return Close(info);
}

s32 NANDSafeCloseAsync(NANDFileInfo* info, NANDAsyncCallback callback,
                       NANDCommandBlock* block) {
    return Finish(Close(info), callback, block);
}

s32 NANDRead(NANDFileInfo* info, void* buf, u32 len) {
    return Read(info, buf, len);
}

s32 NANDReadAsync(NANDFileInfo* info, void* buf, u32 len,
                  NANDAsyncCallback callback, NANDCommandBlock* block) {
    return Finish(Read(info, buf, len), callback, block);
}

s32 NANDWrite(NANDFileInfo* info, const void* buf, u32 len) {
    return Write(info, buf, len);
}

s32 NANDWriteAsync(NANDFileInfo* info, const void* buf, u32 len,
                   NANDAsyncCallback callback, NANDCommandBlock* block) {
    return Finish(Write(info, buf, len), callback, block);
}

s32 NANDSeek(NANDFileInfo* info, s32 offset, NANDSeekMode whence) {
    return Seek(info, offset, whence);
}

s32 NANDSeekAsync(NANDFileInfo* info, s32 offset, NANDSeekMode whence,
                  NANDAsyncCallback callback, NANDCommandBlock* block) {
    return Finish(Seek(info, offset, whence), callback, block);
}

s32 NANDGetLength(NANDFileInfo* info, u32* length) {
    return GetLength(info, length);
}

s32 NANDGetLengthAsync(NANDFileInfo* info, u32* lengthOut,
                       NANDAsyncCallback callback, NANDCommandBlock* block) {
    return Finish(GetLength(info, lengthOut), callback, block);
}

// Moves the file into the folder "to", over an old one with its name
s32 NANDMove(const char* from, const char* to) {
    Prepare();
    char wii[256];
    char target[256];
    PathBuffer fromPath, toPath;
    if (!GetWiiPath(wii, from) || !GetPath(fromPath, from)) {
        return NAND_RESULT_INVALID;
    }
    std::snprintf(target, sizeof(target), "%s%s", to, std::strrchr(wii, '/'));
    if (!GetPath(toPath, target)) {
        return NAND_RESULT_INVALID;
    }
    return MoveFileExW(fromPath, toPath, MOVEFILE_REPLACE_EXISTING)
               ? NAND_RESULT_OK
               : GetResult(GetLastError());
}

s32 NANDGetType(const char* path, u8* type) {
    Prepare();
    PathBuffer full;
    if (!GetPath(full, path)) {
        return NAND_RESULT_INVALID;
    }
    const DWORD attributes = GetFileAttributesW(full);
    if (attributes == INVALID_FILE_ATTRIBUTES) {
        return GetResult(GetLastError());
    }
    *type = attributes & FILE_ATTRIBUTE_DIRECTORY ? NAND_FILE_TYPE_DIR
                                                  : NAND_FILE_TYPE_FILE;
    return NAND_RESULT_OK;
}

s32 NANDGetHomeDir(char* out) {
    std::strcpy(out, HOME_DIR);
    return NAND_RESULT_OK;
}

s32 NANDGetCurrentDir(char* out) {
    return NANDGetHomeDir(out);
}

// There is always enough room
s32 NANDCheck(u32, u32, u32* answer) {
    *answer = 0;
    return NAND_RESULT_OK;
}

void NANDInitBanner(NANDBanner* banner, u32 flags, const wchar_t* title,
                    const wchar_t* subtitle) {
    std::memset(banner, 0, sizeof(*banner));
    banner->magic = 0x5749424E; // "WIBN"
    banner->flags = flags;
    std::wcsncpy(banner->title, title, NAND_BANNER_TITLE_MAX - 1);
    std::wcsncpy(banner->subtitle, subtitle, NAND_BANNER_TITLE_MAX - 1);
}

void NANDSetUserData(NANDCommandBlock* block, void* data) {
    block->userData = data;
}

void* NANDGetUserData(NANDCommandBlock* block) {
    return block->userData;
}

} // extern "C"
