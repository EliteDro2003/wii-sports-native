#include <port/PortPath.h>

#include <cwchar>

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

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
