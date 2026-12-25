# Wii SDK functions that the port needs

Written by `tools/sdk_list.py`. Do not edit it by hand.

The linker asks for 406 functions and variables of the SDK when it links the whole source. The number behind a name says how many files use it. Names in bold are used by Bowling or `RPUtility` directly: 28 of them.

| Library | Names |
| --- | --- |
| GX | 146 |
| OS | 67 |
| MTX | 31 |
| WPAD | 28 |
| NAND | 26 |
| AX | 24 |
| AXFX | 22 |
| VI | 14 |
| NWC24 | 12 |
| KPAD | 11 |
| DVD | 10 |
| SC | 7 |
| AI | 2 |
| ESP | 2 |
| VF | 2 |
| BASE | 1 |
| WENC | 1 |

## GX

- **`GXBegin`** 24
- `GXBeginDisplayList` 3
- `GXCallDisplayList` 6
- `GXClearVtxDesc` 20
- `GXCopyDisp` 1
- `GXCopyTex` 3
- `GXDisableBreakPt` 1
- **`GXDrawCylinder`** 1
- `GXDrawDone` 5
- `GXDrawSphere` 1
- `GXEnableBreakPt` 1
- `GXEnableTexOffsets` 7
- `GXEndDisplayList` 3
- `GXEurgb60Hz480IntDf` 2
- `GXFlush` 2
- `GXGetCullMode` 1
- `GXGetCurrentGXThread` 1
- `GXGetFifoPtrs` 1
- `GXGetGPFifo` 1
- `GXGetGPStatus` 1
- `GXGetLightDir` 1
- `GXGetLightPos` 1
- `GXGetNumXfbLines` 1
- `GXGetProjectionv` 2
- `GXGetScissor` 2
- `GXGetTexBufferSize` 2
- `GXGetTexObjAll` 1
- `GXGetTexObjFmt` 1
- `GXGetTexObjHeight` 1
- `GXGetTexObjLODAll` 2
- `GXGetTexObjMipMap` 1
- `GXGetTexObjTlut` 1
- `GXGetTexObjWidth` 1
- `GXGetTexObjWrapS` 1
- `GXGetTexObjWrapT` 1
- `GXGetViewportv` 2
- `GXGetVtxAttrFmt` 1
- `GXGetVtxDesc` 1
- `GXGetYScaleFactor` 1
- `GXInit` 1
- `GXInitLightAttn` 2
- `GXInitLightAttnA` 2
- `GXInitLightAttnK` 2
- `GXInitLightColor` 2
- `GXInitLightDir` 2
- `GXInitLightDistAttn` 2
- `GXInitLightPos` 2
- `GXInitLightSpot` 2
- `GXInitSpecularDir` 1
- `GXInitTexCacheRegion` 1
- `GXInitTexObj` 13
- `GXInitTexObjCI` 4
- `GXInitTexObjFilter` 1
- `GXInitTexObjLOD` 12
- `GXInitTexObjTlut` 1
- `GXInitTexObjWrapMode` 1
- `GXInitTlutObj` 4
- `GXInitTlutRegion` 1
- `GXInvalidateTexAll` 9
- `GXInvalidateVtxCache` 4
- `GXLoadLightObjImm` 1
- `GXLoadLightObjIndx` 1
- **`GXLoadNrmMtxImm`** 7
- `GXLoadNrmMtxIndx3x3` 1
- **`GXLoadPosMtxImm`** 26
- `GXLoadPosMtxIndx` 1
- `GXLoadTexMtxImm` 10
- `GXLoadTexObj` 16
- `GXLoadTlut` 3
- `GXMpal480IntDf` 2
- `GXNtsc480IntDf` 2
- `GXPal528IntDf` 2
- `GXPixModeSync` 3
- `GXSetAlphaCompare` 16
- **`GXSetAlphaUpdate`** 11
- `GXSetArray` 10
- `GXSetBlendMode` 23
- `GXSetChanAmbColor` 8
- `GXSetChanCtrl` 17
- **`GXSetChanMatColor`** 13
- `GXSetClipMode` 3
- `GXSetCoPlanar` 2
- `GXSetColorUpdate` 7
- `GXSetCopyClamp` 2
- `GXSetCopyClear` 4
- `GXSetCopyFilter` 4
- `GXSetCullMode` 20
- `GXSetCurrentMtx` 18
- `GXSetDispCopyDst` 1
- `GXSetDispCopyGamma` 1
- `GXSetDispCopySrc` 1
- `GXSetDispCopyYScale` 1
- `GXSetDither` 4
- `GXSetDrawDoneCallback` 1
- `GXSetDrawSync` 1
- `GXSetDrawSyncCallback` 1
- `GXSetDstAlpha` 5
- `GXSetFog` 9
- `GXSetFogRangeAdj` 3
- `GXSetIndTexCoordScale` 7
- `GXSetIndTexMtx` 5
- `GXSetIndTexOrder` 6
- **`GXSetLineWidth`** 5
- `GXSetMisc` 1
- `GXSetNumChans` 17
- `GXSetNumIndStages` 12
- `GXSetNumTevStages` 26
- `GXSetNumTexGens` 23
- `GXSetPixelFmt` 3
- `GXSetPointSize` 1
- `GXSetProjection` 6
- `GXSetProjectionv` 1
- `GXSetScissor` 6
- `GXSetScissorBoxOffset` 2
- `GXSetTevAlphaIn` 24
- `GXSetTevAlphaOp` 24
- `GXSetTevColor` 9
- `GXSetTevColorIn` 24
- `GXSetTevColorOp` 24
- `GXSetTevColorS10` 1
- `GXSetTevDirect` 21
- `GXSetTevIndirect` 4
- `GXSetTevKAlphaSel` 10
- `GXSetTevKColor` 14
- `GXSetTevKColorSel` 12
- `GXSetTevOp` 4
- `GXSetTevOrder` 27
- `GXSetTevSwapMode` 22
- `GXSetTevSwapModeTable` 17
- `GXSetTexCoordCylWrap` 2
- `GXSetTexCoordGen2` 20
- `GXSetTexCoordScaleManually` 2
- `GXSetTexCopyDst` 3
- `GXSetTexCopySrc` 3
- `GXSetTexRegionCallback` 1
- `GXSetTlutRegionCallback` 1
- `GXSetViewport` 6
- `GXSetViewportJitter` 1
- `GXSetVtxAttrFmt` 22
- `GXSetVtxDesc` 20
- `GXSetZCompLoc` 12
- `GXSetZMode` 20
- `GXSetZScaleOffset` 1
- `GXSetZTexture` 6
- **`WGPIPE`** 27
- `__GXSetIndirectMask` 1

