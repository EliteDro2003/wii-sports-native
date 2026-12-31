#include <port/PortPath.h>
#include <port/PortSettings.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <string>
#include <vector>

#define NOMINMAX
#include <windows.h>

#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(linker, "\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' "             \
                        "version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

/**
 * wii-sports-config.exe: the settings of the picture, and the player's own Miis.
 *
 * It is a program of its own, without Aurora and without the game. It writes
 * "settings.ini" and the folder "miis" next to the program, and the game reads both
 * when it starts. Every change is saved at once.
 *
 * To connect a Wii Remote it starts the game with --wait-remotes, which has the Bluetooth
 * part.
 */

namespace {

/******************************************************************************
 * Miis
 ******************************************************************************/
typedef std::vector<BYTE> Bytes;

// Sizes and places in the files of a Wii
const size_t MII_SIZE = 74;
const size_t MII_NAME = 2;
const size_t MII_ID = 24;
const size_t MII_CREATOR = 54;
const size_t NAME_LENGTH = 10;

const size_t REMOTE_SIZE = 0x5E0;
const size_t REMOTE_COPY = 0x2F0;
const size_t REMOTE_MII_NUM = 10;

const size_t LIST_MII_NUM = 100; // RFL_DB.dat

// One Mii of the folder. data is as on the Wii, 74 bytes
struct Mii {
    Bytes data;
    std::wstring file; // Name in the folder
    int count;         // How many Miis the file has
};

// A name in a Mii: up to 10 letters with 16 bits, the high byte first
std::wstring GetText(const Bytes& rMii, size_t offset) {
    std::wstring text;
    for (size_t i = 0; i < NAME_LENGTH; i++) {
        const wchar_t letter = static_cast<wchar_t>(rMii[offset + i * 2] << 8 | rMii[offset + i * 2 + 1]);
        if (letter == L'\0') {
            break;
        }
        text += letter;
    }
    return text;
}

// Not every file has one
bool HasID(const Bytes& rMii) {
    return std::any_of(rMii.begin() + MII_ID, rMii.begin() + MII_ID + 8, [](BYTE value) { return value != 0; });
}

// Whether it is the same Mii, perhaps with changes
bool IsSameID(const Bytes& rLeft, const Bytes& rRight) {
    return HasID(rLeft) && std::equal(rLeft.begin() + MII_ID, rLeft.begin() + MII_ID + 8, rRight.begin() + MII_ID);
}

// The favorite color of the Mii
COLORREF GetColor(const Bytes& rMii) {
    const COLORREF COLORS[] = {RGB(210, 30, 20),  RGB(255, 110, 25), RGB(255, 215, 30), RGB(120, 210, 30),
                               RGB(0, 120, 45),   RGB(10, 70, 180),  RGB(60, 170, 222), RGB(245, 90, 125),
                               RGB(115, 40, 170), RGB(72, 56, 24),   RGB(224, 224, 224), RGB(24, 24, 20)};
    const int color = rMii[1] >> 1 & 0xF;
    return COLORS[color < 12 ? color : 10];
}

// A file, or nothing if it cannot be read or has 2 MB or more
Bytes ReadAll(const std::wstring& rPath) {
    Bytes data;
    const HANDLE handle = CreateFileW(rPath.c_str(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (handle == INVALID_HANDLE_VALUE) {
        return data;
    }
    LARGE_INTEGER size;
    if (GetFileSizeEx(handle, &size) && size.QuadPart > 0 && size.QuadPart < 0x200000) {
        data.resize(static_cast<size_t>(size.QuadPart));
        DWORD done;
        if (!ReadFile(handle, data.data(), static_cast<DWORD>(data.size()), &done, NULL) || done != data.size()) {
            data.clear();
        }
    }
    CloseHandle(handle);
    return data;
}

bool WriteAll(const std::wstring& rPath, const Bytes& rData) {
    const HANDLE handle = CreateFileW(rPath.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (handle == INVALID_HANDLE_VALUE) {
        return false;
    }
    DWORD done;
    const bool written = WriteFile(handle, rData.data(), static_cast<DWORD>(rData.size()), &done, NULL) &&
                         done == rData.size();
    CloseHandle(handle);
    return written;
}

// The checksum of the face library (CRC-16). It is 0 for data that has its own sum at the end
WORD GetChecksum(const BYTE* pData, size_t size) {
    WORD crc = 0;
    for (size_t i = 0; i < size; i++) {
        for (int bit = 7; bit >= 0; bit--) {
            crc = static_cast<WORD>((crc & 0x8000 ? crc << 1 ^ 0x1021 : crc << 1) ^ (pData[i] >> bit & 1));
        }
    }
    return crc;
}

// All Miis of a file: one Mii, the list of a Wii, or the memory of a remote
std::vector<Bytes> Split(const Bytes& rData) {
    std::vector<Bytes> miis;
    const auto add = [&](size_t offset) {
        const Bytes mii(rData.begin() + offset, rData.begin() + offset + MII_SIZE);
        if (mii[MII_NAME] != 0 || mii[MII_NAME + 1] != 0) {
            miis.push_back(mii);
        }
    };
    if (rData.size() == MII_SIZE || rData.size() == MII_SIZE + 2) {
        add(0);
    } else if (rData.size() >= 4 + LIST_MII_NUM * MII_SIZE && std::memcmp(rData.data(), "RNOD", 4) == 0) {
        for (size_t i = 0; i < LIST_MII_NUM; i++) {
            add(4 + i * MII_SIZE);
        }
    } else if (rData.size() == REMOTE_SIZE) {
        for (size_t copy = 0; copy < REMOTE_SIZE; copy += REMOTE_COPY) {
            if (std::memcmp(&rData[copy], "RNCD", 4) == 0 && GetChecksum(&rData[copy], REMOTE_COPY) == 0) {
                const int deleted = rData[copy + 0x2EC] << 8 | rData[copy + 0x2ED];
                for (size_t i = 0; i < REMOTE_MII_NUM; i++) {
                    if ((deleted >> i & 1) == 0) {
                        add(copy + 8 + i * MII_SIZE);
                    }
                }
                break;
            }
        }
    }
    return miis;
}

// A file or folder next to the program
std::wstring GetProgramPath(const wchar_t* pName) {
    wchar_t path[PORT_PATH_MAX];
    return PortPathNextToProgram(path, pName) ? path : L"";
}

// All Miis in the folder, in the order of the game
std::vector<Mii> LoadMiis() {
    std::vector<Mii> miis;
    WIN32_FIND_DATAW data;
    const HANDLE handle = FindFirstFileW(GetProgramPath(L"miis\\*").c_str(), &data);
    if (handle == INVALID_HANDLE_VALUE) {
        return miis;
    }
    do {
        if (data.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_HIDDEN)) {
            continue;
        }
        const Bytes file = ReadAll(GetProgramPath(L"miis\\") + data.cFileName);
        if (file.size() == REMOTE_SIZE) {
            continue; // The game does not take these
        }
        const std::vector<Bytes> parts = Split(file);
        for (const Bytes& rPart : parts) {
            miis.push_back({rPart, data.cFileName, static_cast<int>(parts.size())});
        }
    } while (FindNextFileW(handle, &data));
    FindClose(handle);
    std::sort(miis.begin(), miis.end(), [](const Mii& rLeft, const Mii& rRight) {
        return _wcsicmp(rLeft.file.c_str(), rRight.file.c_str()) < 0;
    });
    return miis;
}

// What SaveMii did with a Mii
enum class Saved { New, Changed, Same, Full, Failed };

// The game finds the records by the ID, and without one by the name of the file. So
// a Mii that is there already keeps its file
Saved SaveMii(const Bytes& rMii) {
    const std::vector<Mii> all = LoadMiis();
    const std::wstring name = GetText(rMii, MII_NAME);
    for (const Mii& rOld : all) {
        if (rOld.data == rMii) {
            return Saved::Same;
        }
        if (IsSameID(rOld.data, rMii) && GetText(rOld.data, MII_NAME) == name && rOld.count == 1) {
            return WriteAll(GetProgramPath(L"miis\\") + rOld.file, rMii) ? Saved::Changed : Saved::Failed;
        }
    }
    if (all.size() >= LIST_MII_NUM) {
        return Saved::Full;
    }

    std::wstring file;
    for (const wchar_t letter : name) {
        file += letter < 32 || std::wcschr(L"\\/:*?\"<>|", letter) != NULL ? L'_' : letter;
    }
    // Windows does not take a dot or a space at the end, nor names such as CON
    while (!file.empty() && (file.back() == L'.' || file.back() == L' ')) {
        file.pop_back();
    }
    file = L"Mii " + file;

    CreateDirectoryW(GetProgramPath(L"miis").c_str(), NULL);
    std::wstring path = GetProgramPath(L"miis\\") + file + L".mii";
    for (int i = 2; GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES; i++) {
        path = GetProgramPath(L"miis\\") + file + L" (" + std::to_wstring(i) + L").mii";
    }
    return WriteAll(path, rMii) ? Saved::New : Saved::Failed;
}

/******************************************************************************
 * Window
 ******************************************************************************/
struct Size {
    int width;
    int height;
};

const Size WIDE_SIZES[] = {{854, 480},   {1280, 720},  {1600, 900}, {1920, 1080},
                           {2560, 1440}, {3840, 2160}, {5120, 2880}, {7680, 4320}};
const Size STD_SIZES[] = {{640, 480},   {960, 720},   {1200, 900}, {1440, 1080},
                          {1920, 1440}, {2880, 2160}, {3840, 2880}, {5760, 4320}};
const int SIZE_NUM = 8;

enum {
    ID_WINDOW = 100,
    ID_ASPECT,
    ID_SIZE,
    ID_SMOOTH,
    ID_LIST,
    ID_ADD,
    ID_REMOTE,
    ID_REMOVE,
    ID_CLOSE,
    ID_SCREEN,
    ID_LAUNCH,
    ID_TERMINAL
};
enum { TIMER_REMOTE = 1 };

const int WIDTH = 640;
const int HEIGHT = 648;
const COLORREF BLUE = RGB(0, 120, 175);

// The window with all settings. It changes the files at once, so there is no "OK"
class Window {
public:
    // first: the game waits for the player. hasDisc: it knows its disc image already
    int Run(bool hidden, bool first, bool hasDisc) {
        mHidden = hidden;
        mFirst = first;
        mHasDisc = hasDisc;
        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_SYSTEM_AWARE);
        INITCOMMONCONTROLSEX controls = {sizeof(controls), ICC_LISTVIEW_CLASSES | ICC_STANDARD_CLASSES};
        InitCommonControlsEx(&controls);
        mDpi = GetDpiForSystem();

        WNDCLASSEXW windowClass = {sizeof(windowClass)};
        windowClass.lpfnWndProc = OnMessage;
        windowClass.hInstance = GetModuleHandleW(NULL);
        windowClass.hCursor = LoadCursorW(NULL, reinterpret_cast<LPCWSTR>(IDC_ARROW));
        windowClass.hIcon = LoadIconW(NULL, reinterpret_cast<LPCWSTR>(IDI_APPLICATION));
        windowClass.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
        windowClass.lpszClassName = L"WiiSportsConfig";
        RegisterClassExW(&windowClass);

        const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
        RECT rect = {0, 0, Px(WIDTH), Px(HEIGHT)};
        AdjustWindowRectExForDpi(&rect, style, FALSE, WS_EX_CONTROLPARENT, mDpi);
        // On the screen of the game
        PortSettings settings;
        PortSettingsLoad(settings);
        long room[4];
        PortSettingsGetRoom(settings, room);
        const RECT work = {room[0], room[1], room[2], room[3]};
        const int width = rect.right - rect.left;
        const int height = rect.bottom - rect.top;
        CreateWindowExW(WS_EX_CONTROLPARENT, windowClass.lpszClassName, L"Wii Sports Native - Settings", style,
                        work.left + (work.right - work.left - width) / 2,
                        std::max(work.top, work.top + (work.bottom - work.top - height) / 2), width, height, NULL, NULL,
                        windowClass.hInstance, this);
        if (mWindow == NULL) {
            return 1;
        }
        if (!hidden) {
            ShowWindow(mWindow, SW_SHOWNORMAL);
        }
        SetTimer(mWindow, TIMER_REMOTE, 100, NULL);
        MSG message;
        while (GetMessageW(&message, NULL, 0, 0) > 0) {
            if (!IsDialogMessageW(mWindow, &message)) {
                TranslateMessage(&message);
                DispatchMessageW(&message);
            }
        }
        return mResult;
    }

private:
    // The numbers for places and sizes are for a screen with 100%
    int Px(int value) const {
        return MulDiv(value, mDpi, 96);
    }

    // Finds the object for the window
    static LRESULT CALLBACK OnMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
        Window* pThis = reinterpret_cast<Window*>(GetWindowLongPtrW(window, GWLP_USERDATA));
        if (message == WM_NCCREATE) {
            pThis = static_cast<Window*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
            pThis->mWindow = window;
            SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(pThis));
        }
        return pThis != NULL ? pThis->Handle(message, wParam, lParam)
                             : DefWindowProcW(window, message, wParam, lParam);
    }

