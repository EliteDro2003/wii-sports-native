#include <port/PortAurora.h>
#include <port/PortDevice.h>
#include <port/PortInterrupt.h>
#include <port/PortMii.h>

#include <revolution/ESP.h>
#include <revolution/KPAD.h>
#include <revolution/NWC24.h>
#include <revolution/VF.h>
#include <revolution/WENC.h>
#include <revolution/WPAD.h>

#include <cstdint>
#include <cstdio>
#include <cstring>

// Parts of the Wii that the PC does not have: pairing of remotes, the message
// board, and the memory card file system. Aurora has the rest of WPAD and KPAD.

namespace {

/******************************************************************************
 * Pairing
 ******************************************************************************/
WPADSyncDeviceCallback spSyncCallback;
WPADClearDeviceCallback spClearCallback;

void RunSyncDone(void*) {
    if (spSyncCallback != NULL) {
        spSyncCallback(WPAD_SYNC_DONE, 0);
    }
}

void RunClearDone(void*) {
    if (spClearCallback != NULL) {
        spClearCallback(WPAD_SYNC_DONE);
    }
}

/******************************************************************************
 * Pointer
 ******************************************************************************/
KPADCallback sDpdCallbacks[WPAD_MAX_CONTROLLERS];

void RunDpdDone(void* pArg) {
    const s32 chan = static_cast<s32>(reinterpret_cast<std::intptr_t>(pArg));
    if (sDpdCallbacks[chan] != NULL) {
        sDpdCallbacks[chan](chan, WPAD_DPD_BASIC);
    }
}

void PostDpdDone(s32 chan) {
    if (chan >= 0 && chan < WPAD_MAX_CONTROLLERS) {
        PortInterruptPost(RunDpdDone,
                          reinterpret_cast<void*>(std::intptr_t(chan)));
    }
}

/******************************************************************************
 * Miis of a remote
 ******************************************************************************/
struct {
    void* pDest; // Not NULL while the game waits
    s32 chan;
    WPADCallback pCallback;
    OSAlarm alarm;
} sMiiRequest;

bool sHasMiis;
u8 sMiis[PORT_AURORA_MII_SIZE];

void OnMiiAlarm(OSAlarm*, OSContext*) {
    int state = 1;
    if (sHasMiis) {
        std::memcpy(sMiiRequest.pDest, sMiis, sizeof(sMiis));
    } else {
        state = PortAuroraReadMiis(sMiiRequest.chan, sMiiRequest.pDest);
    }
    if (state == 0) {
        OSSetAlarm(&sMiiRequest.alarm, OS_MSEC_TO_TICKS(50), OnMiiAlarm);
        return;
    }
    if (state > 0) {
        PortMiiTurnRemote(sMiiRequest.pDest);
    }
    // The answer can ask again
    sMiiRequest.pDest = NULL;
    sMiiRequest.pCallback(sMiiRequest.chan,
                          state > 0 ? WPAD_ERR_OK : WPAD_ERR_TRANSFER);
}

} // namespace

void PortDeviceSetMiis(const char* pPath) {
    std::FILE* pFile = std::fopen(pPath, "rb");
    if (pFile != NULL) {
        sHasMiis = std::fread(sMiis, 1, sizeof(sMiis), pFile) == sizeof(sMiis);
        std::fclose(pFile);
    }
}

