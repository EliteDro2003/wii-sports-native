# What Aurora provides

Compared on 2026-12-25 with [Aurora](https://github.com/encounter/aurora) at commit `f77492f7` of 2026-11-05 (MIT license). The other side is the list of 422 names in [sdk_functions.md](sdk_functions.md).

This is a comparison of source code. The headers of both sides were compiled with MSVC to compare types and constants. Aurora itself was not built, and nothing was linked against it.

## Result

Aurora defines 231 of the 422 names. The other 191 have to be written, or the calls removed.

| | Count | Meaning |
| --- | --- | --- |
| Works | 178 | The function has a real body |
| Does nothing | 34 | It is empty, returns a constant, or always fails |
| Other name | 19 | `PSMTXConcat` and others are macros for `C_MTXConcat` and so on. The linker needs our own small functions |
| Declared only | 56 | In a header of Aurora, without a definition |
| Not there | 135 | |

Of the 28 names that Bowling and `RPUtility` call directly, 27 are covered (13 under the other name). Only `WGPIPE` is missing.

| Library | Names | Works | Does nothing | Other name | Declared only | Not there |
| --- | --- | --- | --- | --- | --- | --- |
| GX | 147 | 123 | 14 |  | 3 | 7 |
| OS | 74 | 11 | 9 |  | 39 | 15 |
| MTX | 32 | 13 |  | 19 |  |  |
| WPAD | 28 | 11 | 7 |  |  | 10 |
| AX | 27 |  |  |  |  | 27 |
| NAND | 26 |  |  |  |  | 26 |
| AXFX | 22 |  |  |  |  | 22 |
| VI | 15 | 1 | 3 |  | 8 | 3 |
| NWC24 | 12 |  |  |  |  | 12 |
| KPAD | 11 | 10 |  |  |  | 1 |
| DVD | 10 | 9 | 1 |  |  |  |
| SC | 7 |  |  |  |  | 7 |
| BASE | 4 |  |  |  | 4 |  |
| AI | 2 |  |  |  | 2 |  |
| ESP | 2 |  |  |  |  | 2 |
| VF | 2 |  |  |  |  | 2 |
| WENC | 1 |  |  |  |  | 1 |

## What we have to write

| Part | Size | Notes |
| --- | --- | --- |
| Sound: AX, AXFX, AI | 51 | Nothing in Aurora. This is the largest piece: a voice mixer, and the effects chorus, delay and reverb |
| Threads, mutexes, messages, alarms, interrupts | 31 | Aurora only declares them. The most used are `OSLockMutex` (27 files) and `OSDisableInterrupts` (22 files) |
| Save data: NAND, ESP, VF | 30 | Files on the PC. Aurora has only GameCube memory cards |
| Screen timing: VI | 11 | `VIWaitForRetrace` and the retrace callbacks. They have to fit the frame loop of Aurora |
| Settings: SC | 7 | Fixed answers are enough at first |
| Wii Remote pairing and Mii data: 10 of WPAD, 1 of KPAD | 11 | |
| Message board: NWC24, WENC | 13 | Candidates to leave out. Look at the callers first |
| The rest: 10 of GX, 23 of OS, 4 of BASE | 37 | Memory areas, system font, reset, power and clock |

## Traps: the names match, but the code does not

The linker compares C functions by name only. These would link without an error and then go wrong.

| Where | Ours | Aurora | What happens |
| --- | --- | --- | --- |
| `GXTexObj` | 32 bytes | 64 bytes | Aurora writes past the end of the object |
| `GXTlutObj` | 12 bytes | 40 bytes | The same |
| `DVDFileInfo` | 60 bytes, 88 as 64-bit | 64 bytes, 96 as 64-bit | The same. Aurora adds a handle at the end |
| `GXSetArray` | `(attr, base, stride)` | `(attr, data, size, stride, le)` | The stride arrives as the size. There are 59 calls, 37 of them in `RFL_Model.c`. `le` says that the data is little-endian |
| `GXGetGPFifo` | Fills an object and returns `BOOL` | Returns a pointer and takes nothing | The object stays empty. Only the EGG process meter calls it |
| `GXGetNumXfbLines` | Returns `u32` | Returns `u16` | The upper bits are undefined |
| `DVD_RESULT_CANCELED` | -3 | -6 | A canceled read looks like another result. Three places test it |

`ResTexObjData` and `ResTlutObjData` are part of the material data in model files, and they contain `GXTexObj` and `GXTlutObj`. Larger objects do not fit there. They have to move out of the file data.

## The graphics pipe

- `WGPIPE` is a memory address on the Wii. The game writes vertices and register commands to it through inline functions in `GXVert.h`, `GXHardware.h` and `GXDisplayList.h`. Aurora has functions for the vertices (`GXPosition3f32` and others). The register commands need functions that write to its FIFO.
- The FIFO of Aurora is big-endian, like the one of the Wii. Our writes would arrive in the byte order of the PC, so they must be swapped.
- Aurora does not accept the 32-bit array addresses of display lists. It logs an error and ignores them. It has its own command with a 64-bit address and a size (`GX_AURORA_LOAD_ARRAYBASE`). `ResShp::GXSetArray` in `g3d_resshp.cpp` has to use it in place of `PortAddress`.
- `GXSetZTexture` does nothing. `eggAsyncDisplay.cpp`, `eggDrawGX.cpp` and `eggDrawPathDOF.cpp` call it, so effects that write depth from a texture will be wrong.
- `GXLoadLightObjIndx` is missing. `eggLightManager.cpp` needs it. `GXLoadLightObjImm` can replace it.
- `GXSetTexRegionCallback`, `GXSetTlutRegionCallback` and `GXInitTlutRegion` only manage the texture memory of the Wii. Empty functions are enough.

## Good news

- KPAD and WPAD exist, although the README of Aurora does not say so. `KPADStatus` and `WPADInfo` have the same layout as ours. Pointer, acceleration and buttons come from the mouse, the keyboard or a gamepad, and the port can set pointer and acceleration itself (`aurora/wpad.h`). The speaker of the remote does not work.
- The 10 DVD functions are there, and Aurora reads disc images. The callbacks run on another thread, so they need the same locks that `OSDisableInterrupts` gave on the Wii.
- 655 of 661 shared constants have the same value. Of the six others, the source uses only `DVD_RESULT_CANCELED` and `OS_ERROR_MAX`.
- 177 of the 209 functions with the same name have the same parameters. Most of the other 32 only differ in names of types.

## Recommendation

Use Aurora for GX, DVD, KPAD, WPAD, the matrix functions and the clock. Change our headers to match it (`GXTexObj`, `GXTlutObj`, `DVDFileInfo`, `GXSetArray`), so that the compiler finds the wrong calls. Write threads and mutexes first, because almost everything needs them. Start sound with silent functions.

## All names

The number says how many of our files use the name.

### Not there

- **GX:** `GXEurgb60Hz480IntDf` 2, `GXInitFogAdjTable` 1, `GXInitTlutRegion` 1, `GXLoadLightObjIndx` 1, `GXSetTlutRegionCallback` 1, `WGPIPE` 28, `__GXSetIndirectMask` 1
- **OS:** `OSGetAlarmUserData` 5, `OSGetMEM1ArenaHi` 2, `OSGetMEM1ArenaLo` 2, `OSGetMEM2ArenaHi` 2, `OSGetMEM2ArenaLo` 2, `OSReturnToMenu` 1, `OSSetAlarmUserData` 6, `OSSetMEM1ArenaHi` 2, `OSSetMEM1ArenaLo` 2, `OSSetMEM2ArenaHi` 2, `OSSetMEM2ArenaLo` 2, `OSSetPowerCallback` 1, `OSShutdownSystem` 1, `OS_BOOT_INFO` 2, `OS_BUS_CLOCK_SPEED` 15
- **WPAD:** `WPADGetAddress` 1, `WPADReadFaceData` 1, `WPADSaveConfig` 1, `WPADSetClearDeviceCallback` 1, `WPADSetSensorBarPower` 1, `WPADSetSimpleSyncCallback` 2, `WPADStartClearDevice` 1, `WPADStartFastSimpleSync` 1, `WPADStartSimpleSync` 1, `WPADStopSimpleSync` 2
- **AX:** `AXAcquireVoice` 1, `AXFreeVoice` 1, `AXGetAuxACallback` 2, `AXGetAuxAReturnVolume` 1, `AXGetAuxBCallback` 1, `AXGetAuxBReturnVolume` 1, `AXGetAuxCCallback` 1, `AXGetAuxCReturnVolume` 1, `AXGetLpfCoefs` 1, `AXGetMaxVoices` 3, `AXInit` 1, `AXRegisterAuxACallback` 2, `AXRegisterAuxBCallback` 1, `AXRegisterAuxCCallback` 1, `AXRegisterCallback` 1, `AXRmtAdvancePtr` 1, `AXRmtGetSamples` 1, `AXRmtGetSamplesLeft` 1, `AXSetAuxAReturnVolume` 2, `AXSetAuxBReturnVolume` 2, `AXSetAuxCReturnVolume` 2, `AXSetMasterVolume` 1, `AXSetMaxDspCycles` 1, `AXSetMode` 1, `AXSetVoiceAddr` 1, `AXSetVoicePriority` 1, `AXSetVoiceState` 2
- **NAND:** `NANDCheck` 1, `NANDClose` 4, `NANDCreate` 1, `NANDDelete` 1, `NANDGetCurrentDir` 1, `NANDGetHomeDir` 1, `NANDGetLength` 1, `NANDGetLengthAsync` 1, `NANDGetType` 1, `NANDGetUserData` 1, `NANDInitBanner` 1, `NANDMove` 1, `NANDOpen` 3, `NANDPrivateCreateAsync` 1, `NANDPrivateCreateDirAsync` 1, `NANDPrivateDeleteAsync` 1, `NANDPrivateOpen` 1, `NANDPrivateSafeOpenAsync` 1, `NANDRead` 4, `NANDReadAsync` 2, `NANDSafeCloseAsync` 1, `NANDSeek` 3, `NANDSeekAsync` 1, `NANDSetUserData` 1, `NANDWrite` 2, `NANDWriteAsync` 2
- **AXFX:** `AXFXChorusCallback` 1, `AXFXChorusGetMemSize` 1, `AXFXChorusInit` 1, `AXFXChorusSettings` 1, `AXFXChorusShutdown` 1, `AXFXDelayCallback` 1, `AXFXDelayGetMemSize` 1, `AXFXDelayInit` 1, `AXFXDelaySettings` 1, `AXFXDelayShutdown` 1, `AXFXGetHooks` 2, `AXFXReverbHiCallback` 2, `AXFXReverbHiCallbackDpl2` 1, `AXFXReverbHiGetMemSize` 1, `AXFXReverbHiGetMemSizeDpl2` 1, `AXFXReverbHiInit` 2, `AXFXReverbHiInitDpl2` 1, `AXFXReverbHiSettings` 1, `AXFXReverbHiSettingsDpl2` 1, `AXFXReverbHiShutdown` 2, `AXFXReverbHiShutdownDpl2` 1, `AXFXSetHooks` 2
- **VI:** `VIEnableDimming` 1, `VIGetScanMode` 1, `VISetTrapFilter` 1
- **NWC24:** `NWC24CloseLib` 1, `NWC24CommitMsg` 2, `NWC24GetMyUserId` 1, `NWC24InitMsgObj` 1, `NWC24OpenLib` 1, `NWC24SetMsgAltName` 1, `NWC24SetMsgFaceData` 1, `NWC24SetMsgMBNoReply` 1, `NWC24SetMsgMBRegDate` 1, `NWC24SetMsgText` 1, `NWC24SetMsgToId` 1, `NWC24SuspendScheduler` 1
- **KPAD:** `KPADSetControlDpdCallback` 1
- **SC:** `SCCheckStatus` 2, `SCGetAspectRatio` 3, `SCGetEuRgb60Mode` 1, `SCGetLanguage` 1, `SCGetProgressiveMode` 2, `SCGetSoundMode` 2, `SCInit` 1
- **ESP:** `ESP_ReadContentFile` 1, `ESP_SeekContentFile` 1
- **VF:** `VFInitEx` 1, `VFIsAvailable` 1
- **WENC:** `WENCGetEncodeData` 2

### Declared only

- **GX:** `GXGetCurrentGXThread` 1, `GXSetDrawSyncCallback` 1, `GXSetTexRegionCallback` 1
- **OS:** `OSCancelAlarm` 8, `OSCancelThread` 1, `OSCreateAlarm` 7, `OSCreateThread` 4, `OSDetachThread` 1, `OSDisableInterrupts` 22, `OSDisableScheduler` 2, `OSEnableInterrupts` 2, `OSEnableScheduler` 1, `OSFillFPUContext` 1, `OSGetCurrentThread` 3, `OSGetFontEncode` 1, `OSGetFontTexture` 1, `OSGetFontWidth` 1, `OSInitFont` 1, `OSInitMessageQueue` 8, `OSInitMutex` 16, `OSInitThreadQueue` 3, `OSIsThreadTerminated` 1, `OSJamMessage` 1, `OSJoinThread` 2, `OSLockMutex` 27, `OSProtectRange` 1, `OSReceiveMessage` 9, `OSRegisterVersion` 6, `OSRestoreInterrupts` 22, `OSResumeThread` 5, `OSSendMessage` 9, `OSSetAlarm` 7, `OSSetErrorHandler` 1, `OSSetPeriodicAlarm` 2, `OSSetResetCallback` 1, `OSSetSwitchThreadCallback` 1, `OSSetThreadPriority` 1, `OSSleepThread` 2, `OSUnlockMutex` 27, `OSWakeupThread` 2, `OSYieldThread` 3, `__OSFpscrEnableBits` 1
- **VI:** `VIGetCurrentFrameBuffer` 3, `VIGetDTVStatus` 2, `VIGetRetraceCount` 2, `VISetBlack` 10, `VISetNextFrameBuffer` 2, `VISetPostRetraceCallback` 3, `VISetPreRetraceCallback` 2, `VIWaitForRetrace` 5
- **BASE:** `PPCHalt` 1, `PPCMfmsr` 1, `PPCMtmsr` 1, `PPCSync` 3
- **AI:** `AIInit` 1, `AIRegisterDMACallback` 1

### Does nothing in Aurora

- **GX:** `GXDisableBreakPt` 1, `GXEnableBreakPt` 1, `GXGetFifoPtrs` 1, `GXGetGPStatus` 1, `GXInitTexCacheRegion` 1, `GXInvalidateTexAll` 9, `GXSetCopyClamp` 2, `GXSetCopyFilter` 4, `GXSetDispCopyDst` 1, `GXSetDispCopyGamma` 1, `GXSetDispCopyYScale` 1, `GXSetDrawSync` 1, `GXSetMisc` 1, `GXSetZTexture` 6
- **OS:** `DCFlushRange` 11, `DCFlushRangeNoSync` 2, `DCInvalidateRange` 10, `DCStoreRange` 11, `DCStoreRangeNoSync` 5, `LCDisable` 1, `LCEnable` 1, `LCQueueLength` 2, `LCQueueWait` 3
- **WPAD:** `WPADCanSendStreamData` 2, `WPADControlSpeaker` 3, `WPADGetSensorBarPosition` 1, `WPADGetWorkMemorySize` 1, `WPADIsSpeakerEnabled` 3, `WPADRegisterAllocator` 1, `WPADSendStreamData` 2
- **VI:** `VIFlush` 6, `VIGetTvFormat` 4, `VIInit` 2
- **DVD:** `DVDInit` 1

### Other name

- **MTX:** `PSMTXConcat` 58, `PSMTXConcatArray` 1, `PSMTXCopy` 43, `PSMTXIdentity` 72, `PSMTXInvXpose` 2, `PSMTXInverse` 27, `PSMTXMultVec` 52, `PSMTXQuat` 15, `PSMTXRotAxisRad` 5, `PSMTXRotRad` 16, `PSMTXScale` 17, `PSMTXScaleApply` 5, `PSMTXTrans` 10, `PSMTXTransApply` 20, `PSMTXTranspose` 1, `PSQUATMultiply` 1, `PSQUATNormalize` 2, `PSVECCrossProduct` 51, `PSVECScale` 1

### Works

- **GX:** `GXBegin` 24, `GXBeginDisplayList` 3, `GXCallDisplayList` 7, `GXClearVtxDesc` 20, `GXCopyDisp` 1, `GXCopyTex` 3, `GXDrawCylinder` 1, `GXDrawDone` 5, `GXDrawSphere` 1, `GXEnableTexOffsets` 7, `GXEndDisplayList` 3, `GXFlush` 2, `GXGetCullMode` 1, `GXGetGPFifo` 1, `GXGetLightDir` 1, `GXGetLightPos` 1, `GXGetNumXfbLines` 1, `GXGetProjectionv` 2, `GXGetScissor` 2, `GXGetTexBufferSize` 2, `GXGetTexObjAll` 1, `GXGetTexObjFmt` 1, `GXGetTexObjHeight` 1, `GXGetTexObjLODAll` 2, `GXGetTexObjMipMap` 1, `GXGetTexObjTlut` 1, `GXGetTexObjWidth` 1, `GXGetTexObjWrapS` 1, `GXGetTexObjWrapT` 1, `GXGetViewportv` 2, `GXGetVtxAttrFmt` 1, `GXGetVtxDesc` 1, `GXGetYScaleFactor` 1, `GXInit` 1, `GXInitLightAttn` 2, `GXInitLightAttnA` 2, `GXInitLightAttnK` 2, `GXInitLightColor` 2, `GXInitLightDir` 2, `GXInitLightDistAttn` 2, `GXInitLightPos` 2, `GXInitLightSpot` 2, `GXInitSpecularDir` 1, `GXInitTexObj` 13, `GXInitTexObjCI` 4, `GXInitTexObjFilter` 1, `GXInitTexObjLOD` 12, `GXInitTexObjTlut` 1, `GXInitTexObjWrapMode` 1, `GXInitTlutObj` 4, `GXInvalidateVtxCache` 4, `GXLoadLightObjImm` 1, `GXLoadNrmMtxImm` 7, `GXLoadNrmMtxIndx3x3` 1, `GXLoadPosMtxImm` 26, `GXLoadPosMtxIndx` 1, `GXLoadTexMtxImm` 10, `GXLoadTexObj` 16, `GXLoadTlut` 3, `GXMpal480IntDf` 2, `GXNtsc480IntDf` 2, `GXPal528IntDf` 2, `GXPixModeSync` 3, `GXSetAlphaCompare` 16, `GXSetAlphaUpdate` 11, `GXSetArray` 10, `GXSetBlendMode` 23, `GXSetChanAmbColor` 8, `GXSetChanCtrl` 17, `GXSetChanMatColor` 13, `GXSetClipMode` 3, `GXSetCoPlanar` 2, `GXSetColorUpdate` 7, `GXSetCopyClear` 4, `GXSetCullMode` 20, `GXSetCurrentMtx` 18, `GXSetDispCopySrc` 1, `GXSetDither` 4, `GXSetDrawDoneCallback` 1, `GXSetDstAlpha` 5, `GXSetFog` 10, `GXSetFogRangeAdj` 4, `GXSetIndTexCoordScale` 7, `GXSetIndTexMtx` 5, `GXSetIndTexOrder` 6, `GXSetLineWidth` 5, `GXSetNumChans` 17, `GXSetNumIndStages` 12, `GXSetNumTevStages` 26, `GXSetNumTexGens` 23, `GXSetPixelFmt` 3, `GXSetPointSize` 1, `GXSetProjection` 6, `GXSetProjectionv` 1, `GXSetScissor` 6, `GXSetScissorBoxOffset` 2, `GXSetTevAlphaIn` 24, `GXSetTevAlphaOp` 24, `GXSetTevColor` 9, `GXSetTevColorIn` 24, `GXSetTevColorOp` 24, `GXSetTevColorS10` 1, `GXSetTevDirect` 21, `GXSetTevIndirect` 4, `GXSetTevKAlphaSel` 10, `GXSetTevKColor` 14, `GXSetTevKColorSel` 12, `GXSetTevOp` 4, `GXSetTevOrder` 27, `GXSetTevSwapMode` 22, `GXSetTevSwapModeTable` 17, `GXSetTexCoordCylWrap` 2, `GXSetTexCoordGen2` 20, `GXSetTexCoordScaleManually` 2, `GXSetTexCopyDst` 3, `GXSetTexCopySrc` 3, `GXSetViewport` 6, `GXSetViewportJitter` 1, `GXSetVtxAttrFmt` 22, `GXSetVtxDesc` 20, `GXSetZCompLoc` 12, `GXSetZMode` 20, `GXSetZScaleOffset` 1
- **OS:** `LCLoadBlocks` 1, `LCStoreBlocks` 1, `LCStoreData` 1, `OSCalendarTimeToTicks` 1, `OSGetArenaHi` 1, `OSGetTick` 31, `OSGetTime` 8, `OSInitAlloc` 2, `OSPanic` 4, `OSTicksToCalendarTime` 3, `OSVReport` 2
- **MTX:** `C_MTXFrustum` 1, `C_MTXLightFrustum` 1, `C_MTXLightOrtho` 5, `C_MTXLightPerspective` 2, `C_MTXLookAt` 3, `C_MTXOrtho` 9, `C_MTXPerspective` 1, `C_QUATMtx` 15, `C_QUATSlerp` 12, `C_VECHalfAngle` 2, `PSVECMag` 69, `PSVECNormalize` 56, `PSVECSquareDistance` 12
- **WPAD:** `WPADControlMotor` 4, `WPADDisconnect` 1, `WPADEnableMotor` 1, `WPADGetInfoAsync` 2, `WPADGetSpeakerVolume` 2, `WPADIsDpdEnabled` 1, `WPADIsMotorEnabled` 1, `WPADProbe` 6, `WPADSetConnectCallback` 2, `WPADSetExtensionCallback` 1, `WPADSetSpeakerVolume` 1
- **VI:** `VIConfigure` 2
- **KPAD:** `KPADDisableDPD` 1, `KPADEnableDPD` 1, `KPADInit` 1, `KPADRead` 1, `KPADSetAccParam` 2, `KPADSetBtnRepeat` 1, `KPADSetDistParam` 2, `KPADSetHoriParam` 2, `KPADSetPosParam` 2, `KPADSetSensorHeight` 1
- **DVD:** `DVDCancel` 1, `DVDCancelAsync` 1, `DVDClose` 4, `DVDConvertPathToEntrynum` 3, `DVDFastOpen` 4, `DVDGetCommandBlockStatus` 2, `DVDGetDriveStatus` 3, `DVDReadAsyncPrio` 3, `DVDReadPrio` 3