    // Makes one control
    HWND Add(const wchar_t* pClass, const wchar_t* pText, DWORD style, int x, int y, int width, int height, int id = 0,
             HFONT font = NULL, DWORD exStyle = 0) {
        const HWND control = CreateWindowExW(exStyle, pClass, pText, WS_CHILD | WS_VISIBLE | style, Px(x), Px(y),
                                             Px(width), Px(height), mWindow,
                                             reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), NULL, NULL);
        SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(font != NULL ? font : mFont), FALSE);
        return control;
    }

    HFONT MakeFont(int size, int weight) {
        return CreateFontW(-Px(size), 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                           CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    }

    // A list to choose from, with its label
    HWND AddChoice(const wchar_t* pLabel, int y, int id) {
        Add(L"STATIC", pLabel, 0, 24, y + 4, 130, 20);
        return Add(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP | WS_VSCROLL, 160, y, 456, 300, id);
    }

    // All controls, with the settings of now
    void Create() {
        mFont = MakeFont(14, FW_NORMAL);
        mHeadFont = MakeFont(19, FW_SEMIBOLD);

        mHeads[0] = Add(L"STATIC", L"Picture", 0, 24, 16, 300, 28, 0, mHeadFont);
        mType = AddChoice(L"&Window", 54, ID_WINDOW);
        mScreen = AddChoice(L"&Screen", 88, ID_SCREEN);
        mAspect = AddChoice(L"&Aspect ratio", 122, ID_ASPECT);
        mSize = AddChoice(L"&Resolution", 156, ID_SIZE);
        mHint = Add(L"STATIC", L"", 0, 160, 186, 456, 38);
        mSmooth = Add(L"BUTTON", L"Anti-aliasing (smoother edges)", BS_AUTOCHECKBOX | WS_TABSTOP, 160, 228, 456, 24, ID_SMOOTH);

        mHeads[1] = Add(L"STATIC", L"Miis", 0, 24, 268, 300, 28, 0, mHeadFont);
        Add(L"STATIC", L"The game shows these Miis under \"Wii Console\" and keeps their records.", 0, 24, 298, 592, 20);
        mList = Add(WC_LISTVIEWW, L"Miis", LVS_REPORT | LVS_SHOWSELALWAYS | LVS_NOSORTHEADER | WS_TABSTOP, 24, 324, 420, 214, ID_LIST,
                    NULL, WS_EX_CLIENTEDGE);
        ListView_SetExtendedListViewStyle(mList, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
        const wchar_t* const COLUMNS[] = {L"Name", L"Creator", L"File"};
        const int WIDTHS[] = {140, 110, 145};
        for (int i = 0; i < 3; i++) {
            LVCOLUMNW column = {LVCF_TEXT | LVCF_WIDTH};
            column.pszText = const_cast<wchar_t*>(COLUMNS[i]);
            column.cx = Px(WIDTHS[i]);
            ListView_InsertColumn(mList, i, &column);
        }
        mAdd = Add(L"BUTTON", L"Add &files...", WS_TABSTOP, 460, 324, 156, 32, ID_ADD);
        mRemote = Add(L"BUTTON", L"&Copy from Wii Remote", WS_TABSTOP, 460, 364, 156, 32, ID_REMOTE);
        mRemove = Add(L"BUTTON", L"Re&move", WS_TABSTOP, 460, 404, 156, 32, ID_REMOVE);
        mRemoteHint = Add(L"STATIC", L"", 0, 460, 446, 156, 92);
        mStatus = Add(L"STATIC", L"", 0, 24, 546, 592, 34);
        mTerminal = Add(L"BUTTON", L"Open a &terminal with the game's\nmessages, to find errors", BS_AUTOCHECKBOX | BS_MULTILINE | BS_TOP | WS_TABSTOP,
                        24, 588, 272, 40, ID_TERMINAL);
        mLaunch = Add(L"BUTTON", L"&Launch", WS_TABSTOP | BS_DEFPUSHBUTTON, 316, 588, 180, 40, ID_LAUNCH, mHeadFont);
        Add(L"BUTTON", L"Close", WS_TABSTOP, 508, 588, 108, 40, ID_CLOSE);

        const wchar_t* const TYPES[] = {L"Window", L"Window without a frame", L"Full screen"};
        for (const wchar_t* pText : TYPES) {
            SendMessageW(mType, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(pText));
        }
        const wchar_t* const ASPECTS[] = {L"16:9 (widescreen)", L"4:3 (standard TV)", L"Stretch to the window"};
        for (const wchar_t* pText : ASPECTS) {
            SendMessageW(mAspect, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(pText));
        }

        PortSettingsLoad(mSettings);
        FillScreens();
        SendMessageW(mType, CB_SETCURSEL, mSettings.window, 0);
        SendMessageW(mAspect, CB_SETCURSEL, mSettings.aspect, 0);
        SendMessageW(mSmooth, BM_SETCHECK, mSettings.smooth ? BST_CHECKED : BST_UNCHECKED, 0);
        SendMessageW(mTerminal, BM_SETCHECK, mSettings.terminal ? BST_CHECKED : BST_UNCHECKED, 0);
        FillSizes();
        FillList();
        SetFocus(mType);
    }

    // Windows calls this for each screen
    static BOOL CALLBACK OnScreen(HMONITOR, HDC, RECT* pRect, LPARAM list) {
        reinterpret_cast<std::vector<RECT>*>(list)->push_back(*pRect);
        return TRUE;
    }

    // The list of screens, from left to right
    void FillScreens() {
        // The real places and sizes, also of screens with another scale
        const DPI_AWARENESS_CONTEXT old = SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        EnumDisplayMonitors(NULL, NULL, OnScreen, reinterpret_cast<LPARAM>(&mScreens));
        SetThreadDpiAwarenessContext(old);
        std::sort(mScreens.begin(), mScreens.end(), [](const RECT& rLeft, const RECT& rRight) {
            return rLeft.left != rRight.left ? rLeft.left < rRight.left : rLeft.top < rRight.top;
        });
        for (size_t i = 0; i < mScreens.size(); i++) {
            const RECT& rScreen = mScreens[i];
            const bool main = rScreen.left == 0 && rScreen.top == 0;
            wchar_t text[64];
            std::swprintf(text, 64, L"%d x %d%ls", static_cast<int>(rScreen.right - rScreen.left),
                          static_cast<int>(rScreen.bottom - rScreen.top), main ? L" (main screen)" : L"");
            if (mScreens.size() > 1) {
                std::swprintf(text, 64, L"%d from the left: %d x %d%ls", static_cast<int>(i + 1),
                              static_cast<int>(rScreen.right - rScreen.left),
                              static_cast<int>(rScreen.bottom - rScreen.top), main ? L" (main screen)" : L"");
            }
            SendMessageW(mScreen, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(text));
            if (main) {
                mScreenNo = i;
            }
        }
        for (size_t i = 0; i < mScreens.size(); i++) {
            if (mScreens[i].left == mSettings.screenX && mScreens[i].top == mSettings.screenY) {
                mScreenNo = i;
            }
        }
        SendMessageW(mScreen, CB_SETCURSEL, mScreenNo, 0);
    }

    // Of the chosen screen
    Size GetScreenSize() const {
        if (mScreens.empty()) {
            return {GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
        }
        const RECT& rScreen = mScreens[mScreenNo];
        return {static_cast<int>(rScreen.right - rScreen.left), static_cast<int>(rScreen.bottom - rScreen.top)};
    }

    // Full screen draws at any size, and a window has to fit on the screen
    void FillSizes() {
        const bool full = mSettings.window == PORT_WINDOW_FULLSCREEN;
        const Size* pSizes = mSettings.aspect == PORT_ASPECT_STD ? STD_SIZES : WIDE_SIZES;
        const int maxX = GetScreenSize().width;
        const int maxY = GetScreenSize().height;

        mSizes.clear();
        if (full) {
            mSizes.push_back({0, 0});
        }
        for (int i = 0; i < SIZE_NUM; i++) {
            if (full || (pSizes[i].width <= maxX && pSizes[i].height <= maxY)) {
                mSizes.push_back(pSizes[i]);
            }
        }

        SendMessageW(mSize, CB_RESETCONTENT, 0, 0);
        int chosen = -1;
        for (size_t i = 0; i < mSizes.size(); i++) {
            wchar_t text[64];
            if (mSizes[i].width == 0) {
                std::swprintf(text, 64, L"Same as the screen (%d x %d)", maxX, maxY);
            } else {
                std::swprintf(text, 64, L"%d x %d", mSizes[i].width, mSizes[i].height);
            }
            SendMessageW(mSize, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(text));
            if (mSizes[i].width == mSettings.width && mSizes[i].height == mSettings.height) {
                chosen = static_cast<int>(i);
            }
        }
        if (chosen < 0 && mSettings.width != 0) {
            // A size from the file that is not in the list
            mSizes.push_back({mSettings.width, mSettings.height});
            wchar_t text[64];
            std::swprintf(text, 64, L"%d x %d", mSettings.width, mSettings.height);
            chosen = static_cast<int>(SendMessageW(mSize, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(text)));
        }
        SendMessageW(mSize, CB_SETCURSEL, std::max(chosen, 0), 0);

        SetWindowTextW(mHint, full ? L"The game draws at this size, and the screen shows it full size. More than the "
                                     L"screen has makes edges smoother, but needs a faster graphics card."
                                   : mSettings.window == PORT_WINDOW_NORMAL
                                         ? L"Size of the window at the start. If you make it larger, the picture gets "
                                           L"sharper too."
                                         : L"Size of the window. The game draws at the same size.");
    }

    // Finds the size of the new list with the same height
    void Settle(bool typeChanged, bool aspectChanged) {
        const bool full = mSettings.window == PORT_WINDOW_FULLSCREEN;
        if (typeChanged && full) {
            mSettings.width = mSettings.height = 0;
        } else if (typeChanged && mSettings.width == 0) {
            mSettings.height = 720;
            aspectChanged = true;
        }
        if (mSettings.height != 0 && (aspectChanged || typeChanged)) {
            const Size* pSizes = mSettings.aspect == PORT_ASPECT_STD ? STD_SIZES : WIDE_SIZES;
            int best = 0;
            for (int i = 0; i < SIZE_NUM; i++) {
                const bool fits =
                    full || (pSizes[i].width <= GetScreenSize().width && pSizes[i].height <= GetScreenSize().height);
                if (fits && pSizes[i].height <= mSettings.height) {
                    best = i;
                }
            }
            mSettings.width = pSizes[best].width;
            mSettings.height = pSizes[best].height;
        }
    }

    // After a change of the picture settings: reads all of them and saves. "id" is the control that
    // changed
    void ChangePicture(int id) {
        const int type = static_cast<int>(SendMessageW(mType, CB_GETCURSEL, 0, 0));
        const int aspect = static_cast<int>(SendMessageW(mAspect, CB_GETCURSEL, 0, 0));
        const int size = static_cast<int>(SendMessageW(mSize, CB_GETCURSEL, 0, 0));
        const int screen = static_cast<int>(SendMessageW(mScreen, CB_GETCURSEL, 0, 0));
        if (type < 0 || aspect < 0 || size < 0 || screen < 0) {
            return;
        }
        mScreenNo = screen;
        mSettings.screenX = mScreens[screen].left;
        mSettings.screenY = mScreens[screen].top;
        const bool typeChanged = type != mSettings.window;
        const bool aspectChanged = aspect != mSettings.aspect;
        mSettings.window = type;
        mSettings.aspect = aspect;
        mSettings.smooth = SendMessageW(mSmooth, BM_GETCHECK, 0, 0) == BST_CHECKED;
        mSettings.terminal = SendMessageW(mTerminal, BM_GETCHECK, 0, 0) == BST_CHECKED;
        if (id == ID_SIZE) {
            mSettings.width = mSizes[size].width;
            mSettings.height = mSizes[size].height;
        } else if (id != ID_SMOOTH && id != ID_TERMINAL) {
            // A window may be too large for another screen
            Settle(typeChanged, aspectChanged || (id == ID_SCREEN && mSettings.window != PORT_WINDOW_FULLSCREEN));
            FillSizes();
        }
        Say(PortSettingsSave(mSettings) ? (mFirst ? L"Saved." : L"Saved. It counts from the next start of the game.")
                                        : L"Cannot write settings.ini in the folder of the game.");
    }

    // The line at the bottom
    void Say(const std::wstring& rText) {
        SetWindowTextW(mStatus, rText.c_str());
    }

    // A round picture in the color of the Mii
    void AddColor(HIMAGELIST list, COLORREF color) {
        const int size = Px(16);
        const HDC screen = GetDC(NULL);
        const HDC dc = CreateCompatibleDC(screen);
        const HBITMAP bitmap = CreateCompatibleBitmap(screen, size, size);
        const HGDIOBJ old = SelectObject(dc, bitmap);
        const RECT all = {0, 0, size, size};
        FillRect(dc, &all, GetSysColorBrush(COLOR_WINDOW));
        const HBRUSH brush = CreateSolidBrush(color);
        const HGDIOBJ oldBrush = SelectObject(dc, brush);
        const HPEN pen = CreatePen(PS_SOLID, 1, RGB(110, 110, 110));
        const HGDIOBJ oldPen = SelectObject(dc, pen);
        Ellipse(dc, 1, 1, size - 1, size - 1);
        SelectObject(dc, oldPen);
        SelectObject(dc, oldBrush);
        SelectObject(dc, old);
        DeleteObject(pen);
        DeleteObject(brush);
        ImageList_Add(list, bitmap, NULL);
        DeleteObject(bitmap);
        DeleteDC(dc);
        ReleaseDC(NULL, screen);
    }

    // Reads the folder again and shows its Miis
    void FillList() {
        mMiis = LoadMiis();
        ListView_DeleteAllItems(mList);
        const HIMAGELIST images =
            ImageList_Create(Px(16), Px(16), ILC_COLOR32, std::max<int>(1, static_cast<int>(mMiis.size())), 1);
        for (size_t i = 0; i < mMiis.size(); i++) {
            AddColor(images, GetColor(mMiis[i].data));
        }
        const HIMAGELIST old = ListView_SetImageList(mList, images, LVSIL_SMALL);
        if (old != NULL) {
            ImageList_Destroy(old);
        }
        for (size_t i = 0; i < mMiis.size(); i++) {
            std::wstring texts[] = {GetText(mMiis[i].data, MII_NAME), GetText(mMiis[i].data, MII_CREATOR),
                                    mMiis[i].file};
            LVITEMW item = {LVIF_TEXT | LVIF_IMAGE};
            item.iItem = static_cast<int>(i);
            item.iImage = static_cast<int>(i);
            item.pszText = &texts[0][0];
            ListView_InsertItem(mList, &item);
            for (int j = 1; j < 3; j++) {
                ListView_SetItemText(mList, item.iItem, j, &texts[j][0]);
            }
        }
        UpdateButtons();
    }

    // Which buttons work now. While a remote sends its Miis, most do not
    void UpdateButtons() {
        EnableWindow(mLaunch, !mCopying);
        EnableWindow(mAdd, !mCopying);
        EnableWindow(mRemote, mConnected && !mCopying);
        EnableWindow(mRemove, !mCopying && ListView_GetSelectedCount(mList) > 0);
    }

    // Adds the Miis of files and says what happened
    void AddFiles(const std::vector<std::wstring>& rPaths, const wchar_t* pNothing) {
        int counts[5] = {};
        int bad = 0;
        for (const std::wstring& rPath : rPaths) {
            const std::vector<Bytes> miis = Split(ReadAll(rPath));
            bad += miis.empty();
            for (const Bytes& rMii : miis) {
                counts[static_cast<int>(SaveMii(rMii))]++;
            }
        }
        FillList();

        std::wstring text;
        const auto add = [&](int count, const wchar_t* pOne, const wchar_t* pMore) {
            if (count > 0) {
                text += std::to_wstring(count) + (count == 1 ? pOne : pMore) + L" ";
            }
        };
        add(counts[0], L" Mii added.", L" Miis added.");
        add(counts[1], L" Mii changed.", L" Miis changed.");
        add(counts[2], L" Mii was there already.", L" Miis were there already.");
        add(counts[3], L" Mii has no room, 100 are the most.", L" Miis have no room, 100 are the most.");
        add(counts[4], L" Mii could not be written.", L" Miis could not be written.");
        if (bad > 0) {
            text += pNothing;
        }
        Say(text);
    }

    // The disc image that the game will find. See PortDiscOpen
    bool FindDisc() {
        wchar_t path[PORT_PATH_MAX] = L"";
        if (mHasDisc || PortSettingsFindDisc() || PortSettingsGetDisc(path)) {
            return true;
        }
        path[0] = L'\0';
        OPENFILENAMEW dialog = {sizeof(dialog)};
        dialog.hwndOwner = mWindow;
        dialog.lpstrFilter = L"Disc images (*.iso, *.rvz, *.wbfs, *.wia, *.ciso, *.gcz)\0*.iso;*.rvz;*.wbfs;*.wia;*.ciso;*.gcz\0"
                             L"All files\0*.*\0";
        dialog.lpstrFile = path;
        dialog.nMaxFile = PORT_PATH_MAX;
        dialog.lpstrTitle = L"Choose your disc image of Wii Sports (USA, Revision 1)";
        dialog.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR | OFN_HIDEREADONLY;
        if (!GetOpenFileNameW(&dialog)) {
            Say(L"The game needs your disc image of Wii Sports.");
            return false;
        }
        if (!PortSettingsSetDisc(path)) {
            Say(L"Cannot write settings.ini in the folder of the game.");
            return false;
        }
        return true;
    }

    // Saves, asks for the disc image if there is none, and starts the game. If the game itself
    // opened this window, it only has to end
    void Launch() {
        // Also without a change, or the game would show this window again
        if (!PortSettingsSave(mSettings)) {
            Say(L"Cannot write settings.ini in the folder of the game.");
            return;
        }
        if (!FindDisc()) {
            return;
        }
        // The game goes on with the remotes that are connected
        if (mProcess != NULL) {
            SetEvent(mKeep);
            // It lets go of the remotes at once. Its search ends later, and the game waits for that
            WaitForSingleObject(mProcess, 1000);
        }
        AllowSetForegroundWindow(ASFW_ANY);
        if (mFirst) {
            mResult = PORT_SETTINGS_LAUNCH;
        } else {
            const std::wstring program = GetProgramPath(L"wii-sports.exe");
            const std::wstring folder = GetProgramPath(L"");
            std::wstring command = L"\"" + program + L"\" --remotes" + (mHidden ? L" --hidden" : L"");
            STARTUPINFOW startup = {sizeof(startup)};
            PROCESS_INFORMATION process;
            if (!CreateProcessW(program.c_str(), &command[0], NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, folder.c_str(),
                                &startup, &process)) {
                Say(L"Cannot start wii-sports.exe.");
                return;
            }
            CloseHandle(process.hThread);
            CloseHandle(process.hProcess);
        }
        DestroyWindow(mWindow);
    }

    // Asks for files with Miis
    void ChooseFiles() {
        std::vector<wchar_t> buffer(32768);
        OPENFILENAMEW dialog = {sizeof(dialog)};
        dialog.hwndOwner = mWindow;
        dialog.lpstrFilter = L"Miis of a Wii (*.mii, *.mae, *.rcd, *.rsd, RFL_DB.dat)\0*.mii;*.mae;*.rcd;*.rsd;RFL_DB.dat\0"
                             L"All files\0*.*\0";
        dialog.lpstrFile = buffer.data();
        dialog.nMaxFile = static_cast<DWORD>(buffer.size());
        dialog.lpstrTitle = L"Add Miis";
        dialog.Flags = OFN_EXPLORER | OFN_ALLOWMULTISELECT | OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR | OFN_HIDEREADONLY;
        if (!GetOpenFileNameW(&dialog)) {
            if (CommDlgExtendedError() == FNERR_BUFFERTOOSMALL) {
                Say(L"Too many files at once. Choose fewer.");
            }
            return;
        }
        // One path, or a folder and then the names
        std::vector<std::wstring> paths;
        const std::wstring first = buffer.data();
        for (const wchar_t* p = buffer.data() + first.size() + 1; *p != L'\0'; p += std::wcslen(p) + 1) {
            paths.push_back(first + L"\\" + p);
        }
        if (paths.empty()) {
            paths.push_back(first);
        }
        AddFiles(paths, L"Some files have no Mii of a Wii. Miis of a Wii U, 3DS or Switch do not work.");
    }

    // Moves the files of the chosen Miis to the Recycle Bin, after a question
    void Remove() {
        std::vector<std::wstring> files;
        std::wstring names;
        int num = 0;
        for (int i = -1; (i = ListView_GetNextItem(mList, i, LVNI_SELECTED)) >= 0;) {
            if (std::find(files.begin(), files.end(), mMiis[i].file) != files.end()) {
                continue;
            }
            files.push_back(mMiis[i].file);
            num += mMiis[i].count;
            if (files.size() <= 8) {
                names += L"\n    " + (mMiis[i].count == 1 ? GetText(mMiis[i].data, MII_NAME)
                                                             : mMiis[i].file + L", with " +
                                                                   std::to_wstring(mMiis[i].count) + L" Miis");
            } else if (files.size() == 9) {
                names += L"\n    ...";
            }
        }
        if (files.empty()) {
            return;
        }
        const std::wstring question = L"Remove from the game?\n" + names +
                                      L"\n\nThe files go to the Recycle Bin. At its next start, the game deletes the "
                                      L"records of these Miis for good.";
        if (MessageBoxW(mWindow, question.c_str(), L"Remove Miis", MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2) != IDOK) {
            return;
        }

        std::wstring list;
        for (const std::wstring& rFile : files) {
            list += GetProgramPath(L"miis\\") + rFile + L'\0';
        }
        list += L'\0';
        SHFILEOPSTRUCTW operation = {mWindow, FO_DELETE, list.c_str()};
        operation.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT;
        const bool done = SHFileOperationW(&operation) == 0 && !operation.fAnyOperationsAborted;
        FillList();
        Say(!done ? L"Could not remove all of them." : num == 1 ? L"1 Mii removed." : std::to_wstring(num) + L" Miis removed.");
    }

    /**************************************************************************
     * Wii Remote. The game connects it, without a window, and prints a word for each
     * step. It ends the connection when this program ends
     **************************************************************************/
    void StartRemote() {
        mNextStart = GetTickCount64() + 3000;
        const HANDLE game = OpenMutexW(SYNCHRONIZE, FALSE, L"Local\\WiiSportsNativeGame");
        if (game != NULL) {
            CloseHandle(game);
            SetHint(L"The game is running. Close it to connect a Wii Remote here.");
            return;
        }
        const std::wstring program = GetProgramPath(L"wii-sports.exe");
        wchar_t folder[MAX_PATH];
        if (GetFileAttributesW(program.c_str()) == INVALID_FILE_ATTRIBUTES || !GetTempPathW(MAX_PATH, folder)) {
            SetHint(L"wii-sports.exe is not in this folder.");
            return;
        }
        mFile = std::wstring(folder) + L"wii-sports-remote.bin";

        SECURITY_ATTRIBUTES security = {sizeof(security), NULL, TRUE};
        HANDLE write;
        if (!CreatePipe(&mPipe, &write, &security, 0)) {
            return;
        }
        SetHandleInformation(mPipe, HANDLE_FLAG_INHERIT, 0);
        // The game opens them too
        mCopy = CreateEventW(NULL, FALSE, FALSE, L"Local\\WiiSportsNativeCopyMiis");
        mKeep = CreateEventW(NULL, TRUE, FALSE, L"Local\\WiiSportsNativeKeepRemotes");
        ResetEvent(mCopy);
        ResetEvent(mKeep);

        STARTUPINFOW startup = {sizeof(startup)};
        startup.dwFlags = STARTF_USESTDHANDLES;
        startup.hStdOutput = write;
        PROCESS_INFORMATION process;
        std::wstring command = L"\"" + program + L"\" --wait-remotes wii-sports-remote.bin " +
                               std::to_wstring(GetCurrentProcessId());
        const BOOL started = CreateProcessW(program.c_str(), &command[0], NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL,
                                            folder, &startup, &process);
        CloseHandle(write);
        if (!started) {
            CloseRemote();
            SetHint(L"Cannot start wii-sports.exe.");
            return;
        }
        CloseHandle(process.hThread);
        mProcess = process.hProcess;
        mLine.clear();
    }

    // The program that connects the remote has ended
    void CloseRemote() {
        for (HANDLE* pHandle : {&mPipe, &mCopy, &mKeep, &mProcess}) {
            if (*pHandle != NULL) {
                CloseHandle(*pHandle);
                *pHandle = NULL;
            }
        }
        if (mCopying) {
            Say(L"The Wii Remote did not send its Miis. Try again.");
        }
        mConnected = false;
        mCopying = false;
        UpdateButtons();
    }

    // Reads what that program says, one word in each line
    void ReadRemote() {
        const bool ended = WaitForSingleObject(mProcess, 0) == WAIT_OBJECT_0;
        DWORD size;
        while (PeekNamedPipe(mPipe, NULL, 0, NULL, &size, NULL) && size > 0) {
            char text[256];
            if (!ReadFile(mPipe, text, std::min<DWORD>(size, sizeof(text)), &size, NULL)) {
                break;
            }
            for (DWORD i = 0; i < size; i++) {
                if (text[i] == '\n') {
                    OnStep(mLine);
                    mLine.clear();
                } else if (text[i] != '\r') {
                    mLine += text[i];
                }
            }
        }
        if (ended) {
            CloseRemote();
            SetHint(L"");
        }
    }

    // The line about the Wii Remote
    void SetHint(const wchar_t* pText) {
        // Without a change it would flicker
        if (mRemoteText != pText) {
            mRemoteText = pText;
            SetWindowTextW(mRemoteHint, pText);
        }
    }

    // Does what a word of that program means
    void OnStep(const std::string& rWord) {
        const wchar_t* const CONNECT = L"To connect a Wii Remote, hold 1 and 2 on it.";
        if (rWord == "connected" || rWord == "gone") {
            mConnected = rWord == "connected";
            SetHint(mConnected ? L"Wii Remote connected." : CONNECT);
            UpdateButtons();
        } else if (rWord == "done" || rWord == "failed") {
            const std::vector<Bytes> miis = rWord == "done" ? Split(ReadAll(mFile)) : std::vector<Bytes>();
            mCopying = false;
            UpdateButtons();
            if (rWord == "failed") {
                Say(L"The Wii Remote did not send its Miis. Try again.");
            } else if (miis.empty()) {
                Say(L"There are no Miis on this Wii Remote.");
            } else {
                AddFiles({mFile}, L"");
            }
            DeleteFileW(mFile.c_str());
        } else if (!mConnected) {
            // Later the search only goes on for more remotes
            const struct {
                const char* pWord;
                const wchar_t* pText;
            } STEPS[] = {
                {"search", CONNECT},
                {"no-bluetooth", L"Bluetooth is off, or this PC has none. A DolphinBar works without it."},
                {"found", L"Found a Wii Remote. Keep holding 1 and 2..."},
                {"again", L"Trying again. Keep holding 1 and 2..."},
                {"paired", L"Paired. Connecting..."},
            };
            for (const auto& rStep : STEPS) {
                if (rWord == rStep.pWord) {
                    SetHint(rStep.pText);
                }
            }
        }
    }

    // The button that copies the Miis of the remote. OnStep gets the answer
    void PressRemote() {
        if (mConnected && !mCopying) {
            mCopying = true;
            DeleteFileW(mFile.c_str());
            SetEvent(mCopy);
            UpdateButtons();
            Say(L"Reading the Miis...");
        }
    }

    // All messages of the window
    LRESULT Handle(UINT message, WPARAM wParam, LPARAM lParam) {
        switch (message) {
        case WM_CREATE:
            Create();
            return 0;
        case WM_COMMAND:
            switch (LOWORD(wParam)) {
            case ID_WINDOW:
            case ID_ASPECT:
            case ID_SCREEN:
            case ID_SIZE:
                if (HIWORD(wParam) == CBN_SELCHANGE) {
                    ChangePicture(LOWORD(wParam));
                }
                break;
            case ID_SMOOTH:
            case ID_TERMINAL:
                ChangePicture(LOWORD(wParam));
                break;
            case ID_ADD:
                ChooseFiles();
                break;
            case ID_REMOTE:
                PressRemote();
                break;
            case ID_REMOVE:
                Remove();
                break;
            case ID_LAUNCH:
                Launch();
                break;
            case ID_CLOSE:
            case IDCANCEL:
                PostMessageW(mWindow, WM_CLOSE, 0, 0);
                break;
            }
            return 0;
        case WM_NOTIFY: {
            const NMHDR* pHeader = reinterpret_cast<NMHDR*>(lParam);
            if (pHeader->idFrom == ID_LIST && pHeader->code == LVN_ITEMCHANGED) {
                UpdateButtons();
            } else if (pHeader->idFrom == ID_LIST && pHeader->code == LVN_KEYDOWN &&
                       reinterpret_cast<NMLVKEYDOWN*>(lParam)->wVKey == VK_DELETE && !mCopying) {
                Remove();
            }
            return 0;
        }
        case WM_COPYDATA: {
            // Paths with a line break between them, for tests
            const COPYDATASTRUCT* pData = reinterpret_cast<COPYDATASTRUCT*>(lParam);
            const std::wstring text(static_cast<const wchar_t*>(pData->lpData), pData->cbData / sizeof(wchar_t));
            std::vector<std::wstring> paths;
            for (size_t start = 0, end; start < text.size(); start = end + 1) {
                end = std::min(text.find(L'\n', start), text.size());
                paths.push_back(text.substr(start, end - start));
            }
            AddFiles(paths, L"Some files have no Mii of a Wii. Miis of a Wii U, 3DS or Switch do not work.");
            return TRUE;
        }
        case WM_TIMER:
            if (mProcess != NULL) {
                ReadRemote();
            } else if (GetTickCount64() >= mNextStart) {
                StartRemote();
            }
            return 0;
        case WM_CTLCOLORSTATIC: {
            const HDC dc = reinterpret_cast<HDC>(wParam);
            const HWND control = reinterpret_cast<HWND>(lParam);
            const bool head = control == mHeads[0] || control == mHeads[1];
            SetTextColor(dc, head ? BLUE : GetSysColor(COLOR_WINDOWTEXT));
            SetBkColor(dc, GetSysColor(COLOR_WINDOW));
            return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_WINDOW));
        }
        case WM_CLOSE:
            DestroyWindow(mWindow);
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        }
        return DefWindowProcW(mWindow, message, wParam, lParam);
    }

    HWND mWindow = NULL;
    HWND mHeads[2] = {};
    HWND mType = NULL;
    HWND mScreen = NULL;
    HWND mAspect = NULL;
    HWND mSize = NULL;
    HWND mHint = NULL;
    HWND mSmooth = NULL;
    HWND mList = NULL;
    HWND mAdd = NULL;
    HWND mRemote = NULL;
    HWND mRemove = NULL;
    HWND mStatus = NULL;
    HWND mLaunch = NULL;
    HWND mTerminal = NULL;
    HWND mRemoteHint = NULL;
    HFONT mFont = NULL;
    HFONT mHeadFont = NULL;
    int mDpi = 96;

    bool mHidden = false;
    bool mFirst = false;
    bool mHasDisc = false;
    int mResult = 0;
    PortSettings mSettings;
    std::vector<RECT> mScreens;
    size_t mScreenNo = 0;
    std::vector<Size> mSizes;
    std::vector<Mii> mMiis;

    HANDLE mProcess = NULL; // The game, which connects the remotes
    ULONGLONG mNextStart = 0;
    bool mConnected = false;
    bool mCopying = false;
    std::wstring mRemoteText;
    HANDLE mPipe = NULL;
    HANDLE mCopy = NULL;
    HANDLE mKeep = NULL;
    std::wstring mFile;
    std::string mLine;
};

} // namespace

