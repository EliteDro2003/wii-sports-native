#include "PortPair.hpp"

#include <port/PortAurora.h>

#include <windows.h>

#include <bluetoothapis.h>
#include <bthioctl.h>

#include <chrono>
#include <cstdio>
#include <cstring>
#include <cwchar>

#pragma comment(lib, "bthprops.lib")

/**
 * Pairs a Wii Remote with Windows, so that it finds the PC again later.
 *
 * After its red button, a remote wants the Bluetooth address of the PC as the
 * code, last byte first. It remembers the PC then. While 1 and 2 are held, it wants
 * its own address and does not remember the PC. These are six bytes and not letters,
 * so nobody can type them into the window of Windows. The game cannot see which way
 * was used, so it tries both.
 */

namespace {

struct Request {
    // Not the handle that pairs. Windows does one thing at a time with a handle, so
    // the code would wait for the pairing, and the pairing for the code
    HANDLE radio;
    BLUETOOTH_ADDRESS code;
};

HANDLE OpenRadio() {
    BLUETOOTH_FIND_RADIO_PARAMS params = {sizeof(params)};
    HANDLE radio = nullptr;
    const HBLUETOOTH_RADIO_FIND find = BluetoothFindFirstRadio(&params, &radio);
    if (find != nullptr) {
        BluetoothFindRadioClose(find);
    }
    return radio;
}

bool IsRemote(const BLUETOOTH_DEVICE_INFO& rInfo) {
    return std::wcsncmp(rInfo.szName, L"Nintendo RVL-CNT-01", 19) == 0;
}

// Windows calls this on a thread of its own
BOOL CALLBACK SendCode(LPVOID pParam, PBLUETOOTH_AUTHENTICATION_CALLBACK_PARAMS pParams) {
    const Request& rRequest = *static_cast<const Request*>(pParam);

    BLUETOOTH_AUTHENTICATE_RESPONSE response = {};
    response.bthAddressRemote = pParams->deviceInfo.Address;
    response.authMethod = pParams->authenticationMethod;
    if (pParams->authenticationMethod == BLUETOOTH_AUTHENTICATION_METHOD_LEGACY) {
        std::memcpy(response.pinInfo.pin, rRequest.code.rgBytes, 6);
        response.pinInfo.pinLength = 6;
    }
    BluetoothSendAuthenticationResponseEx(rRequest.radio, &response);
    return TRUE;
}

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

DWORD Pair(HANDLE radio, BLUETOOTH_DEVICE_INFO& rInfo, const BLUETOOTH_ADDRESS& rCode) {
    Request request = {OpenRadio(), rCode};
    HBLUETOOTH_AUTHENTICATION_REGISTRATION registration = nullptr;
    DWORD error = BluetoothRegisterForAuthenticationEx(&rInfo, &registration, SendCode, &request);
    if (error == ERROR_SUCCESS) {
        error = BluetoothAuthenticateDeviceEx(nullptr, radio, &rInfo, nullptr, MITMProtectionNotRequired);
        BluetoothUnregisterAuthentication(registration);
    }
    CloseHandle(request.radio);
    if (error != ERROR_SUCCESS) {
        return error;
    }

    // Turns it into an input device
    const GUID service = HumanInterfaceDeviceServiceClass_UUID;
    return BluetoothSetServiceState(radio, &rInfo, &service, BLUETOOTH_SERVICE_ENABLE);
}

// Ends the program itself. Windows would run destructors while threads still use
// their objects
BOOL WINAPI OnConsoleEnd(DWORD) {
    PortPairDisconnect();
    std::fflush(nullptr);
    TerminateProcess(GetCurrentProcess(), static_cast<UINT>(STATUS_CONTROL_C_EXIT));
    return TRUE;
}

} // namespace

void PortPairRemotes(const std::function<bool()>& isDone,
                     const std::function<void(PortPairStep step, unsigned long error)>& report) {
    using Clock = std::chrono::steady_clock;

    const HANDLE radio = OpenRadio();
    if (radio == nullptr) {
        report(PortPairStep::NoBluetooth, 0);
        return;
    }
    BLUETOOTH_RADIO_INFO host = {};
    host.dwSize = sizeof(host);
    BluetoothGetRadioInfo(radio, &host);

    // An entry without a code stands in the way. It could not connect again anyway
    ForRemotes(radio, false, [](const BLUETOOTH_DEVICE_INFO& rInfo) {
        if (!rInfo.fAuthenticated && !rInfo.fConnected) {
            BluetoothRemoveDevice(&rInfo.Address);
        }
    });

    // Windows needs a moment until a new remote counts as connected
    BLUETOOTH_ADDRESS last = {};
    Clock::time_point lastTime;

    bool useHost = false;
    report(PortPairStep::Search, 0);
    while (!isDone()) {
        FILETIME start;
        GetSystemTimeAsFileTime(&start);
        ForRemotes(radio, true, [&](BLUETOOTH_DEVICE_INFO& rInfo) {
            if (isDone() || rInfo.fConnected ||
                (rInfo.Address.ullLong == last.ullLong && Clock::now() - lastTime < std::chrono::seconds(20))) {
                return;
            }
            if (rInfo.fAuthenticated) {
                // Paired before, and wants to be paired again. The next search takes it
                if (IsSeenSince(rInfo, start)) {
                    BluetoothRemoveDevice(&rInfo.Address);
                }
                return;
            }
            report(PortPairStep::Found, 0);
            const DWORD error = Pair(radio, rInfo, useHost ? host.address : rInfo.Address);
            if (error == ERROR_SUCCESS) {
                last = rInfo.Address;
                lastTime = Clock::now();
                report(useHost ? PortPairStep::Forever : PortPairStep::Once, 0);
                useHost = false;
            } else {
                useHost = !useHost;
                report(PortPairStep::Again, error);
            }
        });
    }
    CloseHandle(radio);
}

void PortPairDisconnect() {
    const HANDLE radio = OpenRadio();
    if (radio == nullptr) {
        return;
    }
    ForRemotes(radio, false, [&](const BLUETOOTH_DEVICE_INFO& rInfo) {
        if (rInfo.fConnected) {
            BLUETOOTH_ADDRESS address = rInfo.Address;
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

int PortAuroraPairRemote(int seconds) {
    bool done = false;
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
    PortPairRemotes([&] { return done || std::chrono::steady_clock::now() >= end; },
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
