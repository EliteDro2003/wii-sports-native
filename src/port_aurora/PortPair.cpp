#include "PortPair.hpp"

#include <port/PortAurora.h>

#include <windows.h>

#include <bluetoothapis.h>
#include <bthioctl.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <iterator>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

#pragma comment(lib, "bthprops.lib")

/**
 * Pairs a Wii Remote with Windows, so that it finds the PC again later.
 *
 * After its red button, a remote wants the Bluetooth address of the PC as the
 * code, last byte first. It remembers the PC then. While 1 and 2 are held, it wants
 * its own address and does not remember the PC. These are six bytes and not letters,
 * so nobody can type them into the window of Windows. The game cannot see which way
 * was used, so it tries both.
 *
 * All of this runs in a program of its own (--pair-helper). On 2026-12-27 the PC crashed,
 * because a program ended while it sent the code: Windows then cancels the request, and its
 * driver BTHport.sys cannot do that. The helper has no window and no terminal, and ends only
 * between two requests, also if the game crashes or somebody ends it.
 */

namespace {

using Clock = std::chrono::steady_clock;

// For the terminal, with the seconds since the start. Never with an address, because
// people send these lines to others
class Journal {
public:
    // One line in the terminal, with the time since the start
    void Write(const char* pFormat, ...) const {
        char text[256];
        std::va_list args;
        va_start(args, pFormat);
        std::vsnprintf(text, sizeof(text), pFormat, args);
        va_end(args);
        std::fprintf(stderr, "[pairing %6.1f s] %s\n", GetSeconds(mStart), text);
    }

    static double GetSeconds(Clock::time_point since) {
        return std::chrono::duration<double>(Clock::now() - since).count();
    }

    // The number of an error of Windows, and its text
    static std::string GetError(DWORD error) {
        return error == ERROR_SUCCESS ? "done"
                                      : "error " + std::to_string(error) + ", " +
                                            std::system_category().message(static_cast<int>(error));
    }

private:
    const Clock::time_point mStart = Clock::now();
};

const DWORD TURN_TIME = 4300; // Longer than a search. Windows ends a program 5 seconds after its terminal

std::atomic<bool> sHelping = false; // The helper runs, and turns the remotes off if we end

/**
 * Only one thread of all our programs may search, pair, remove or disconnect at a time
 */
class Turn {
public:
    /**
     * @param time How long to wait for the turn, in milliseconds
     */
    explicit Turn(DWORD time) {
        // Nobody waits for a program that ended with it
        const DWORD result = WaitForSingleObject(GetMutex(), time);
        mMine = result == WAIT_OBJECT_0 || result == WAIT_ABANDONED;
    }

    ~Turn() {
        if (mMine) {
            ReleaseMutex(GetMutex());
        }
    }

    Turn(const Turn&) = delete;
    Turn& operator=(const Turn&) = delete;

    // False if somebody else still uses Bluetooth. Then change nothing
    bool IsMine() const {
        return mMine;
    }

private:
    // All programs of the port share it
    static HANDLE GetMutex() {
        static const HANDLE mutex = CreateMutexW(nullptr, FALSE, L"Local\\WiiSportsNativeBluetooth");
        return mutex;
    }

