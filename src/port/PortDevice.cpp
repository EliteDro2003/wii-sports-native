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

// The functions that start with "Run" call back the game as interrupts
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

// The Wii needs some time to switch the camera, and then calls back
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

// Asks every 50 ms whether the Miis of the remote are there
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

/******************************************************************************
 * Speaker of the remote
 ******************************************************************************/
u8 sSpeakerVolume = 89; // 7 of the 10 bars in the HOME Menu

// The answer for WPADControlSpeaker, until the interrupt gives it to the game
struct SpeakerAnswer {
    WPADCallback pCallback;
    s32 chan;
    s32 result;
};
SpeakerAnswer sSpeakerAnswers[32];
u32 sSpeakerAnswer;

void RunSpeakerAnswer(void* pArg) {
    const SpeakerAnswer answer = *static_cast<SpeakerAnswer*>(pArg);
    answer.pCallback(answer.chan, answer.result);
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

// The real pairing is a part of the window before the game, see PortPair.cpp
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

// The PC has no plug for the sensor bar, and nowhere to save these settings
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
BOOL WPADIsSpeakerEnabled(s32 chan) {
    return PortAuroraHasSpeaker(chan);
}

// The answers come later, as on the Wii. The HOME Menu depends on it
s32 WPADControlSpeaker(s32 chan, u32 command, WPADCallback pCallback) {
    s32 result = WPAD_ERR_OK;
    if (command == WPAD_SPEAKER_ON) {
        result = PortAuroraSetSpeaker(chan, sSpeakerVolume) ? WPAD_ERR_OK
                                                            : WPAD_ERR_INVALID;
    } else if (command == WPAD_SPEAKER_OFF) {
        if (PortAuroraHasSpeaker(chan)) {
            PortAuroraSetSpeaker(chan, -1);
        }
    } else if (!PortAuroraHasSpeaker(chan)) {
        result = WPAD_ERR_INVALID;
    } else if (command == WPAD_SPEAKER_MUTE || command == WPAD_SPEAKER_UNMUTE) {
        PortAuroraMuteSpeaker(chan, command == WPAD_SPEAKER_MUTE);
    }

    if (pCallback != NULL) {
        SpeakerAnswer* pAnswer = &sSpeakerAnswers[sSpeakerAnswer];
        sSpeakerAnswer = (sSpeakerAnswer + 1) % ARRAY_SIZE(sSpeakerAnswers);
        pAnswer->pCallback = pCallback;
        pAnswer->chan = chan;
        pAnswer->result = result;
        PortInterruptPost(RunSpeakerAnswer, pAnswer);
    }
    return result;
}

u8 WPADGetSpeakerVolume(void) {
    return sSpeakerVolume;
}

void WPADSetSpeakerVolume(u8 volume) {
    sSpeakerVolume = volume < WPAD_MAX_SPEAKER_VOLUME ? volume
                                                      : WPAD_MAX_SPEAKER_VOLUME;
}

// Only asks. The remote has a small list of sounds
BOOL WPADCanSendStreamData(s32 chan) {
    return PortAuroraPlaySpeaker(chan, NULL);
}

// The last samples that WENCGetEncodeData got, and where it put them. The remote gets
// fewer samples per second than the game makes, so they are turned into ADPCM later
static s16 sSpeakerSamples[PORT_AURORA_SPEAKER_SIZE * 2];
static const void* spSpeakerData;

// The game and the HOME Menu both call WENCGetEncodeData right before
s32 WPADSendStreamData(s32 chan, void* pData, u16 len) {
    if (!PortAuroraHasSpeaker(chan)) {
        return WPAD_ERR_NO_CONTROLLER;
    }
    if (len == PORT_AURORA_SPEAKER_SIZE && pData == spSpeakerData) {
        PortAuroraPlaySpeaker(chan, sSpeakerSamples);
    }
    return WPAD_ERR_OK;
}

// The ADPCM of Yamaha: 4 bits say how far the next sample is away, in steps that
// follow the size of the last ones. The first sample is in the upper bits
s32 WENCGetEncodeData(WENCInfo* info, u32 flag, const s16* pcmData, s32 samples,
                      u8* adpcmData) {
    static const s32 FACTORS[8] = {230, 230, 230, 230, 307, 409, 512, 614};
    const s32 STEP_MIN = 127;
    const s32 STEP_MAX = 24576;

    s32 last = info->xn;
    s32 step = info->dl;
    if (!(flag & WENC_FLAG_USER_INFO) || step < STEP_MIN) {
        last = 0;
        step = STEP_MIN;
    }
    std::memset(adpcmData, 0, (samples + 1) / 2);
    spSpeakerData = NULL;
    if (samples == ARRAY_SIZE(sSpeakerSamples)) {
        std::memcpy(sSpeakerSamples, pcmData, sizeof(sSpeakerSamples));
        spSpeakerData = adpcmData;
    }

    for (s32 i = 0; i < samples; i++) {
        const s32 change = pcmData[i] - last;
        const s32 size = change < 0 ? -change : change;
        s32 code = size * 4 / step;
        code = code > 7 ? 7 : code;

        const s32 move = step * (code * 2 + 1) / 8;
        last += change < 0 ? -move : move;
        last = last > 32767 ? 32767 : last < -32768 ? -32768 : last;
        step = step * FACTORS[code] >> 8;
        step = step < STEP_MIN ? STEP_MIN : step > STEP_MAX ? STEP_MAX : step;

        adpcmData[i / 2] |= (code | (change < 0 ? 8 : 0)) << (i % 2 ? 0 : 4);
    }
    info->xn = last;
    info->dl = step;
    return 0;
}

/******************************************************************************
 * Message board
 ******************************************************************************/
// With this answer the game does not write messages
s32 NWC24SuspendScheduler(void) {
    return NWC24_ERR_FATAL;
}

// The message board. There is none, so the first call fails, and the game does
// not write a message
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

// Files inside of the installed game, and a file system in the save data. The
// game asks for both, and goes on without them
s32 ESP_SeekContentFile(s32, s32, s32) {
    return -1;
}

s32 VFIsAvailable() {
    return VF_ERROR_0002;
}

void VFInitEx(void*, u32) {}

} // extern "C"
