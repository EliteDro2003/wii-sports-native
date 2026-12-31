#include <port/PortPath.h>
#include <port/PortSettings.h>

#include <cstdio>
#include <cstring>
#include <cwchar>
#include <initializer_list>

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <fcntl.h>
#include <io.h>
#include <share.h>

// The file settings.ini, the disc image that the player chose, the start of the
// settings program, and the terminal. Both programs use this file, so it must
// not need the game or Aurora.

namespace {

const wchar_t* const FILE_NAME = L"settings.ini";
const wchar_t* const SECTION = L"Picture";
const wchar_t* const SECTION_GAME = L"Game";
const wchar_t* const PROGRAM = L"wii-sports-config.exe";

const wchar_t* const WINDOWS[PORT_WINDOW_MAX] = {L"window", L"borderless",
                                                 L"fullscreen"};
const wchar_t* const ASPECTS[PORT_ASPECT_MAX] = {L"16:9", L"4:3", L"stretch"};

// Reads a setting that is one of a few words. Gives the place in the list, and
// the first one if it is none of them
int ReadWord(const wchar_t* pPath, const wchar_t* pKey,
             const wchar_t* const* ppWords, int num) {
    wchar_t text[32];
    GetPrivateProfileStringW(SECTION, pKey, L"", text, 32, pPath);
    for (int i = 0; i < num; i++) {
        if (_wcsicmp(text, ppWords[i]) == 0) {
            return i;
        }
    }
    return 0;
}

// Windows writes letters of all languages only into a file that is UTF-16 already
void CreateSettingsFile(const wchar_t* pPath) {
    const HANDLE file = CreateFileW(pPath, GENERIC_WRITE, 0, NULL, CREATE_NEW,
                                    FILE_ATTRIBUTE_NORMAL, NULL);
    if (file != INVALID_HANDLE_VALUE) {
        const wchar_t mark = 0xFEFF;
        DWORD written;
        WriteFile(file, &mark, sizeof(mark), &written, NULL);
        CloseHandle(file);
    }
}

const long long DISC_SIZE = 4699979776; // A DVD with one layer

// Wii Sports for the USA, Revision 1. PortDiscOpen checks the same
bool IsDisc(const wchar_t* pPath) {
    const HANDLE file =
        CreateFileW(pPath, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                    FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }
    unsigned char head[0x1C] = {};
    DWORD size = 0;
    const BOOL read = ReadFile(file, head, sizeof(head), &size, NULL);
    CloseHandle(file);
    // The name, the number of the disc, the revision, and the sign of a Wii disc
    return read && size == sizeof(head) &&
           std::memcmp(head, "RSPE01\x00\x01", 8) == 0 &&
           std::memcmp(head + 0x18, "\x5D\x1C\x9E\xA3", 4) == 0;
}

// Finds the screen with its left upper corner at this place
struct ScreenSearch {
    int x;
    int y;
    HMONITOR found;
};

BOOL CALLBACK OnScreen(HMONITOR screen, HDC, RECT* pRect, LPARAM param) {
    ScreenSearch& rSearch = *reinterpret_cast<ScreenSearch*>(param);
    if (pRect->left == rSearch.x && pRect->top == rSearch.y) {
        rSearch.found = screen;
    }
    return TRUE;
}

const wchar_t* const TERMINAL_TITLE = L"Wii Sports Native - Messages";

// Windows Terminal shows it in a window of its own, if it is the standard terminal
HWND FindTerminal() {
    return FindWindowW(L"CASCADIA_HOSTING_WINDOW_CLASS", TERMINAL_TITLE);
}

// Puts the terminal on the screen of the game. Windows can show it a little later
DWORD WINAPI MoveTerminal(void* pOld) {
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    PortSettings settings;
    PortSettingsLoad(settings);
    long room[4];
    PortSettingsGetRoom(settings, room);
    for (int i = 0; i < 40; i++) {
        HWND window = GetConsoleWindow();
        RECT rect;
        // Otherwise this one is only a stand-in without a size
        if (window == NULL || !GetWindowRect(window, &rect) ||
            rect.right <= rect.left) {
            window = FindTerminal();
        }
        // Not the one of another game that runs
        if (window != NULL && window != pOld && IsWindowVisible(window)) {
            SetWindowPos(window, NULL, room[0] + 24, room[1] + 24, 0, 0,
                         SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE |
                             SWP_ASYNCWINDOWPOS);
            break;
        }
        Sleep(50);
    }
    return 0;
}

} // namespace