    bool mMine;
};

// What the callback needs to answer when the remote asks for its code
struct Request {
    // Not the handle that pairs. Windows does one thing at a time with a handle, so
    // the code would wait for the pairing, and the pairing for the code
    HANDLE radio;
    BLUETOOTH_ADDRESS code;
    const Journal& journal;
    std::atomic<int> active = 0; // Codes on their way
};

// The Bluetooth of the PC, or nullptr. The caller closes it
HANDLE OpenRadio() {
    BLUETOOTH_FIND_RADIO_PARAMS params = {sizeof(params)};
    HANDLE radio = nullptr;
    const HBLUETOOTH_RADIO_FIND find = BluetoothFindFirstRadio(&params, &radio);
    if (find != nullptr) {
        BluetoothFindRadioClose(find);
    }
    return radio;
}

// The name also fits to the newer ones, which have "-TR" at its end
bool IsRemote(const BLUETOOTH_DEVICE_INFO& rInfo) {
    return std::wcsncmp(rInfo.szName, L"Nintendo RVL-CNT-01", 19) == 0;
}

// Windows calls this on a thread of its own
BOOL CALLBACK SendCode(LPVOID pParam, PBLUETOOTH_AUTHENTICATION_CALLBACK_PARAMS pParams) {
    Request& rRequest = *static_cast<Request*>(pParam);
    rRequest.active++;

    BLUETOOTH_AUTHENTICATE_RESPONSE response = {};
    response.bthAddressRemote = pParams->deviceInfo.Address;
    response.authMethod = pParams->authenticationMethod;
    if (pParams->authenticationMethod == BLUETOOTH_AUTHENTICATION_METHOD_LEGACY) {
        std::memcpy(response.pinInfo.pin, rRequest.code.rgBytes, 6);
        response.pinInfo.pinLength = 6;
    }
    const DWORD error = BluetoothSendAuthenticationResponseEx(rRequest.radio, &response);
    rRequest.journal.Write("the remote asks for the code (way %d), sent: %s", pParams->authenticationMethod,
                           Journal::GetError(error).c_str());
    rRequest.active--;
    return TRUE;
}

// Calls func for each remote that Windows knows. With search it also looks for new ones, which
// takes about 4 seconds
template <typename Func> void ForRemotes(HANDLE radio, bool search, Func func) {
    BLUETOOTH_DEVICE_SEARCH_PARAMS params = {};
    params.dwSize = sizeof(params);
    params.fReturnAuthenticated = TRUE;
    params.fReturnRemembered = TRUE;
    params.fReturnConnected = TRUE;
    params.fReturnUnknown = search;
    params.fIssueInquiry = search;
    params.cTimeoutMultiplier = 3; // About 4 seconds
    params.hRadio = radio;

    BLUETOOTH_DEVICE_INFO info = {};
    info.dwSize = sizeof(info);
    const HBLUETOOTH_DEVICE_FIND find = BluetoothFindFirstDevice(&params, &info);
    if (find == nullptr) {
        return;
    }
    do {
        if (info.szName[0] == L'\0') {
            BluetoothGetDeviceInfo(radio, &info);
        }
        if (IsRemote(info)) {
            func(info);
        }
    } while (BluetoothFindNextDevice(find, &info));
    BluetoothFindDeviceClose(find);
}

// Whether the search that began at this time has found it
bool IsSeenSince(const BLUETOOTH_DEVICE_INFO& rInfo, const FILETIME& rStart) {
    FILETIME seen;
    return SystemTimeToFileTime(&rInfo.stLastSeen, &seen) && CompareFileTime(&seen, &rStart) >= 0;
}

// Pairs with one code, and returns the error of Windows. The callback SendCode sends the code
DWORD Pair(HANDLE radio, BLUETOOTH_DEVICE_INFO& rInfo, const BLUETOOTH_ADDRESS& rCode, const Journal& rJournal) {
    Request request = {OpenRadio(), rCode, rJournal};
    HBLUETOOTH_AUTHENTICATION_REGISTRATION registration = nullptr;
    DWORD error = BluetoothRegisterForAuthenticationEx(&rInfo, &registration, SendCode, &request);
    if (error == ERROR_SUCCESS) {
        error = BluetoothAuthenticateDeviceEx(nullptr, radio, &rInfo, nullptr, MITMProtectionNotRequired);
        BluetoothUnregisterAuthentication(registration);
        // It can end before the code is through. Nobody may close anything until then
        while (request.active != 0) {
            Sleep(10);
        }
    }
    CloseHandle(request.radio);
    if (error != ERROR_SUCCESS) {
        return error;
    }

    // Turns it into an input device
    const GUID service = HumanInterfaceDeviceServiceClass_UUID;
    error = BluetoothSetServiceState(radio, &rInfo, &service, BLUETOOTH_SERVICE_ENABLE);
    rJournal.Write("code accepted, make it an input device: %s", Journal::GetError(error).c_str());
    return error;
}

// Windows needs a moment to forget a remote. Do not pair it again before that
void WaitForgotten(HANDLE radio, const BLUETOOTH_ADDRESS& rAddress) {
    for (int i = 0; i < 20; i++) {
        BLUETOOTH_DEVICE_INFO info = {};
        info.dwSize = sizeof(info);
        info.Address = rAddress;
        if (BluetoothGetDeviceInfo(radio, &info) != ERROR_SUCCESS || (!info.fRemembered && !info.fAuthenticated)) {
            break;
        }
        Sleep(50);
    }
    Sleep(200);
}

// Ends the program itself. Windows would run destructors while threads still use
// their objects
BOOL WINAPI OnConsoleEnd(DWORD) {
    if (!sHelping) {
        PortPairDisconnect();
    }
    std::fflush(nullptr);
    TerminateProcess(GetCurrentProcess(), static_cast<UINT>(STATUS_CONTROL_C_EXIT));
    return TRUE;
}

// In the helper
void PairHere(const std::function<bool()>& isDone,
                     const std::function<void(PortPairStep step, unsigned long error)>& report) {
    const Journal journal;
    report(PortPairStep::Search, 0);
    // Another program of ours may still be at it
    const auto waitTurn = [&](auto func) {
        while (!isDone()) {
            const Turn turn(100);
            if (turn.IsMine()) {
                func();
                return;
            }
        }
    };

    const HANDLE radio = OpenRadio();
    if (radio == nullptr) {
        journal.Write("no Bluetooth, or it is off");
        report(PortPairStep::NoBluetooth, 0);
        return;
    }
    BLUETOOTH_RADIO_INFO host = {};
    host.dwSize = sizeof(host);
    BluetoothGetRadioInfo(radio, &host);

    // An entry without a code stands in the way. It could not connect again anyway
    waitTurn([&] { ForRemotes(radio, false, [&](const BLUETOOTH_DEVICE_INFO& rInfo) {
        journal.Write("Windows knows a remote: %s, %s", rInfo.fAuthenticated ? "paired" : "without a code",
                      rInfo.fConnected ? "connected" : "not connected");
        if (!rInfo.fAuthenticated && !rInfo.fConnected) {
            const DWORD error = BluetoothRemoveDevice(&rInfo.Address);
            journal.Write("remove that entry: %s", Journal::GetError(error).c_str());
        }
    }); });

    // Windows needs a moment until a new remote counts as connected
    BLUETOOTH_ADDRESS last = {};
    Clock::time_point lastTime;

    bool useHost = false;
    int search = 0;
    const auto findAndPair = [&] {
        const Clock::time_point searchTime = Clock::now();
        int num = 0;
        search++;
        FILETIME start;
        GetSystemTimeAsFileTime(&start);
        ForRemotes(radio, true, [&](BLUETOOTH_DEVICE_INFO& rInfo) {
            const bool seen = IsSeenSince(rInfo, start);
            num++;
            journal.Write("search %d, %.1f s: a remote, %s, %s, %s", search, Journal::GetSeconds(searchTime),
                          seen ? "answers" : "does not answer", rInfo.fAuthenticated ? "paired" : "not paired",
                          rInfo.fConnected ? "connected" : "not connected");
            if (isDone() || rInfo.fConnected ||
                (rInfo.Address.ullLong == last.ullLong && Clock::now() - lastTime < std::chrono::seconds(20))) {
                return;
            }
            const bool old = rInfo.fAuthenticated;
            if (old) {
                if (!seen) {
                    return;
                }
                // Paired before, and wants to be paired again. At once, because a remote
                // waits only 20 seconds, and the next search takes 4 of them
                const DWORD error = BluetoothRemoveDevice(&rInfo.Address);
                journal.Write("remove its old pairing: %s", Journal::GetError(error).c_str());
                rInfo.fAuthenticated = FALSE;
                rInfo.fRemembered = FALSE;
                WaitForgotten(radio, rInfo.Address);
                if (isDone()) {
                    return;
                }
            }
            report(PortPairStep::Found, 0);
            journal.Write("pair with the code for %s", useHost ? "the red button" : "1 and 2");
            const Clock::time_point pairTime = Clock::now();
            const DWORD error = Pair(radio, rInfo, useHost ? host.address : rInfo.Address, journal);
            journal.Write("pairing took %.1f s: %s", Journal::GetSeconds(pairTime), Journal::GetError(error).c_str());
            if (error == ERROR_SUCCESS) {
                last = rInfo.Address;
                lastTime = Clock::now();
                report(useHost ? PortPairStep::Forever : PortPairStep::Once, 0);
                useHost = false;
            } else {
                // Without an answer of the remote, this says nothing about the code
                if (!old || error == ERROR_NOT_AUTHENTICATED) {
                    useHost = !useHost;
                }
                report(PortPairStep::Again, error);
            }
        });
        if (num == 0) {
            journal.Write("search %d, %.1f s: no remote", search, Journal::GetSeconds(searchTime));
        }
    };
    while (!isDone()) {
        waitTurn(findAndPair);
    }
    journal.Write("end of the search");
    CloseHandle(radio);
}

// The program that pairs, seen from the one that shows the window
struct Helper {
    HANDLE process = nullptr;
    HANDLE input = nullptr;  // We write there. Closed, it says that we are gone
    HANDLE output = nullptr; // We read there
};

// Starts this same program with --pair-helper, without a window
bool StartHelper(Helper* pHelper) {
    SECURITY_ATTRIBUTES inherit = {sizeof(inherit), nullptr, TRUE};
    HANDLE theirInput = nullptr;
    HANDLE theirOutput = nullptr;
    if (!CreatePipe(&theirInput, &pHelper->input, &inherit, 0)) {
        return false;
    }
    if (!CreatePipe(&pHelper->output, &theirOutput, &inherit, 0)) {
        CloseHandle(theirInput);
        CloseHandle(pHelper->input);
        return false;
    }
    // Our ends stay with us, or the helper would never see that we are gone
    SetHandleInformation(pHelper->input, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(pHelper->output, HANDLE_FLAG_INHERIT, 0);

    wchar_t path[MAX_PATH * 4];
    const DWORD length = GetModuleFileNameW(nullptr, path, static_cast<DWORD>(std::size(path)));
    std::wstring command = L"\"" + std::wstring(path, length) + L"\" --pair-helper";
    STARTUPINFOEXW startup = {};
    startup.StartupInfo.cb = sizeof(startup);
    startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    startup.StartupInfo.hStdInput = theirInput;
    startup.StartupInfo.hStdOutput = theirOutput;
    startup.StartupInfo.hStdError = theirOutput;
    // Only these two. The settings program waits for the end of a pipe of ours
    HANDLE handles[] = {theirInput, theirOutput};
    SIZE_T size = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
    std::vector<BYTE> list(size);
    startup.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(list.data());
    PROCESS_INFORMATION process = {};
    bool started = false;
    if (InitializeProcThreadAttributeList(startup.lpAttributeList, 1, 0, &size)) {
        started = UpdateProcThreadAttribute(startup.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, handles,
                                            sizeof(handles), nullptr, nullptr) &&
                  CreateProcessW(path, &command[0], nullptr, nullptr, TRUE,
                                 CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT, nullptr, nullptr,
                                 &startup.StartupInfo, &process);
        DeleteProcThreadAttributeList(startup.lpAttributeList);
    }
    CloseHandle(theirInput);
    CloseHandle(theirOutput);
    if (!started) {
        CloseHandle(pHelper->input);
        CloseHandle(pHelper->output);
        return false;
    }
    CloseHandle(process.hThread);
    pHelper->process = process.hProcess;
    return true;
}

} // namespace

void PortPairRemotes(const std::function<bool()>& isDone,
                     const std::function<void(PortPairStep step, unsigned long error)>& report) {
    Helper helper;
    if (!StartHelper(&helper)) {
        std::fprintf(stderr, "Pairing: cannot start the helper, error %lu\n", GetLastError());
        report(PortPairStep::NoBluetooth, 0);
        return;
    }
    sHelping = true;

    // Its lines are steps ("@2 0") and messages for the terminal
    std::string text;
    ULONGLONG asked = 0;
    for (;;) {
        DWORD size = 0;
        const bool open = PeekNamedPipe(helper.output, nullptr, 0, nullptr, &size, nullptr);
        if (size != 0) {
            char data[512];
            if (ReadFile(helper.output, data, std::min<DWORD>(size, sizeof(data)), &size, nullptr)) {
                text.append(data, size);
            }
            for (size_t end; (end = text.find('\n')) != std::string::npos; text.erase(0, end + 1)) {
                std::string line = text.substr(0, end);
                if (!line.empty() && line.back() == '\r') {
                    line.pop_back();
                }
                int step;
                unsigned long error;
                if (std::sscanf(line.c_str(), "@%d %lu", &step, &error) == 2) {
                    report(static_cast<PortPairStep>(step), error);
                } else {
                    std::fprintf(stderr, "%s\n", line.c_str());
                }
            }
            continue;
        }
        if (!open) {
            break;
        }
        if (asked == 0 && isDone()) {
            asked = GetTickCount64();
            DWORD written;
            WriteFile(helper.input, "q", 1, &written, nullptr);
        }
        if (asked != 0 && GetTickCount64() - asked > 6000) {
            break; // It ends by itself, after its last request
        }
        Sleep(10);
    }
    sHelping = false;
    CloseHandle(helper.input);
    CloseHandle(helper.output);
    CloseHandle(helper.process);
}

void PortPairDisconnect() {
    const Turn turn(TURN_TIME);
    if (!turn.IsMine()) {
        std::fprintf(stderr, "Wii Remote: Windows is still pairing, so the remote stays on\n");
        return;
    }
    // Windows says for a while that they are connected. Once is enough
    static std::vector<ULONGLONG> sDone;
    const HANDLE radio = OpenRadio();
    if (radio == nullptr) {
        return;
    }
    ForRemotes(radio, false, [&](const BLUETOOTH_DEVICE_INFO& rInfo) {
        if (rInfo.fConnected && std::find(sDone.begin(), sDone.end(), rInfo.Address.ullLong) == sDone.end()) {
            BLUETOOTH_ADDRESS address = rInfo.Address;
            sDone.push_back(address.ullLong);
            DWORD size;
            DeviceIoControl(radio, IOCTL_BTH_DISCONNECT_DEVICE, &address.ullLong, sizeof(address.ullLong), nullptr, 0,
                            &size, nullptr);
        }
    });
    CloseHandle(radio);
}

void PortPairDisconnectAtEnd() {
    SetConsoleCtrlHandler(OnConsoleEnd, TRUE);
}

extern "C" {

void PortAuroraPairHelper(void) {
    const HANDLE input = GetStdHandle(STD_INPUT_HANDLE);
    static std::atomic<bool> sDone = false;
    static std::atomic<bool> sAsked = false;
    std::thread([input] {
        char letter;
        DWORD size;
        if (ReadFile(input, &letter, 1, &size, nullptr) && size == 1) {
            sAsked = true;
        }
        sDone = true;
    }).detach();

    PairHere([] { return sDone.load(); },
             [](PortPairStep step, unsigned long error) {
                 std::fprintf(stderr, "@%d %lu\n", static_cast<int>(step), error);
             });
    // Without the letter, the game is gone and cannot do this
    if (sDone && !sAsked) {
        PortPairDisconnect();
    }
}

int PortAuroraPairRemote(int seconds) {
    bool done = false;
    bool found = false;
    bool asked = false;
    const auto start = std::chrono::steady_clock::now();
    const auto isDone = [&] {
        const auto time = std::chrono::steady_clock::now() - start;
        // The search passes over a remote that is connected. Its lamps flash until a program
        // uses it, so it looks as if it still waits. Not at once, because Windows says for a
        // while that a remote is connected after it turned off
        if (!asked && !found && time >= std::chrono::seconds(10)) {
            asked = true;
            if (const HANDLE radio = OpenRadio()) {
                ForRemotes(radio, false, [&](const BLUETOOTH_DEVICE_INFO& rInfo) {
                    done = done || (rInfo.fAuthenticated && rInfo.fConnected);
                });
                CloseHandle(radio);
            }
            if (done) {
                std::printf("A remote is connected already.\n");
                std::fflush(stdout);
            }
        }
        return done || time >= std::chrono::seconds(seconds);
    };
    PortPairRemotes(isDone,
                    [&](PortPairStep step, unsigned long error) {
                        switch (step) {
                        case PortPairStep::NoBluetooth:
                            std::printf("No Bluetooth, or it is off.\n");
                            break;
                        case PortPairStep::Search:
                            std::printf("Hold 1 and 2 on the remote now, until it says \"Paired\". Or press the red\n"
                                        "button in the battery case, then it also connects by itself later. This\n"
                                        "waits up to %d seconds.\n",
                                        seconds);
                            break;
                        case PortPairStep::Found:
                            std::printf("Found one. Pairing...\n");
                            found = true;
                            break;
                        case PortPairStep::Again:
                            std::printf("Not this way, error %lu. Trying again, keep holding.\n", error);
                            break;
                        case PortPairStep::Once:
                            std::printf("Paired, until the remote turns off. Next time, use --pair-remote again.\n");
                            done = true;
                            break;
                        case PortPairStep::Forever:
                            std::printf("Paired. From now on, any button connects it.\n");
                            done = true;
                            break;
                        }
                        std::fflush(stdout);
                    });
    if (!done) {
        std::printf("No Wii Remote was paired.\n");
    }
    return done;
}

} // extern "C"
