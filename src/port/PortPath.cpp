#include <port/PortPath.h>

#include <cstdlib>
#include <cwchar>

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

// The port keeps all its files next to the program: settings, saves, Miis,
// pictures. The current folder can be any other one.

bool PortPathNextToProgram(wchar_t (&rOut)[PORT_PATH_MAX],
                           const wchar_t* pName) {
    const DWORD length = GetModuleFileNameW(NULL, rOut, PORT_PATH_MAX);
    if (length == 0 || length >= PORT_PATH_MAX) {
        return false;
    }
    wchar_t* pEnd = std::wcsrchr(rOut, L'\\');
    if (pEnd == NULL ||
        pEnd + 1 - rOut + std::wcslen(pName) >= PORT_PATH_MAX) {
        return false;
    }
    std::wcscpy(pEnd + 1, pName);
    return true;
}

const void* PortPathReadFile(const wchar_t* pName, unsigned int& rSize) {
    wchar_t path[PORT_PATH_MAX];
    if (!PortPathNextToProgram(path, pName)) {
        return NULL;
    }
    const HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL,
                                    OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) {
        return NULL;
    }
    LARGE_INTEGER size;
    void* pData = NULL;
    if (GetFileSizeEx(file, &size) && size.QuadPart > 0 &&
        size.QuadPart < 0x10000000) {
        pData = std::malloc(static_cast<size_t>(size.QuadPart));
    }
    DWORD read = 0;
    if (pData != NULL &&
        (!ReadFile(file, pData, static_cast<DWORD>(size.QuadPart), &read,
                   NULL) ||
         read != size.QuadPart)) {
        std::free(pData);
        pData = NULL;
    }
    CloseHandle(file);
    rSize = read;
    return pData;
}