## OS

- `DCFlushRange` 11
- `DCFlushRangeNoSync` 1
- `DCInvalidateRange` 9
- `DCStoreRange` 9
- `DCStoreRangeNoSync` 4
- `LCDisable` 1
- `LCEnable` 1
- `LCLoadBlocks` 1
- `LCQueueLength` 1
- `LCQueueWait` 2
- `LCStoreBlocks` 1
- `LCStoreData` 1
- `OSCalendarTimeToTicks` 1
- `OSCancelAlarm` 7
- `OSCancelThread` 1
- `OSCreateAlarm` 6
- `OSCreateThread` 3
- `OSDetachThread` 1
- `OSDisableInterrupts` 19
- `OSEnableInterrupts` 2
- `OSGetAlarmUserData` 5
- `OSGetArenaHi` 1
- `OSGetCurrentThread` 3
- `OSGetFontEncode` 1
- `OSGetFontTexture` 1
- `OSGetFontWidth` 1
- `OSGetMEM1ArenaHi` 2
- `OSGetMEM1ArenaLo` 2
- `OSGetMEM2ArenaHi` 2
- `OSGetMEM2ArenaLo` 2
- **`OSGetTick`** 31
- **`OSGetTime`** 7
- `OSInitAlloc` 2
- `OSInitFont` 1
- `OSInitMessageQueue` 7
- `OSInitMutex` 15
- `OSInitThreadQueue` 3
- `OSIsThreadTerminated` 1
- `OSJamMessage` 1
- `OSJoinThread` 2
- `OSLockMutex` 26
- `OSPanic` 3
- `OSReceiveMessage` 8
- `OSRegisterVersion` 6
- `OSRestoreInterrupts` 21
- `OSResumeThread` 4
- `OSReturnToMenu` 1
- `OSSendMessage` 8
- `OSSetAlarm` 6
- `OSSetAlarmUserData` 6
- `OSSetMEM1ArenaHi` 2
- `OSSetMEM1ArenaLo` 2
- `OSSetMEM2ArenaHi` 2
- `OSSetMEM2ArenaLo` 2
- `OSSetPeriodicAlarm` 2
- `OSSetPowerCallback` 1
- `OSSetResetCallback` 1
- `OSSetSwitchThreadCallback` 1
- `OSSetThreadPriority` 1
- `OSShutdownSystem` 1
- `OSSleepThread` 2
- **`OSTicksToCalendarTime`** 3
- `OSUnlockMutex` 26
- `OSWakeupThread` 2
- `OSYieldThread` 1
- `OS_BOOT_INFO` 2
- `OS_BUS_CLOCK_SPEED` 14

## MTX

