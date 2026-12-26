#include <port/PortAurora.h>

#include <windows.h>

#include <bluetoothapis.h>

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
    bool asked;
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
    Request& rRequest = *static_cast<Request*>(pParam);
    rRequest.asked = true;

    BLUETOOTH_AUTHENTICATE_RESPONSE response = {};
    response.bthAddressRemote = pParams->deviceInfo.Address;
    response.authMethod = pParams->authenticationMethod;
    if (pParams->authenticationMethod == BLUETOOTH_AUTHENTICATION_METHOD_LEGACY) {
        std::memcpy(response.pinInfo.pin, rRequest.code.rgBytes, 6);
        response.pinInfo.pinLength = 6;
    }
    const DWORD error = BluetoothSendAuthenticationResponseEx(rRequest.radio, &response);
    if (error != ERROR_SUCCESS) {
        std::printf("Windows did not take the code, error %lu\n", error);
    }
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

bool Pair(HANDLE radio, BLUETOOTH_DEVICE_INFO& rInfo, const BLUETOOTH_ADDRESS& rCode) {
    Request request = {OpenRadio(), rCode, false};
    HBLUETOOTH_AUTHENTICATION_REGISTRATION registration = nullptr;
    DWORD error = BluetoothRegisterForAuthenticationEx(&rInfo, &registration, SendCode, &request);
    if (error != ERROR_SUCCESS) {
        CloseHandle(request.radio);
        std::printf("Windows does not let the game answer, error %lu\n", error);
        return false;
    }
    error = BluetoothAuthenticateDeviceEx(nullptr, radio, &rInfo, nullptr, MITMProtectionNotRequired);
    BluetoothUnregisterAuthentication(registration);
    CloseHandle(request.radio);
    if (error != ERROR_SUCCESS) {
        std::printf("Not this way, error %lu%s. Trying again, keep holding.\n", error,
                    request.asked ? "" : ", and the remote did not ask for a code");
        return false;
    }

    // Turns it into an input device
    const GUID service = HumanInterfaceDeviceServiceClass_UUID;
    error = BluetoothSetServiceState(radio, &rInfo, &service, BLUETOOTH_SERVICE_ENABLE);
    if (error != ERROR_SUCCESS) {
        std::printf("It is paired, but Windows does not use it as an input device, error %lu\n", error);
        return false;
    }
    return true;
}

} // namespace

extern "C" {

int PortAuroraPairRemote(int seconds) {
    const HANDLE radio = OpenRadio();
    if (radio == nullptr) {
        std::printf("No Bluetooth, or it is off.\n");
        return 0;
    }
    BLUETOOTH_RADIO_INFO host = {};
    host.dwSize = sizeof(host);
    BluetoothGetRadioInfo(radio, &host);

    // An entry without a code stands in the way. It could not connect again anyway
    ForRemotes(radio, false, [](const BLUETOOTH_DEVICE_INFO& rInfo) {
        if (!rInfo.fAuthenticated && !rInfo.fConnected) {
            const DWORD error = BluetoothRemoveDevice(&rInfo.Address);
            std::printf("Removed the old entry of a Wii Remote from Windows, result %lu\n", error);
        }
    });

    std::printf("Hold 1 and 2 on the remote now, until it says \"Paired\". Or press the red button in\n"
                "the battery case, then it also connects by itself later. This waits up to %d seconds.\n",
                seconds);
    std::fflush(stdout);
    enum { WAY_BUTTONS, WAY_RED, WAY_NUM };
    int way = WAY_BUTTONS;
    bool done = false;
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
    while (!done && std::chrono::steady_clock::now() < end) {
        FILETIME start;
        GetSystemTimeAsFileTime(&start);
        ForRemotes(radio, true, [&](BLUETOOTH_DEVICE_INFO& rInfo) {
            if (done || rInfo.fConnected) {
                return;
            }
            if (rInfo.fAuthenticated) {
                // Paired before, and wants to be paired again. The next search takes it
                if (IsSeenSince(rInfo, start)) {
                    BluetoothRemoveDevice(&rInfo.Address);
                }
            } else {
                std::printf("Found one. Pairing...\n");
                std::fflush(stdout);
                done = Pair(radio, rInfo, way == WAY_BUTTONS ? rInfo.Address : host.address);
                if (!done) {
                    way = (way + 1) % WAY_NUM;
                }
                std::fflush(stdout);
            }
        });
    }
    CloseHandle(radio);
    if (!done) {
        std::printf("No Wii Remote was paired.\n");
    } else if (way == WAY_BUTTONS) {
        std::printf("Paired, until the remote turns off. Next time, use --pair-remote again.\n");
    } else {
        std::printf("Paired. From now on, any button connects it.\n");
    }
    std::fflush(stdout);
    return done;
}

} // extern "C"