extern "C" {

// Aurora's own functions, see tools/aurora_build.py
void AuroraKPADEnableDPD(s32 chan);
void AuroraKPADDisableDPD(s32 chan);
void AuroraWPADControlMotor(s32 chan, u32 command);

/******************************************************************************
 * WPAD
 ******************************************************************************/
WPADSyncDeviceCallback
WPADSetSimpleSyncCallback(WPADSyncDeviceCallback pCallback) {
    WPADSyncDeviceCallback pOld = spSyncCallback;
    spSyncCallback = pCallback;
    return pOld;
}

// Remotes come and go through Aurora. The search finds nothing, and it lasts
// until the game stops it.
BOOL WPADStartSimpleSync(void) {
    return TRUE;
}

BOOL WPADStartFastSimpleSync(void) {
    return TRUE;
}

BOOL WPADStopSimpleSync(void) {
    PortInterruptPost(RunSyncDone, NULL);
    return TRUE;
}

WPADClearDeviceCallback
WPADSetClearDeviceCallback(WPADClearDeviceCallback pCallback) {
    WPADClearDeviceCallback pOld = spClearCallback;
    spClearCallback = pCallback;
    return pOld;
}

BOOL WPADStartClearDevice(void) {
    PortInterruptPost(RunClearDone, NULL);
    return TRUE;
}

// The game tells remotes apart by their address, so each channel has one
void WPADGetAddress(s32 chan, BD_ADDR_PTR pAddr) {
    const u8 address[6] = {0x02, 0, 0, 0, 0, u8(chan + 1)};
    std::memcpy(pAddr, address, 6);
}

// Aurora only knows the motors of gamepads
void WPADControlMotor(s32 chan, u32 command) {
    const BOOL on = command != WPAD_MOTOR_STOP && WPADIsMotorEnabled();
    if (!PortAuroraSetMotor(chan, on)) {
        AuroraWPADControlMotor(chan, command);
    }
}

BOOL WPADSetSensorBarPower(BOOL) {
    return TRUE;
}

BOOL WPADSaveConfig(WPADSaveCallback) {
    return TRUE;
}

// Miis in the memory of a remote. The game asks for both copies at once
s32 WPADReadFaceData(s32 chan, void* dst, u16 size, u32 src, WPADCallback cb) {
    if (size != PORT_AURORA_MII_SIZE || src != 0 || sMiiRequest.pDest != NULL) {
        return WPAD_ERR_NO_CONTROLLER;
    }
    if (!sHasMiis && PortAuroraReadMiis(chan, dst) < 0) {
        return WPAD_ERR_NO_CONTROLLER;
    }
    sMiiRequest.pDest = dst;
    sMiiRequest.chan = chan;
    sMiiRequest.pCallback = cb;
    OSCreateAlarm(&sMiiRequest.alarm);
    OSSetAlarm(&sMiiRequest.alarm, OS_MSEC_TO_TICKS(50), OnMiiAlarm);
    return WPAD_ERR_OK;
}

/******************************************************************************
 * KPAD
 ******************************************************************************/
void KPADSetControlDpdCallback(s32 chan, KPADCallback cb) {
    sDpdCallbacks[chan] = cb;
}

void KPADEnableDPD(s32 chan) {
    AuroraKPADEnableDPD(chan);
    PostDpdDone(chan);
}

void KPADDisableDPD(s32 chan) {
    AuroraKPADDisableDPD(chan);
    PostDpdDone(chan);
}

/******************************************************************************
 * Speaker of the remote
 ******************************************************************************/
// Silence: Aurora does not play the data
s32 WENCGetEncodeData(WENCInfo*, u32, const s16*, s32 samples, u8* adpcmData) {
    std::memset(adpcmData, 0, (samples + 1) / 2);
    return 0;
}

/******************************************************************************
 * Message board
 ******************************************************************************/
// With this answer the game does not write messages
s32 NWC24SuspendScheduler(void) {
    return NWC24_ERR_FATAL;
}

NWC24Err NWC24OpenLib(NWC24Work*) {
    return NWC24_ERR_FATAL;
}

NWC24Err NWC24CloseLib(void) {
    return NWC24_ERR_LIB_NOT_OPENED;
}

NWC24Err NWC24InitMsgObj(NWC24MsgObj*, NWC24MsgType) {
    return NWC24_ERR_FATAL;
}

NWC24Err NWC24SetMsgToId(NWC24MsgObj*, u64) {
    return NWC24_ERR_FATAL;
}

NWC24Err NWC24SetMsgText(NWC24MsgObj*, const char*, u32, NWC24Charset,
                         NWC24Encoding) {
    return NWC24_ERR_FATAL;
}

NWC24Err NWC24SetMsgFaceData(NWC24MsgObj*, const RFLCharData*) {
    return NWC24_ERR_FATAL;
}

NWC24Err NWC24SetMsgAltName(NWC24MsgObj*, const wchar_t*, u32) {
    return NWC24_ERR_FATAL;
}

NWC24Err NWC24SetMsgMBNoReply(NWC24MsgObj*, BOOL) {
    return NWC24_ERR_FATAL;
}

NWC24Err NWC24SetMsgMBRegDate(NWC24MsgObj*, u16, u8, u8) {
    return NWC24_ERR_FATAL;
}

NWC24Err NWC24CommitMsg(NWC24MsgObj*) {
    return NWC24_ERR_FATAL;
}

NWC24Err NWC24GetMyUserId(u64*) {
    return NWC24_ERR_FATAL;
}

/******************************************************************************
 * Files of other titles on the Wii, and the file system of memory cards
 ******************************************************************************/
s32 ESP_ReadContentFile(s32, void*, u32) {
    return -1;
}

s32 ESP_SeekContentFile(s32, s32, s32) {
    return -1;
}

s32 VFIsAvailable() {
    return VF_ERROR_0002;
}

void VFInitEx(void*, u32) {}

} // extern "C"