void PortSettingsGetRoom(const PortSettings& rSettings, long (&rRoom)[4]) {
    ScreenSearch search = {rSettings.screenX, rSettings.screenY, NULL};
    // The settings have the real places, also of screens with another scale
    const DPI_AWARENESS_CONTEXT old = SetThreadDpiAwarenessContext(
        DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    EnumDisplayMonitors(NULL, NULL, OnScreen,
                        reinterpret_cast<LPARAM>(&search));
    SetThreadDpiAwarenessContext(old);
    if (search.found == NULL) {
        const POINT main = {0, 0};
        search.found = MonitorFromPoint(main, MONITOR_DEFAULTTOPRIMARY);
    }
    MONITORINFO info = {sizeof(info)};
    GetMonitorInfoW(search.found, &info);
    rRoom[0] = info.rcWork.left;
    rRoom[1] = info.rcWork.top;
    rRoom[2] = info.rcWork.right;
    rRoom[3] = info.rcWork.bottom;
}

void PortSettingsLoad(PortSettings& rSettings) {
    rSettings.found = false;
    rSettings.window = PORT_WINDOW_NORMAL;
    rSettings.aspect = PORT_ASPECT_WIDE;
    rSettings.screenX = 0;
    rSettings.screenY = 0;
    rSettings.width = 1280;
    rSettings.height = 720;
    rSettings.smooth = false;
    rSettings.terminal = false;

    wchar_t path[PORT_PATH_MAX];
    if (!PortPathNextToProgram(path, FILE_NAME) ||
        GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES) {
        return;
    }
    rSettings.found = true;
    rSettings.window = ReadWord(path, L"Window", WINDOWS, PORT_WINDOW_MAX);
    rSettings.aspect = ReadWord(path, L"Aspect", ASPECTS, PORT_ASPECT_MAX);

    // GetPrivateProfileIntW gives a negative number as the same bits
    rSettings.screenX =
        static_cast<int>(GetPrivateProfileIntW(SECTION, L"ScreenX", 0, path));
    rSettings.screenY =
        static_cast<int>(GetPrivateProfileIntW(SECTION, L"ScreenY", 0, path));
    rSettings.smooth =
        GetPrivateProfileIntW(SECTION, L"AntiAliasing", 0, path) == 4;
    rSettings.terminal =
        GetPrivateProfileIntW(SECTION_GAME, L"Terminal", 0, path) != 0;

    const int width = GetPrivateProfileIntW(SECTION, L"Width", 0, path);
    const int height = GetPrivateProfileIntW(SECTION, L"Height", 0, path);
    const bool full = rSettings.window == PORT_WINDOW_FULLSCREEN;
    if ((full && width == 0 && height == 0) ||
        (width >= PORT_SIZE_MIN_X && width <= PORT_SIZE_MAX &&
         height >= PORT_SIZE_MIN_Y && height <= PORT_SIZE_MAX)) {
        rSettings.width = width;
        rSettings.height = height;
    }
}

bool PortSettingsSave(const PortSettings& rSettings) {
    wchar_t path[PORT_PATH_MAX];
    if (!PortPathNextToProgram(path, FILE_NAME)) {
        return false;
    }
    CreateSettingsFile(path);
    wchar_t width[16], height[16], screenX[16], screenY[16];
    std::swprintf(screenX, 16, L"%d", rSettings.screenX);
    std::swprintf(screenY, 16, L"%d", rSettings.screenY);
    std::swprintf(width, 16, L"%d", rSettings.width);
    std::swprintf(height, 16, L"%d", rSettings.height);
    return WritePrivateProfileStringW(SECTION, L"Window",
                                      WINDOWS[rSettings.window], path) &&
           WritePrivateProfileStringW(SECTION, L"Aspect",
                                      ASPECTS[rSettings.aspect], path) &&
           WritePrivateProfileStringW(SECTION, L"ScreenX", screenX, path) &&
           WritePrivateProfileStringW(SECTION, L"ScreenY", screenY, path) &&
           WritePrivateProfileStringW(SECTION, L"Width", width, path) &&
           WritePrivateProfileStringW(SECTION, L"Height", height, path) &&
           WritePrivateProfileStringW(SECTION, L"AntiAliasing",
                                      rSettings.smooth ? L"4" : L"0", path) &&
           WritePrivateProfileStringW(SECTION_GAME, L"Terminal",
                                      rSettings.terminal ? L"1" : L"0", path);
}

bool PortSettingsGetDisc(wchar_t (&rPath)[PORT_PATH_MAX]) {
    wchar_t path[PORT_PATH_MAX];
    if (!PortPathNextToProgram(path, FILE_NAME)) {
        return false;
    }
    return GetPrivateProfileStringW(SECTION_GAME, L"Disc", L"", rPath,
                                    PORT_PATH_MAX, path) > 0 &&
           GetFileAttributesW(rPath) != INVALID_FILE_ATTRIBUTES;
}

bool PortSettingsSetDisc(const wchar_t* pPath) {
    wchar_t path[PORT_PATH_MAX];
    if (!PortPathNextToProgram(path, FILE_NAME)) {
        return false;
    }
    CreateSettingsFile(path);
    return WritePrivateProfileStringW(SECTION_GAME, L"Disc", pPath, path) !=
           FALSE;
}

bool PortSettingsShow(bool hasDisc) {
    wchar_t path[PORT_PATH_MAX];
    if (!PortPathNextToProgram(path, PROGRAM)) {
        return true;
    }
    wchar_t command[64];
    std::swprintf(command, 64, L"%ls --first%ls", PROGRAM,
                  hasDisc ? L" --has-disc" : L"");
    STARTUPINFOW startup = {sizeof(startup)};
    PROCESS_INFORMATION process;
    if (!CreateProcessW(path, command, NULL, NULL, FALSE, 0, NULL, NULL,
                        &startup, &process)) {
        return true;
    }
    WaitForSingleObject(process.hProcess, INFINITE);
    DWORD result = 0;
    GetExitCodeProcess(process.hProcess, &result);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return result == PORT_SETTINGS_LAUNCH;
}

// FreeConsole closes the handles of the terminal by their numbers. A stream that still has
// such a number, or got it again, breaks: Windows gives the number to others, and the next
// message ends the program. So files that nobody needs take these numbers first
static void LeaveTerminal() {
    const DWORD NAMES[] = {STD_OUTPUT_HANDLE, STD_ERROR_HANDLE};
    FILE* const STREAMS[] = {stdout, stderr};
    for (int i = 0; i < 2; i++) {
        // Not a file that somebody chose
        const DWORD type = GetFileType(GetStdHandle(NAMES[i]));
        const int stream = _fileno(STREAMS[i]);
        if (type == FILE_TYPE_DISK || type == FILE_TYPE_PIPE || stream < 0) {
            continue;
        }
        std::fflush(STREAMS[i]);
        const HANDLE old = reinterpret_cast<HANDLE>(_get_osfhandle(stream));
        _close(stream);

        // Windows gives out the number that was free last, so this is the first one
        HANDLE files[8];
        int num = 0;
        bool found = false;
        while (num < 8 && !found) {
            files[num] = CreateFileW(L"NUL", GENERIC_WRITE, 0, NULL,
                                     OPEN_EXISTING, 0, NULL);
            found = files[num] == old;
            num++;
        }
        int file;
        if (_sopen_s(&file, "NUL", _O_WRONLY, _SH_DENYNO, 0) == 0 &&
            file != stream) {
            _dup2(file, stream);
            _close(file);
        }
        for (int j = 0; j < num; j++) {
            if (files[j] != old && files[j] != INVALID_HANDLE_VALUE) {
                CloseHandle(files[j]);
            }
        }
    }
    FreeConsole();
}

// If the output goes to a file or to another program, it stays there
void PortSettingsTerminal(bool on) {
    if (!on) {
        DWORD programs[2];
        if (GetConsoleProcessList(programs, 2) == 1) {
            LeaveTerminal();
        }
        return;
    }
    const DWORD type = GetFileType(GetStdHandle(STD_OUTPUT_HANDLE));
    if (type == FILE_TYPE_DISK || type == FILE_TYPE_PIPE) {
        return;
    }
    LeaveTerminal();
    const HWND old = FindTerminal();
    if (!AllocConsole()) {
        return;
    }
    SetConsoleTitleW(TERMINAL_TITLE);
    const HANDLE mover = CreateThread(NULL, 0, MoveTerminal, old, 0, NULL);
    if (mover != NULL) {
        CloseHandle(mover);
    }
    for (FILE* pStream : {stdout, stderr}) {
        if (std::freopen("CONOUT$", "w", pStream) == NULL) {
            std::freopen("NUL", "w", pStream);
        }
    }
    std::setvbuf(stderr, NULL, _IONBF, 0);
    std::printf("Messages of the game. If you close this window, the game "
                "ends.\n\n");
    std::fflush(stdout);

    wchar_t path[PORT_PATH_MAX];
    if (PortPathNextToProgram(path, PROGRAM)) {
        wchar_t command[64];
        std::swprintf(command, 64, L"%ls --hold %lu", PROGRAM,
                      GetCurrentProcessId());
        STARTUPINFOW startup = {sizeof(startup)};
        PROCESS_INFORMATION process;
        if (CreateProcessW(path, command, NULL, NULL, FALSE, 0, NULL, NULL,
                           &startup, &process)) {
            CloseHandle(process.hThread);
            CloseHandle(process.hProcess);
        }
    }
}

// Looks for a disc image of the right size and with the ID of the game. Its
// name becomes game.iso. If that fails, the settings keep its path
bool PortSettingsFindDisc() {
    wchar_t disc[PORT_PATH_MAX];
    wchar_t path[PORT_PATH_MAX];
    if (!PortPathNextToProgram(disc, L"game.iso") ||
        !PortPathNextToProgram(path, L"*.iso")) {
        return false;
    }
    if (GetFileAttributesW(disc) != INVALID_FILE_ATTRIBUTES) {
        return true;
    }

    WIN32_FIND_DATAW data;
    const HANDLE search = FindFirstFileW(path, &data);
    if (search == INVALID_HANDLE_VALUE) {
        return false;
    }
    bool found = false;
    do {
        const long long size =
            static_cast<long long>(data.nFileSizeHigh) << 32 | data.nFileSizeLow;
        found = !(data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) &&
                size == DISC_SIZE &&
                PortPathNextToProgram(path, data.cFileName) && IsDisc(path);
    } while (!found && FindNextFileW(search, &data));
    FindClose(search);
    return found && (MoveFileW(path, disc) || PortSettingsSetDisc(path));
}