// The terminal closes with the game. After an error, its text is in error.txt next to the program
int Hold(DWORD game) {
    const HANDLE process = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, game);
    if (process == NULL || !AttachConsole(game)) {
        return 1;
    }
    WaitForSingleObject(process, INFINITE);
    DWORD result = 0;
    GetExitCodeProcess(process, &result);
    if (result == 0) {
        return 0;
    }
    const HANDLE output = CreateFileW(L"CONOUT$", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    CONSOLE_SCREEN_BUFFER_INFO info;
    const std::wstring path = GetProgramPath(L"error.txt");
    std::FILE* pFile = GetConsoleScreenBufferInfo(output, &info) ? _wfopen(path.c_str(), L"wb") : NULL;
    if (pFile == NULL) {
        return 1;
    }
    std::fprintf(pFile, "The game stopped with the error 0x%lX. The last messages:\r\n\r\n", result);
    std::vector<wchar_t> line(info.dwSize.X);
    std::vector<char> text(line.size() * 3);
    for (SHORT y = 0; y <= info.dwCursorPosition.Y; y++) {
        DWORD size = 0;
        ReadConsoleOutputCharacterW(output, line.data(), static_cast<DWORD>(line.size()), {0, y}, &size);
        while (size != 0 && line[size - 1] == L' ') {
            size--;
        }
        const int length = size == 0 ? 0 : WideCharToMultiByte(CP_UTF8, 0, line.data(), size, text.data(), static_cast<int>(text.size()), NULL, NULL);
        std::fwrite(text.data(), 1, length, pFile);
        std::fputs("\r\n", pFile);
    }
    std::fclose(pFile);
    return 0;
}

// --hidden shows no window, for tests. The game uses the other two, see PortSettingsShow
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR pArguments, int) {
    if (const wchar_t* pHold = std::wcsstr(pArguments, L"--hold ")) {
        return Hold(std::wcstoul(pHold + 7, NULL, 10));
    }
    Window window;
    return window.Run(std::wcsstr(pArguments, L"--hidden") != NULL, std::wcsstr(pArguments, L"--first") != NULL,
                      std::wcsstr(pArguments, L"--has-disc") != NULL);
}
