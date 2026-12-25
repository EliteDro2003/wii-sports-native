# Wii SDK functions that the port needs

Written by `tools/sdk_list.py`. Do not edit it by hand.

The linker asks for 195 functions and variables of the SDK when it links the whole source. The number behind a name says how many files use it. Names in bold are used by Bowling or `RPUtility` directly: 16 of them.

| Library | Names |
| --- | --- |
| GX | 131 |
| OS | 18 |
| WPAD | 18 |
| MTX | 13 |
| KPAD | 8 |
| DVD | 6 |
| VI | 1 |

## GX

- **`GXBegin`** 24
- `GXBeginDisplayList` 3
- `GXCallDisplayList` 7
- `GXClearVtxDesc` 20
- `GXCopyTex` 3
- `GXDisableBreakPt` 1
- **`GXDrawCylinder`** 1
- `GXDrawSphere` 1
- `GXEnableBreakPt` 1
- `GXEnableTexOffsets` 7
- **`GXEnd`** 24
- `GXEndDisplayList` 3
- `GXFlush` 3
- `GXGetCullMode` 1
- `GXGetFifoPtrs` 1
- `GXGetGPFifo` 1
- `GXGetGPStatus` 1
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
- `GXInvalidateTexAll` 9
- `GXInvalidateVtxCache` 4
- `GXLoadLightObjImm` 2
- **`GXLoadNrmMtxImm`** 7
- `GXLoadNrmMtxIndx3x3` 1
- **`GXLoadPosMtxImm`** 26
- `GXLoadPosMtxIndx` 1
- `GXLoadTexMtxImm` 10
- `GXLoadTexObj` 16
- `GXLoadTlut` 3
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
- `GXSetDstAlpha` 5
- `GXSetFog` 10
- `GXSetFogRangeAdj` 4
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
- `GXSetViewport` 6
- `GXSetViewportJitter` 1
- `GXSetVtxAttrFmt` 22
- `GXSetVtxDesc` 20
- `GXSetZCompLoc` 12
- `GXSetZMode` 20
- `GXSetZScaleOffset` 1
- `GXSetZTexture` 6
- `PortAuroraPublish` 2
- **`PortAuroraWrite`** 29

## OS

- `DCFlushRange` 11
- `DCFlushRangeNoSync` 2
- `DCInvalidateRange` 10
- `DCStoreRange` 11
- `DCStoreRangeNoSync` 5
- `LCDisable` 1
- `LCEnable` 1
- `LCLoadBlocks` 1
- `LCQueueLength` 2
- `LCQueueWait` 3
- `LCStoreBlocks` 1
- `LCStoreData` 1
- `OSCalendarTimeToTicks` 1
- `OSGetArenaHi` 1
- **`OSGetTick`** 31
- **`OSGetTime`** 12
- `OSInitAlloc` 2
- **`OSTicksToCalendarTime`** 3

## WPAD

- `WPADCanSendStreamData` 2
- `WPADControlMotor` 4
- `WPADControlSpeaker` 3
- `WPADDisconnect` 1
- `WPADEnableMotor` 1
- `WPADGetInfoAsync` 2
- `WPADGetSensorBarPosition` 1
- `WPADGetSpeakerVolume` 2
- `WPADGetWorkMemorySize` 1
- `WPADIsDpdEnabled` 1
- `WPADIsMotorEnabled` 1
- `WPADIsSpeakerEnabled` 3
- `WPADProbe` 6
- `WPADRegisterAllocator` 1
- `WPADSendStreamData` 2
- `WPADSetConnectCallback` 2
- `WPADSetExtensionCallback` 1
- `WPADSetSpeakerVolume` 1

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
- **`PSVECMag`** 69
- **`PSVECNormalize`** 56
- `PSVECSquareDistance` 12

## KPAD

- `KPADInit` 1
- `KPADRead` 1
- `KPADSetAccParam` 2
- `KPADSetBtnRepeat` 1
- `KPADSetDistParam` 2
- `KPADSetHoriParam` 2
- `KPADSetPosParam` 2
- `KPADSetSensorHeight` 1

## DVD

- `DVDConvertPathToEntrynum` 3
- `DVDFastOpen` 4
- `DVDGetCommandBlockStatus` 2
- `DVDGetCurrentDiskID` 1
- `DVDGetDriveStatus` 3
- `DVDInit` 1

## VI

- `VIConfigure` 2

## Only in files that do not compile

0 files compile neither as 32-bit nor as 64-bit. Their text calls these 0 functions, which are not in the lists above. This is a text search, so check it again when the files compile.