- `C_MTXFrustum` 1
- `C_MTXLightFrustum` 1
- `C_MTXLightOrtho` 5
- `C_MTXLightPerspective` 2
- `C_MTXLookAt` 3
- `C_MTXOrtho` 9
- `C_MTXPerspective` 1
- **`C_QUATMtx`** 15
- **`C_QUATSlerp`** 12
- `C_VECHalfAngle` 2
- **`PSMTXConcat`** 55
- **`PSMTXCopy`** 41
- **`PSMTXIdentity`** 70
- `PSMTXInvXpose` 1
- **`PSMTXInverse`** 26
- **`PSMTXMultVec`** 51
- **`PSMTXQuat`** 15
- `PSMTXRotAxisRad` 5
- `PSMTXRotRad` 15
- `PSMTXScale` 17
- **`PSMTXScaleApply`** 5
- **`PSMTXTrans`** 9
- **`PSMTXTransApply`** 20
- **`PSMTXTranspose`** 1
- **`PSQUATMultiply`** 1
- **`PSQUATNormalize`** 2
- **`PSVECCrossProduct`** 50
- **`PSVECMag`** 68
- **`PSVECNormalize`** 55
- `PSVECScale` 1
- `PSVECSquareDistance` 12

## WPAD

- `WPADCanSendStreamData` 2
- `WPADControlMotor` 4
- `WPADControlSpeaker` 3
- `WPADDisconnect` 1
- `WPADEnableMotor` 1
- `WPADGetAddress` 1
- `WPADGetInfoAsync` 2
- `WPADGetSensorBarPosition` 1
- `WPADGetSpeakerVolume` 2
- `WPADGetWorkMemorySize` 1
- `WPADIsDpdEnabled` 1
- `WPADIsMotorEnabled` 1
- `WPADIsSpeakerEnabled` 3
- `WPADProbe` 6
- `WPADReadFaceData` 1
- `WPADRegisterAllocator` 1
- `WPADSaveConfig` 1
- `WPADSendStreamData` 2
- `WPADSetClearDeviceCallback` 1
- `WPADSetConnectCallback` 2
- `WPADSetExtensionCallback` 1
- `WPADSetSensorBarPower` 1
- `WPADSetSimpleSyncCallback` 2
- `WPADSetSpeakerVolume` 1
- `WPADStartClearDevice` 1
- `WPADStartFastSimpleSync` 1
- `WPADStartSimpleSync` 1
- `WPADStopSimpleSync` 2

## NAND

- `NANDCheck` 1
- `NANDClose` 4
- `NANDCreate` 1
- `NANDDelete` 1
- `NANDGetCurrentDir` 1
- `NANDGetHomeDir` 1
- `NANDGetLength` 1
- `NANDGetLengthAsync` 1
- `NANDGetType` 1
- `NANDGetUserData` 1
- `NANDInitBanner` 1
- `NANDMove` 1
- `NANDOpen` 3
- `NANDPrivateCreateAsync` 1
- `NANDPrivateCreateDirAsync` 1
- `NANDPrivateDeleteAsync` 1
- `NANDPrivateOpen` 1
- `NANDPrivateSafeOpenAsync` 1
- `NANDRead` 4
- `NANDReadAsync` 2
- `NANDSafeCloseAsync` 1
- `NANDSeek` 3
- `NANDSeekAsync` 1
- `NANDSetUserData` 1
- `NANDWrite` 2
- `NANDWriteAsync` 2

## AX

- `AXAcquireVoice` 1
- `AXFreeVoice` 1
- `AXGetAuxACallback` 2
- `AXGetAuxAReturnVolume` 1
- `AXGetAuxBCallback` 1
- `AXGetAuxBReturnVolume` 1
- `AXGetAuxCCallback` 1
- `AXGetAuxCReturnVolume` 1
- `AXGetMaxVoices` 3
- `AXInit` 1
- `AXRegisterAuxACallback` 2
- `AXRegisterAuxBCallback` 1
- `AXRegisterAuxCCallback` 1
- `AXRegisterCallback` 1
- `AXRmtAdvancePtr` 1
- `AXRmtGetSamples` 1
- `AXRmtGetSamplesLeft` 1
- `AXSetAuxAReturnVolume` 2
- `AXSetAuxBReturnVolume` 2
- `AXSetAuxCReturnVolume` 2
- `AXSetMasterVolume` 1
- `AXSetMaxDspCycles` 1
- `AXSetMode` 1
- `AXSetVoiceState` 2

## AXFX

- `AXFXChorusCallback` 1
- `AXFXChorusGetMemSize` 1
- `AXFXChorusInit` 1
- `AXFXChorusSettings` 1
- `AXFXChorusShutdown` 1
- `AXFXDelayCallback` 1
- `AXFXDelayGetMemSize` 1
- `AXFXDelayInit` 1
- `AXFXDelaySettings` 1
- `AXFXDelayShutdown` 1
- `AXFXGetHooks` 2
- `AXFXReverbHiCallback` 2
- `AXFXReverbHiCallbackDpl2` 1
- `AXFXReverbHiGetMemSize` 1
- `AXFXReverbHiGetMemSizeDpl2` 1
- `AXFXReverbHiInit` 2
- `AXFXReverbHiInitDpl2` 1
- `AXFXReverbHiSettings` 1
- `AXFXReverbHiSettingsDpl2` 1
- `AXFXReverbHiShutdown` 2
- `AXFXReverbHiShutdownDpl2` 1
- `AXFXSetHooks` 2

## VI

- `VIConfigure` 2
- `VIEnableDimming` 1
- `VIFlush` 5
- `VIGetCurrentFrameBuffer` 2
- `VIGetDTVStatus` 2
- `VIGetRetraceCount` 2
- `VIGetScanMode` 1
- `VIGetTvFormat` 4
- `VIInit` 2
- `VISetBlack` 9
- `VISetNextFrameBuffer` 2
- `VISetPostRetraceCallback` 1
- `VISetTrapFilter` 1
- `VIWaitForRetrace` 5

## NWC24

- `NWC24CloseLib` 1
- `NWC24CommitMsg` 2
- `NWC24GetMyUserId` 1
- `NWC24InitMsgObj` 1
- `NWC24OpenLib` 1
- `NWC24SetMsgAltName` 1
- `NWC24SetMsgFaceData` 1
- `NWC24SetMsgMBNoReply` 1
- `NWC24SetMsgMBRegDate` 1
- `NWC24SetMsgText` 1
- `NWC24SetMsgToId` 1
- `NWC24SuspendScheduler` 1

## KPAD

- `KPADDisableDPD` 1
- `KPADEnableDPD` 1
- `KPADInit` 1
- `KPADRead` 1
- `KPADSetAccParam` 2
- `KPADSetBtnRepeat` 1
- `KPADSetControlDpdCallback` 1
- `KPADSetDistParam` 2
- `KPADSetHoriParam` 2
- `KPADSetPosParam` 2
- `KPADSetSensorHeight` 1

## DVD

- `DVDCancel` 1
- `DVDCancelAsync` 1
- `DVDClose` 4
- `DVDConvertPathToEntrynum` 3
- `DVDFastOpen` 4
- `DVDGetCommandBlockStatus` 2
- `DVDGetDriveStatus` 3
- `DVDInit` 1
- `DVDReadAsyncPrio` 3
- `DVDReadPrio` 3

## SC

- `SCCheckStatus` 2
- `SCGetAspectRatio` 3
- `SCGetEuRgb60Mode` 1
- `SCGetLanguage` 1
- `SCGetProgressiveMode` 2
- `SCGetSoundMode` 2
- `SCInit` 1

## AI

- `AIInit` 1
- `AIRegisterDMACallback` 1

## ESP

- `ESP_ReadContentFile` 1
- `ESP_SeekContentFile` 1

## VF

- `VFInitEx` 1
- `VFIsAvailable` 1

## BASE

- `PPCSync` 3

## WENC

- `WENCGetEncodeData` 2

## Only in files that do not compile

15 files compile neither as 32-bit nor as 64-bit. Their text calls these 15 functions, which are not in the lists above. This is a text search, so check it again when the files compile.

- `AXGetLpfCoefs` (AX): `src/nw4r/snd/snd_AxVoice.cpp`
- `GXFastCallDisplayList` (GX): `src/nw4r/g3d/res/g3d_resshp.cpp`
- `GXGetVtxAttrFmtv` (GX): `src/nw4r/g3d/res/g3d_resshp.cpp`
- `GXGetVtxDescv` (GX): `src/nw4r/g3d/res/g3d_resshp.cpp`
- `GXInitFogAdjTable` (GX): `src/nw4r/g3d/g3d_fog.cpp`
- `OSDisableScheduler` (OS): `src/nw4r/db/db_assert.cpp`, `src/nw4r/db/db_exception.cpp`
- `OSEnableScheduler` (OS): `src/nw4r/db/db_exception.cpp`
- `OSFillFPUContext` (OS): `src/nw4r/db/db_exception.cpp`
- `OSProtectRange` (OS): `src/nw4r/db/db_exception.cpp`
- `OSSetErrorHandler` (OS): `src/nw4r/db/db_exception.cpp`
- `OSVReport` (OS): `src/nw4r/db/db_assert.cpp`, `src/nw4r/db/db_exception.cpp`
- `PPCHalt` (BASE): `src/nw4r/db/db_assert.cpp`
- `PPCMfmsr` (BASE): `src/nw4r/db/db_exception.cpp`
- `PPCMtmsr` (BASE): `src/nw4r/db/db_exception.cpp`
- `VISetPreRetraceCallback` (VI): `src/nw4r/db/db_assert.cpp`, `src/nw4r/db/db_exception.cpp`
