# Findings

What works and what does not in the native version, with the evidence. Update it whenever something is tried. [HANDOFF.md](../HANDOFF.md) has the current state and the next steps.

"Compiles" means that `tools/clang_check.py` finds no errors. It does not mean that the code links or behaves correctly.

## Works

| What | Evidence |
| --- | --- |
| `RPUtility` and Bowling compile as 32-bit and 64-bit | Check, 99 of 99 files each, 2026-12-24 |
| Plain C++ in place of the assembly in the shared headers: vectors, `FAbs`, `FInv`, `FSelect`, conversions between floats and integers | Test program built with MSVC, 32-bit and 64-bit |
| Pointer helpers (`RoundUp`, `ROUND_UP_PTR`, `AddOffsetToPtr`, `ComparePtr`) with addresses above 4 GB | Same test program |
| `u32` and `s32` as `unsigned int` and `int` | Compiles. The sound overloads that became duplicates were compared before they were removed |
| Collision files (KCL): the loaders of `RPUtility` and Bowling keep the file as it is and make a separate header with pointers | Test with one synthetic triangle, with MSVC. 32-bit, and 64-bit with the data above 4 GB: hits, misses, depth, attribute. The file does not change |
| Map data: `RPUtlMapData` keeps the offsets and indices of the file | Same test, with three synthetic objects |
| Obstacles of Bowling: loading the file, and saving and restoring for the replay | Same test. The copy is a normal C++ assignment now |
| MSVC compiles the five loader units, with `__attribute__` defined away and the folders of `include/revolution/BTE` as include folders | Same test |
| `RPBowCtrl.cpp`: start values, reset, aim limits, swing, throw, spin, and its calls to the sound object | Test with the real file, MSVC, 32-bit and 64-bit. The remote, the swing analyzer, the lane and the start of sounds were stubs. The aim was not turned |
| Pin and ball: saving and restoring the ball for the replay, copying a pin with its pointers, the debug recorder | Test with the real files, MSVC, 32-bit and 64-bit. The lane's frame function and the collisions were not run |
| Building Bowling and `RPUtility` with CMake and MSVC | `tools/link_check.py`: 99 files compile as 32-bit and 64-bit, optimized, and as 64-bit debug, 2026-12-25 |
| `nw4r/math` without assembly: `math_types.cpp` and `math_arithmetic.cpp` | Test with the real files, MSVC, 32-bit and 64-bit, 200,000 random matrices. The inverse, scale and translation match a step-by-step copy of the original assembly. The last bits can differ, because the Wii rounds once where the PC rounds twice |
| The billboard, skinning and vertex blending code of `nw4r/g3d` without assembly | Test with the real files, MSVC, 32-bit and 64-bit. 191,700 random matrices against a step-by-step copy of the original assembly: the largest relative difference is 0.000008 |
| Fonts, texture palettes (TPL) and the header of the Golf collision: the file stays as it is | Same test, with small synthetic files, each loaded twice. The search for Golf collisions was not run |
| `port/PortAddress.h`: addresses with 32 bits for game memory | Same test, with two blocks, and with the sample positions of `snd_AxVoice.cpp` |

These tests use synthetic data in the byte order of the PC. The test programs are not in the repository. For real game files, see "The game starts" and the sections after it.

## Does not work

| What | Why | What to do |
| --- | --- | --- |
| A cast to silence "pointer stored in 32 bits" | The pointer does not fit in the 4-byte field of the file | Keep the offset in the file. Put pointers in a separate struct |
| The original `include/decomp/compat.h` with Clang | It turned intrinsics into `0` and removed assembly, so broken code compiled | Replaced |
| The Wii's physical address helpers (`OSPhysicalToCached` and others) | The PC has no such addresses | Removed. Formats that only have room for 32 bits use `port/PortAddress.h`, a table of memory blocks. The platform code has to register the blocks at the start. The table stops the program with a message if a block is missing |
| `s32` next to `int` as different overloads | They are the same type now | Keep one of them |
| MSVC without `/Zc:__cplusplus` | `lang.h` takes it for C++98 and redefines `noexcept` | Add the option |
| MSVC with `ALIGN` and `DECL_WEAK` | They used `__attribute__` | `ALIGN` is `__declspec(align)` for MSVC, and stands in front of each declaration now. `DECL_WEAK` is empty for MSVC |
| MSVC without `/utf-8` | It reads the source in the code page of Windows. Full-width and Japanese text breaks, and two `case` labels in `RPSysStringUtility.cpp` became equal | `CMakeLists.txt` sets the option |
| MSVC with `(GXColor){...}` | This is C, not C++ | Write `GXColor{...}`. Done in all C++ files. `RFL_MakeTex.c` is C and keeps it |
| `RPBoxGlove.cpp`, `CalcMotion` | A `case` jumped over variables that get a start value | Fixed. That `case` has its own braces |
| `homebuttonMiniLib`, `HBMApi.h` and `HBMTypes.h` | They included other headers inside `extern "C"`. This stopped all six files of the library | Fixed. The includes are outside |
| `homebuttonMiniLib`, alarm callbacks | They cast the user data of the alarm from a pointer straight to a 32-bit number | Fixed. They go through `uintptr_t`. The data is a small number, not an address |
| `RPGolKCol.cpp` as 64-bit | Golf has its own copy of the collision loader, with pointers in 32 bits | Fixed. It works like `RPUtlKclHeader::Set` |
| Only `/we4302` and `/we4311` in MSVC | They find a pointer that becomes a 32-bit number, but not the way back. `snd_Util.cpp` and `db_mapFile.cpp` made pointers from 32-bit numbers without any message | `CMakeLists.txt` also has `/we4312` now. Small numbers in a `void*` go through `std::intptr_t` |
| MSVC without `/Zc:preprocessor` | `LINE()` in `assertion.h` does not expand correctly | `CMakeLists.txt` sets the option |
| The stack traces of `nw4r/db` | They read the stack and the registers of the PowerPC | Removed. The crash screen prints only the heading |

## Compiles, but would crash or misbehave

The compile check cannot find these. They come from code that assumes the object layout of the Wii.

| Where | Problem | State |
| --- | --- | --- |
| Bowling collision mesh | `BvhEntryHeader` and the struct in `RPBowKCol.cpp` described the same memory with different sizes. The loader would write past the end on 64-bit | Fixed, one type |
| Bowling collision contacts | The same with `RPBowWallContact`, which had no room for a 64-bit pointer | Fixed, one type |
| `RPBowChallengeDataManager.cpp` | Copied obstacles through a record with a 4-byte gap for the vtable pointer | Fixed |
| `RPBowCtrl.cpp`, sounds | Called them through numbered vtable slots, and reached a private handle at offset `0x928` | Fixed. It calls `startSound`, `set3DPosition` and `startSystemSeWithRemote` |
| The aim state of Bowling | `RPBowCtrl.cpp`, `RPBowScene.cpp` and the game flows each had their own layout. On 64-bit the scene allocated too little memory, and clearing the values overwrote half of the vtable pointer | Fixed, one type in `RPBowCtrl.h` |
| `RPBowCtrlReset` | The game flows declared the last two arguments the other way round. This works on PowerPC, where floats and integers use separate registers, but not on the PC | Fixed, one prototype |
| `RPBowLaneIsPathLeftOfPins` | Returns `bool`, but `RPBowCtrl.cpp` declared `int`. The upper bits are undefined on the PC | Fixed |
| `extern "C"` functions in general | Each file declares them itself. The linker does not notice different arguments or return types | Open. Move the prototypes to shared headers |
| `RPBowSequenceCommon.h`, `RPBowSequenceCamera` | The game flows wrote to the camera at fixed offsets. All seven were right as 32-bit and wrong as 64-bit (checked with `static_assert`) | Fixed. They use `RPBowCamera` and its `ctSub`. Not run yet |
| `RPBowLane.cpp`, `RPBowSoundObject` | Had its own copies of this class and of `TRPSndStopObject`, without two virtual functions. It also set the remote flag at offset `0x80`, moved the sound through a numbered vtable slot, and read the sound player at a fixed offset | Fixed. It uses the class in `RPBowSoundObject.h`. Not run yet |
| `RPBowNPC.cpp`, `RPBowPin.cpp`, `RPBowPlayer.cpp` (`RPBowSoundView`) and `RPBowSequenceChallenge.cpp` (`RPBowLaneSound`) | Called the sound object through numbered vtable slots, behind `0x78` bytes of padding | Fixed. They call `set3DPosition` (slot `0x48`) and `startSound` (slot `0x60`). The slots were compared with the original vtable. Not run yet |
| `RPBowLane.cpp`, pin and ball | Read and wrote both at fixed offsets. The replay copied the pins through a struct with 4-byte pointers. The debug recorder read the ball the same way | Fixed. They use `PinPhysicsBody` and public functions of `RPSportsUtlModelRigid` |
| `RPBowLaneGetStandingPins` | Returned `RPBowPinBits`, but the callers declare `PinStatus`. MSVC puts the return type into the symbol name | Fixed. It returns `PinStatus`, and `RPBowPinBits` is gone. The MSVC symbols of the function and its four callers match |
| `RPUtlDohCollision.cpp`, `RPUtlKclOwner` | Expects a pointer at offset `0x44` of another object | Open |
| `RPBowLaneCollision.h`, `RPBowPinHitState` and `RPBowBallView` | Described the pin and the ball with fixed padding | Fixed. Both are gone |
| Effect files: `EmitterResource`, `TextureData`, `ParticleParameterDesc`, `EffectProject`, `TextureProject` | File structs with pointers, so all five had another size on 64-bit | Fixed. Pointers are numbers of `port/PortAddress.h`. The two projects are objects outside of the file (`port/PortSideData.h`) and point to `ProjectData` in it |
| `g3d_resmat.h`, `ResTexPlttInfoData` | File struct with two pointers, 64 bytes on 64-bit and 52 in the file. The second texture of a material was read at the wrong place | Fixed. The code only asked whether they are set, so the fields are flags now |
| `g3d_resanmtexpat.cpp`, texture patterns | Used slots of 4 bytes in the file as arrays of `ResTex` and `ResPltt`, which hold a pointer | Fixed. The slots hold numbers of `port/PortAddress.h` |
| `g3d_resmat.h`, `ResMatData` | Had the texture and palette objects inside the file data. Those of Aurora are larger | Fixed. They are outside of the file, see `port/PortSideData.h`. A `static_assert` checks the offsets behind them |
| `eggShadowTexture.cpp:220` | Calculates with a `void*`. MSVC accepts it, Clang does not | Open |
| `RPGrpModelAnmImplement.cpp` | Four template functions are specialized after their first use. MSVC accepts it, Clang does not | Open |
| All loaders | Game data is big-endian and is read in place | Common formats done, see the last section. The files of the sports are open |
| `RPBowScene.cpp`, `RPBowLightMapView` | Reads the texture manager of the light maps at the fixed offset `0xC`. Bowling crashes here while it loads | Open, next |
| `ef_memorymanagertmp.h`, `AssignObjectID` | Cast from `void*` to `LinkedObject`. MSVC puts the vtable pointer in front of that base, so the number went into the link of a list | Fixed, it casts to the real class |
| `RFL_Model.h`, `RFLi_Types.h` and others of the Mii library | Room for structs with 4-byte pointers | Fixed |

**Other file structs with pointers, 2026-12-25:** MSVC printed the layout of every class in every source file (`/d1reportAllClassLayout`) as 32-bit and as 64-bit. About 570 plain structs change size. Going through the names, only the ones above describe file data, and the rest are objects in memory. A search for arrays of pointers in file data found only the texture patterns. The fixed structs have a `static_assert`. The code was tested with small files made for the test, at both sizes. No real game file was loaded.

To find candidates in Bowling and `RPUtility`: `git grep -nE "u8 _[0-9A-F]+\[0x"`.

## Linking Bowling, 2026-12-25

`tools/link_check.py` links Bowling and `RPUtility` without a `main`. The linker misses 351 symbols, the same number as 32-bit and 64-bit, and finds nothing defined twice. This is only the first layer: the files that define them need more symbols. The full list is written to `build/64-Release/missing.txt`.

| Count | What | Where it has to come from |
| --- | --- | --- |
| 323 | 227 of the game, 49 of EGG, 44 of NW4R, 3 others | Files in `src` that already compile as 64-bit |
| 28 | Wii SDK: 17 `PS`/`C_` math functions, 6 GX functions and `GXDrawCylinder`, 3 OS time functions and the GX pipe `WGPIPE` | Platform code, not written yet |

The first link also found six wrong declarations and two double definitions. They are fixed:

- `gPinSplitMinSpeed`, `gPinStandMoveLimit`, `gLaneXOffsets`, `gRPBowIdleAnmActionCount` and `gLayoutSport` were declared with another type or linkage than their definition. Each has one declaration in a shared header now, so the compiler reports a mismatch.
- `RPBowLane.cpp` called `RPBowDebugRecord::addEvent` by the name that the Wii compiler gave it. It is a normal call now.
- The destructors of `RPUtlVec3` and `RPSportsUtlModel` are defined once.

MSVC compiles 735 of the 737 other files in the build (with `src/main.cpp`), as 32-bit and as 64-bit. The other two need data from the disc: `RPSndStaticMgr.cpp` and `RPSportsStrapArchive.cpp`.

## Linking the whole source, 2026-12-25

`tools/link_check.py --others` links every file that compiles, with `src/main.cpp`. Nothing is defined twice. The full list is in `build/<bits>-Release/missing_all.txt`.

As 32-bit and as 64-bit, 836 of 838 files compile, and the linker misses the same 396 symbols. Before the thread functions it was 427:

| Count | What | What to do |
| --- | --- | --- |
| 391 | Wii SDK, see [sdk_functions.md](sdk_functions.md) | Platform code |
| 5 | Four functions of `RPSndStaticMgr`, and `gStrapArchive` | Load the two files from the player's disc |

Before, 15 files did not compile as 32-bit and 37 as 64-bit. The other 35 are fixed:

| What | Fix |
| --- | --- |
| PowerPC assembly in `nw4r/g3d` and `nw4r/db` | Plain C++, or removed (stack traces) |
| Pointers in 32-bit fields of game memory: sound callbacks, replay keys, the cameras in the object settings, the Mii database | The fields are real pointers or `uintptr_t` |
| Pointers written into file data: fonts, texture palettes, the Golf collision | The file keeps its offsets. The code makes the pointer when it reads |
| Pointers in formats that only have 32 bits: display lists, the sound DSP, the name tables of effects | `port/PortAddress.h` |
| Small numbers sent as a pointer | They go through `intptr_t` or `uintptr_t` |

Two bugs of the original are kept, each with a comment. `g3d_calcview.cpp` uses the wrong value for the Z of one billboard axis. `db_exception.cpp` prints `+Inf` and `-Inf` the wrong way round.

The first link of the whole source also found nine defects. They are fixed:

| Name | Problem | Fix |
| --- | --- | --- |
| `BOX_EDGES` | Declared as 12 `Edge` values with C linkage, defined as 24 `u8` with C++ linkage | One type and one declaration. The values are the same |
| `RPSportsPTMenuBgModel::LoadResource` | Called by the name that the Wii compiler gave it | A normal call |
| `gStrapArchive` | Declared without `const` in the file that uses it | One declaration in `RPSportsStrapArchive.h`. `EGG::Decomp` takes `const` input now |
| `AnmObj::Release`, `FileStream::Seek`, `RPUtlLoadSaveDataScene::UserDraw` | Virtual functions without a definition | Pure virtual. Every class that the game creates has its own version |
| `HomeButton::~HomeButton`, `Controller::updateSound` | Only `HomeButton::deleteInstance` and `update_sound` used them, and nothing calls those | All four are removed. The original program does not contain them |
| Constructor of `RP_DEBUG_STUB_0` | No definition | Empty constructor and destructor, like `RP_DEBUG_STUB_1` |

Three source files are copies of code in another file, so `CMakeLists.txt` leaves them out: `RPGrpModelMisc.cpp`, and `ef_drawstrategybuilder.cpp` and `ef_emform.cpp` directly in `src/nw4r/ef`. The decompilation does not build them from there either.

The linker finds only names. It does not find code that reads the Wii's hardware or memory at a fixed address.

## Not tried yet

- A sport other than Bowling
- Playing with a real Wii Remote. The code is there, see [wii_remote.md](wii_remote.md)
- A Mii from a Wii. The database of the port has the byte order of the PC, so a `RFL_DB.dat` from a Wii cannot be read there. Since 2026-12-26 the folder `miis` takes it, see below

## Threads and interrupts, 2026-12-25

`src/port/PortThread.cpp` has the 31 functions of the Wii SDK for threads, mutexes, messages, alarms and interrupts.

- Every `OSThread` has a thread of Windows, but only one runs at a time. The most important one that is ready runs, as on the Wii. The game shares data between threads without a lock, so it needs this.
- Threads change only inside of the OS functions. Alarms and posted interrupts also run only there, or while all threads wait. The Wii can interrupt a thread at any place.
- A thread that works long without an OS call therefore delays the sound thread. Waiting for Aurora was such a case, see [Gaps in the sound](#gaps-in-the-sound-and-eyes-of-the-miis-2026-12-25).
- Five loops waited for an interrupt without an OS call: `SoundSystem` (two), `GraphicsFifo`, `db_mapFile.cpp` and `RFLWaitAsync`. They call `OSYieldThread` now. The search went through the loops with an empty body and the ones that ask for a status.
- `OSThread::val`, the result of a thread, was a `u32`. It is a `void*` now.

The test ran alone, without game code, at both sizes: order by priority, inheritance of priority by a mutex, full and empty queues, cancelling a thread in every state, 12,000 steps of four threads with alarms and posts from outside, and two wrong uses that stop the program. It passed 336 times in a row, also with 24 copies at once and next to a compiler. Before that, one run under heavy load counted two failed checks and then hung. The hang was a mistake in the test. Which checks failed is not known, probably the limits for the time of alarms. On an idle PC, alarms were at most 0.6 ms late. A change of threads takes about 10 microseconds.

## Small platform parts, 2026-12-25

The first game code ran, in a 64-bit test program with Aurora: `EGG::Heap` and `ExpHeap` in the memory areas of the port, `RomFont`, `AxManager`, `AxVoiceManager` and `AxVoice`. The game itself has not started yet.

| File | What it does | Choices |
| --- | --- | --- |
| `PortMath.cpp` | 19 matrix, vector and quaternion functions | Our own instead of calls to Aurora, so the 32-bit build has them. The Wii rounds once where the PC rounds twice, so the last bits can differ |
| `PortSystem.cpp` | Memory areas, settings, reports, reset, power, processor | 48 MB for MEM1 and 128 MB for MEM2. The Wii has 24 and 64, but pointers are larger here. Settings: widescreen, English, stereo, progressive. Shutdown and return to the menu end the program |
| `PortFont.cpp` | The font of the Wii's system | The original belongs to the console. This one is drawn with Arial of Windows, in cells of 24x24 pixels. The size of the letters was not compared with a Wii |
| `PortSound.cpp` | AI and AX | The callback comes every 3 ms. It had no mixer at first, see "Sound" |

- **`operator new`:** the game replaces it. Aurora used it before `main`, the game had no heap yet and stopped itself. Aurora is a DLL now and keeps its own. The DLL exports 764 functions and 5 variables. The game cannot use four of the variables (`GXNtsc480IntDf` and other screen modes), so the port has to define them.
- **Late alarms:** if the game makes no OS call for a while, the missed sound frames follow at once, up to 10 (30 ms). More than that is left out, so music would get slower.
- **Fixed heap sizes:** some heaps of the game have a fixed size, such as the system heap with 6 MB. Objects with pointers are larger on 64-bit, so one of them could be too small. This has not been tried.
- Nothing calls the callbacks for the power and reset buttons yet. Closing the window should do it.

Tests, 0 failed: 42,698 checks at both sizes, 24 times more with four at once. They compare 4,000 voices with a model that moves by single samples. 100,122 checks as 64-bit with Aurora: the math agrees to 0.0000004, and 8,000 samples at 16 kHz end after 501 ms in all three formats. The older tests for threads, materials and effects still pass. No real game data was used.

## Graphics pipe and screen timing, 2026-12-25

`src/port/PortGraphics.cpp` and `src/port/PortVideo.cpp` have the rest of GX and VI. [aurora.md](aurora.md) explains the graphics pipe. 25 symbols fewer are missing with Aurora: 59 of 84.

**Test.** A 64-bit program with the real objects of the whole game called `RPSysSystem::initialize` and then the game's own `beginFrame`, `beginRender`, `endRender` and `endFrame`. It ran hidden (53 checks) and with a window (56 checks), all passed. It is not in the repository.

| What | Result |
| --- | --- |
| Vertices as `f32`, `s16`, `u16`, `u8`, colors as RGBA8, RGB8 and RGB565, vertices by index | Right place and color |
| Recorded display lists, called with `GXCallDisplayList` and `GXFastCallDisplayList` | The same |
| A shape through `ResShp`, material color through `g3d_gpu.h`, a quad of `EGG::DrawGX`, text of `ut::TextWriter` with the system font | The same. The shape was synthetic, not from a model file |
| Speed | 16.68 ms per frame, 17.8 ms at most, a new picture every frame |
| Black screen, closing the window, end of the program | Work. Closing calls the power callback of the game |
| Fog table, draw sync, retrace callbacks and counter | Work |

The older tests for threads, platform parts, effects, materials and sound classes still pass.

**Errors found in the source:**

- `ut::Color` and three other places read a color as `u32` straight from memory. On a PC this swaps red with alpha and green with blue. The number is `0xRRGGBBAA` everywhere now.
- `TextWriterBase::Printf` printed its empty buffer instead of the text. The decompilation has the same line. The debug console of `nw4r/db` uses it. `RPSysTextWriter` has its own version.
- `RPUtlDraw.cpp` ended strips and lines without `GXEnd`. This does nothing on a Wii, but Aurora stops the program.

**Choices, which can be changed:**

- The window is 1280x720, and the picture is stretched to it. Other window shapes distort it.
- The TV is NTSC and progressive. The retrace runs at 59.94 Hz, whatever the monitor does.
- A picture appears when the game copies it, about one retrace earlier than on a Wii.
- Drawing waits until new shaders are ready. This can cause short hitches, but nothing is missing on the screen.
- A minimized window pauses the game.
- If the game does not react to the first close, the second one ends the program.

**Open:**

- No real model, texture or layout from the disc was drawn. The loaders do not swap the byte order yet.
- `GXSetZTexture` does nothing in Aurora, so effects that write depth from a texture will be wrong.
- Only one PC was tested. Nothing was compared with a picture from a Wii.

## The game starts, 2026-12-25

`wii-sports.exe` runs the original `main` with the owner's disc image. `link_check.py --aurora` finds no missing symbol. All runs were hidden (`--hidden`), because the screen of the PC was locked. The pictures were saved and looked at.

| What | Result |
| --- | --- |
| Strap screen, title screen | Shown, with the moving background |
| "Create a save file for Wii Sports?" | Yes creates `RPSports.dat` and `banner.bin`. The next start loads the file and does not ask again |
| Main menu, number of players, choice of Mii, hand, safety notice | Shown, with text, pointer and buttons |
| Faces of the Miis | They were white. Fixed, see "The colors of the Miis" |
| Bowling | Crashed while it loaded. Fixed, see the next section |
| The other sports, training, fitness | Not tried. For Boxing and Tennis only the number of players was opened |

**New files in `src/port`:**

| File | What it does |
| --- | --- |
| `PortNand.cpp` | Save data as files in the folder `save` next to the program, with the paths of the Wii |
| `PortDevice.cpp` | Stand-ins for pairing, Mii data on the remote, the message board, ESP, VF and the voice codec of the speaker |
| `PortDisc.cpp` | Opens the disc image, checks for `RSPE01` revision 1, reads the two data blocks from `main.dol` |
| `PortEndian*.cpp` | Turns the numbers of the game files |
| `PortCrash.cpp` | Prints the place and the stack of a crash |
| `PortOptions.cpp` | The path of the disc image, and `--hidden`, `--pictures` and `--play` for tests |

**Choices, which can be changed:**

- Save data: there is always enough room. A "safe" write goes to a copy, which replaces the file when it is closed.
- Pairing always finds nothing. The remotes come from Aurora: mouse, keyboard or gamepad. Since 2026-12-26 also from real ones, see [wii_remote.md](wii_remote.md).
- The message board always answers with an error, so the game writes no messages.
- `OSReport` prints to the error output. In the original it does nothing.
- The game shows guest Miis only, because the Mii database starts empty. Since 2026-12-26 the folder `miis` fills it.

**Tests:** save data 156 checks at both sizes, 0 failed. The older tests for threads (5,691), platform parts (42,698), effects (100) and materials (6,178) pass at both sizes, those with Aurora (100,122) and drawing (53, hidden) as 64-bit.

**Open:**

- The log says once that the size of a picture that was read back does not fit (1,228,800 bytes, not 1,167,360). This comes from `--pictures`, when the game changes the size of the picture.
- The log says "Sound Archive is already opened" when a scene starts. Not looked into.
- The picture was not compared with a Wii. Only one PC was tested.
- Nothing was tried in a window with a real mouse in this version.

## Bowling loads, 2026-12-25

Bowling with one guest Mii loads and shows the lane. One hidden run stood at "Starting the game" for half a minute and did not stop (82 seconds in all). Another run pressed A and B and went on to the first throw. It ran until the test ended it after 72 seconds. The pictures were looked at.

| What | Result |
| --- | --- |
| Lane, pins, ball racks, seats, people in the background, reflections, shadows | Shown |
| Score sheet, pin display, aiming line, help texts | Shown |
| Miis in the scene | They were much too dark. Fixed, see "The colors of the Miis" |
| Throwing a ball | Works since the next section |
| Two to four players, Pro balls, the three training games | Not tried |

**Errors found and fixed, in the order of the crashes:**

| Where | What was wrong |
| --- | --- |
| Light map, director, score, accelerometer, player | Views of real objects with the offsets of the Wii, or padding over the vtable pointer. They use the real members now |
| `EGG::Frustum` | Bowling had its own copy of it (`CameraProjection`) |
| `RPBowPinSetup`, `RPBowPinDebugDraw`, `RPBowRigidPush`, `RPUtlDrawIsInView`, `RPUtlAccComplementerFillSpikes` | Declared with the arguments in another order, or with other types. Works on PowerPC only |
| `RPSportsLytAButtonMakeVec3`, `RPUtlMathLibRotate` | One got a struct by value but took a pointer. The other did not return the address of its result |
| `EGG::AnalizeDL` | Read display lists in the order of the PC. It also went past the end of a full list, because it waits for a zero byte. On the Wii the next byte is zero |
| `RPUtlDraw.cpp` | A view of `RPGrpModel` and its materials for the colors of balls and shadows |
| Light sets of scenes (`PortEndianModel.cpp`) | The names of the lights count from the list, not from the light set. The converter damaged the names, and no light was found |
| Matrix arrays of shadows (`g3d_state.cpp`) | Shadows have no normals, but their display lists load normal matrices. Aurora stopped, because the old array was too small. They get the position matrices now, and nothing uses the numbers |

**Files that are turned now:** the collision (`.kcl`), `BowExcelGlobal.bin`, `GateChallengeData.bin` and `TrialData.bin`. In a collision file, the unused first number of a list can be the last half of a block. It must stay as it is.

**Checks:** 855 files compile as 32-bit and 64-bit, and nothing is missing with Aurora. Clang: only the two known files have errors. The older tests pass: threads, platform parts, effects, materials, save data, Aurora and drawing.

**Open:**

- The prototypes were compared by a script that only knows simple types. It finds a wrong order, but not two swapped arguments of the same type.
- Nothing was compared with a Wii.

## The first throws, 2026-12-25

A step for `--play` can have three more numbers now: the acceleration that the remote measures, in G. Between two steps the value changes evenly. Without the numbers the remote lies flat. `tools/bowling_steps.py` writes the steps for a swing of the arm.

| What | Result |
| --- | --- |
| Swing, walk of the player, release | Works. The game measured 2.9 G for a swing made with 3 G |
| Straight throw (`--turn 0`) | The ball rolls straight. 9 pins fell in one run and 8 in another |
| Throw with a push to the side (`--turn 0.4`) | The game measured a twist of 0.18 and gave the ball a spin. As the second throw it passed the pin that was left |
| Fallen pins, sweeper, replay, "9 pins", score sheet, pin display, second throw | Shown |
| A whole game | Works since the next section |
| Left hand, two to four players, training games | Not tried |

**Error found and fixed:** a straight ball curved into the gutter by itself. `RPSportsUtlModelRigid::CalcContact` returns early when the push is zero, and the original does not set its results then. The callers add them to the speed and the spin of the ball, so the ball got what was on the stack. The results are zero now. It only happens when the push is exactly zero. The scripted swing does that, a real remote hardly ever. What a Wii gets in this case is not known.

**Checks:** 855 files compile as 32-bit and 64-bit, and nothing is missing with Aurora. The Debug build compiles. Clang: only the two known files have errors. The older tests pass.

**Open:**

- The number of fallen pins was not compared with a Wii.
- The same steps gave 9 and 8 pins. The steps go by the clock and not by the frame, so the swing is a little different in each run. This is the likely reason, but it was not proven.
- The swing is computed. No real remote was used, and all runs were hidden.

## A whole game of Bowling, 2026-12-25

`tools/bowling_steps.py --game` writes the swings for ten frames. No game code had to change, and no run crashed. The pictures were looked at, one for every 6 seconds of the game.

| Run | Result |
| --- | --- |
| Straight throws | Ten frames, 82 points, then the scorecard. The script had no more input there |
| Aim moved with the D-pad | A spare in the second frame, counted correctly (25 after the next ball). A swing came too early, so the last ball was missing |
| Harder throws with spin | A strike in the second frame, counted correctly (25 after two more balls). Then "Game Finished", the skill level, "Quit", and the menu for a new game |

**Compared with the rules in the code:** the pins of the last run give 82 points and a skill level of 116.9. The game shows 116.

**`--speed N`** runs the clock of the game faster: the screen, the alarms and the samples of the remote. At 3, this PC keeps about 60 frames per second of the game, and 48 at the lowest. At 6 it fell to 24, and swings were lost.

**Checks:** 855 files compile as 32-bit and 64-bit, and nothing is missing with Aurora. Without Aurora, 217 symbols are missing, one more than before: `PortAuroraSetSpeed`, which is part of `aurora.dll`. The Debug build compiles. Clang: only the known files have errors. The older tests pass.

**Open:**

- A strike or a spare in the last frame, which gives a third ball. The perfect game. "Play again".
- The save file was not looked at after a game. Guests have no records.
- The steps go by the clock and not by what the game shows. A long replay can swallow a swing, so the script has four throws more than a game needs.

## The colors of the Miis, 2026-12-25

The faces were white in the menus, and in Bowling the clothes and the skin were nearly black. Both came from the same light. The game does not light a Mii with the lights of the scene directly. It draws two small pictures of a shaded ball first, the light maps, and looks up the light in them.

There were four faults, two in Aurora and two in our source:

| Where | What was wrong | What it looked like |
| --- | --- | --- |
| Light maps (`eggLightTextureManager.cpp`) | The game draws them below the picture, in lines 456 to 528 of the Wii's frame buffer. The one of Aurora ends with the picture. They are drawn into a separate buffer now | No usable light map |
| `GXSetTevOrder` in Aurora | A TEV stage without a texture coordinate still changed the texture size of coordinate 0. The light maps use that one to bend the picture of the ball | Wrong patterns in the light maps |
| TEV registers in Aurora | A stage that wrote only the color of a register counted as writing its alpha too. The alpha that the game had set was lost, and it holds the strength of the light | Black bodies and hands |
| `RFLSetCoordinate` (`RFL_Model.c`) | It took the axes apart in the byte order of the Wii, and one byte was never set. On the PC, that byte decided the shape of the head | Heads that were flat or turned inside out, different in each run |

The fixes for Aurora are in `tools/aurora.patch`, see [aurora.md](aurora.md).

| Tested | Result |
| --- | --- |
| Six guest Miis in the menu | Right colors, faces and hair in four runs out of four. Before the last fix, it was right only now and then |
| The player and the people in the background of Bowling | Skin, clothes, hands and shoes have their colors |

A scripted game of ten frames went through with the new code and into a second game, without a crash.

**Checks:** 855 files compile as 32-bit and 64-bit, and nothing is missing with Aurora. Without Aurora, 219 symbols are missing, two more than before: `GXCreateFrameBuffer` and `GXRestoreFrameBuffer`, which are functions of Aurora itself. The Debug build compiles. Clang: only the known files have errors. The older tests pass. The patch was tried on a clean copy of Aurora's source.

**Open:**

- The colors look right, but they were not compared with a Wii.
- All runs were hidden, with guest Miis only. A Mii with a beard or a mirrored haircut was not looked at. One person in the background has glasses, and they look right.
- Miis in the other sports were not looked at.

## Sound, 2026-12-25

The game plays its music, its sounds and the reverb. The owner has listened to it once, see the next section. Nothing was compared with a Wii.

| File | What it does |
| --- | --- |
| `PortSound.cpp` | The functions of AI and AX that the game calls, and the clock of 3 ms |
| `PortSoundMixer.cpp` | Plays the voices: three sample formats, loops, streams, pitch, volume, filters, three buses for effects, stereo and surround |
| `PortSoundOutput.cpp` | Sends the sound to the default device of Windows (WASAPI), about 40 ms late, and writes WAV files |
| `src/revolution/AXFX` | Reverb, chorus and delay, from the decompilation (CC0) |

| Tested | Result |
| --- | --- |
| Real sound files | After 515,092 and 39,668 samples, the decoder arrives at the values that the files hold for their loops |
| Mixer alone | 69 checks at both sizes, 0 failed: tones, loops, streams, fades, filters, limiter, effects. Stopping a voice makes no click |
| Speed | 96 voices take 0.09 ms of the 3 ms as 64-bit, and 0.2 ms as 32-bit |
| Game in real time, 72 seconds | No gap in the output. That run sent silence to the device, so nobody heard it |
| Reverb in Bowling | It gets sound and returns sound |
| Whole scripted game of Bowling | Sound from the start to the end, 634 seconds of the game's clock at three times the speed. No crash. 88 points and skill level 119, then a second game. 78 samples in all reached the highest value |

**`--sound FILE`** writes what the game plays to a WAV file. It works with `--hidden` and `--speed`. These two turn off the sound of the PC. Never put such a file in git.

**Choices, which can be changed:**

- **Sounds of the remote come from the TV.** Aurora reports the speaker with volume 0, and the game has its own answer to that. It plays the TV version of each sound, which the sound files have for all of them. The remote sounds of the Home Menu stay silent. Since 2026-12-26 the game always takes the volume as 0, because the player can change it in the Home Menu. Changed on 2026-12-27: a real remote plays them itself, see [the speaker](#the-speaker-of-the-remote-2026-12-27).
- The filters for the pitch are our own, not the tables of the Wii, so high tones can differ a little.
- If the sum of all voices is too loud, our own limiter turns it down for a moment.
- The effects come back at once. On the Wii they are a few milliseconds late.
- The small delay between the ears (ITD) is left out. No code of the game sets it.

**Found on the way:** Bowling asks for a chorus, but the original does not set enough memory aside for it. It fails here as it must on the Wii.

**Checks:** 866 files compile as 32-bit and 64-bit, and nothing is missing with Aurora. Without Aurora, 219 symbols are missing, as before. The Debug build compiles. Clang: only the known files have errors. The older tests pass.

**Open:**

- Compare it with a Wii.
- Only Bowling and the menus were tried. The other sports were not.
- Surround sound and changing the device while the game runs were not tried with the game.

## Gaps in the sound and eyes of the Miis, 2026-12-25

The owner played the game and reported three things: a crack when the intro starts, short stops of game and sound in Bowling, above all at the pins, and Miis with dots in the eyes and jagged parts behind the head.

**Gaps in the sound.** Aurora makes a shader when the game first needs it. That takes from a few milliseconds up to about a second, and the game waited for it. The game makes its sound 3 ms at a time, with alarms that only run between OS calls. The output has 40 ms in store, so each longer wait was a gap. After a while all shaders were in the cache, and the gaps were gone.

| Change | File |
| --- | --- |
| `PortInterruptWait` runs a function that waits. Alarms and more important threads of the game go on in the meantime | `PortThread.cpp` |
| Showing the picture and `GXDrawDone` use it | `PortVideo.cpp`, `PortGraphics.cpp` |
| The command buffer of Aurora starts with 4 MB. With 64 KB it had to grow in Bowling, and growing waits for the drawing thread | `tools/aurora.patch` |
| The shader cache is in the folder `cache` next to the program. It was in the user's `AppData` folder | `PortAurora.cpp` |

Measured in real time from the start to the first throws, hidden, with an empty shader cache: 10 gaps before, 1 with the first two changes, and none with all of them, in two runs at the same time. The crack at the start was such a gap: the recorded sound has no click there. The picture can still stop for a moment at a new shader.

**Eyes.** `RFLiMakeTexture` draws eyes, mouth and other parts into the face, and then frees their pictures. On the Wii the chip has read them by then. Aurora reads them later, on its own thread, and found other data. A `GXDrawDone` before the memory is freed fixes it. The noise showed in a run with `--scale 2` before the change, and in none of three runs after it, with about 40 Miis each.

**Hair of Guest A.** The jagged edge behind the head is the hairstyle. Drawn directly from the disc's data, without Aurora, the head has the same outline. In all six guest hairstyles, the surfaces fit their normals (96 to 100 percent), and the models are closed or nearly closed.

**`--scale N`** draws with N times the lines and columns of the Wii. Do not use it together with `--speed 3` for a script: the game got too slow, and the buttons of the script came at the wrong time.

**Checks:** 866 files compile as 32-bit and 64-bit, and nothing is missing with Aurora. Without Aurora, 220 symbols are missing, one more than before: `VISetFrameBufferScale`, which is part of `aurora.dll`. The Debug build compiles. Clang: only the known files have errors. The test for threads has new checks for `PortInterruptWait` (about 6,400 in all, 0 failed), and the older tests pass. A whole scripted game at three times the speed ran through: ten frames, skill level 145, then back to the menu.

**Open:**

- The owner has to listen again.
- The light on the hair was not compared with a Wii.

## Training games, four players and the debug menu, 2026-12-26

All runs were scripted and hidden, at three times the speed.

| What | Result |
| --- | --- |
| Picking Up Spares | Stages, misses, the result, "Try again" and "Quit" work. It unlocks Power Throws |
| Power Throws | All ten stages, 10 to 91 pins, 516 points and a silver medal. It unlocks Spin Control |
| Spin Control | Barriers stop the ball, a ball with spin goes around them. Two stages were cleared with the switch of the debug menu, and one by a real hit |
| Four players | All ten frames, with a third ball in frame ten, the skill levels of all four, and "Play again" |
| Debug menu of Bowling | Opens with `--debug-menu`. "Always clear" works, and the demo camera editor plays its first flight |

Four things had to change:

| What stopped | Why | Change |
| --- | --- | --- |
| Picking Up Spares crashed while it loaded | A training scene builds two lanes in one work buffer, with room for 91 and for 10 pins. The pins are larger on 64-bit. The `static_assert` counted only one lane | The buffer has 0x18000 bytes, not 0x12000, and the check counts both (`RPBowLane.cpp`) |
| Power Throws stopped the program | A material of the ball return uses a second texture coordinate that it never makes. Aurora does not allow that | Such a stage uses coordinate 0, see [aurora.md](aurora.md) |
| `--play` ended early in the game of four players | It had room for 8,192 steps | 65,536 |
| The debug menu showed wrong letters | Its text is Japanese and the source is UTF-8. The system font of the port had only Western letters | The font reads UTF-8 and has the 191 Japanese characters that the texts in the source use, drawn with MS Gothic of Windows (`PortFont.cpp`) |

**Checks:** 32-bit and 64-bit compile, and nothing is missing with Aurora. Without Aurora, 220 symbols are missing, as before. Bowling alone misses 357, one more than before: the switch for the debug menu. The Debug build compiles. Clang: only the known files have errors. The older tests pass.

**Open:**

- The result of Spin Control after the last stage, and the medals other than silver, were not seen.
- A game with two or three players was not tried. Four players used one remote. Several remotes were not tried.
- The scripts for the training games are not in the repository.
- Nothing was compared with a Wii.

## Real Wii Remote, 2026-12-26

**A real remote connects.** The owner paired one (RVL-CNT-01) with `--pair-remote` while holding 1 and 2. It sends about 100 reports per second. On a table it measures y -1.00, x -0.04 and z 0.04 G, with the calibration from its memory. The buttons 1 and 2 arrive. The other buttons, rumble, the pointer and the game were not tried with it. [wii_remote.md](wii_remote.md) has the steps for a real test, and how the code works.

| Test with a program that acts like a remote | Result |
| --- | --- |
| Pointer: 600,000 random samples with roll, shaking, hidden ends of the bar and lamps, against the KPAD code of the Wii | A pointer at the same samples. The places and distances differ by less than 0.00001 |
| Start, calibration (first copy, second copy, none), camera settings, lamps | Right |
| All eleven buttons, acceleration on three axes, rumble | Right |
| An answer that gets lost, a remote that goes silent or away and comes back, a second one, an empty place of a DolphinBar | Right |
| The game itself with the fake remote, in real time: menus, player, hand, three throws | It runs. The hand is at the same places as with `--play`. The first throw is a strike in both |

In all, 1,039,705 checks, 0 failed. The test programs are not in the repository. They contain code of the decompilation's KPAD.

The game rumbles with its own pattern when a remote connects, and on the buttons of the menus.

**Checks:** 32-bit, 64-bit and Debug compile, and nothing is missing with Aurora. Without Aurora, 225 symbols are missing, five more than before: the new functions in `aurora.dll`. Bowling alone misses 357, as before. Clang: only the known files have errors. The older tests pass.

**Error found and fixed:** the first pairing hung. Windows does one thing at a time with a Bluetooth handle, and the code was sent with the handle that was still pairing. It has its own now (`PortPair.cpp`). Before that, the remote was in Windows without a code. It looked fine there, but the remote only flashed.

**The window for pairing** (`--remotes`, `PortRemoteWindow.cpp`) takes its pictures and letters from the disc: the remotes from `rimoconEntry.arc` and `homeBtn_ENG.arc`, the letters from `US/Font/font.carc`. The font of the HOME menu cannot be used, because it lacks digits and many capital letters. A test ran it hidden, with programs that act like remotes and like the Bluetooth of Windows: one remote with 1 and 2, one with the red button, a lost remote, a PC without Bluetooth, "Start game" with the hand of a remote, and Esc. The open back with the red button is drawn by the program since 2026-12-27 (`DrawBackDetails`), after a picture that the owner showed. Only its white body comes from the disc. Until 2026-12-27 one picture took 10 to 20 ms at 1280 x 720, 30 times per second, see [the five notes](#five-notes-on-the-pairing-window-2026-12-27). The order of the sounds was read from a list, not heard. The owner has used it with a real remote. Some sounds and parts of its look are still off, which is deferred.

The disc of Wii Sports has no sound for the screen with the strap in its lists of names.

**The end of the program** turns the remotes off (`PortPairDisconnect`). Without that they stay connected to Windows. Tested with two simulated remotes: Esc in the window, the close button of the game, and Ctrl+Break. The owner's real remote was disconnected once with the same request to Windows, from a script.

**Open:**

- The owner says that a real remote seems to work well in the game. The pointer with a sensor bar and the delay of 15 ms have no results of their own. Rumble works on the real remote, the owner says on 2026-12-27. Pairing with the red button was not tried.
- The look of the pairing window: the owner has not judged it. They chose its sounds on 2026-12-27.
- The "-TR" model, a DolphinBar, and more than one remote in the game.
- Nunchuk, for Boxing. The other sports do not need it.

## Baseball, 2026-12-26

The owner opened Baseball with a real remote. It mostly worked, with two faults. Both are fixed:

| What was wrong | Cause | Fix |
| --- | --- | --- |
| The VS screen was black. "Play ball" was missing too | Two causes. Aurora ignored `GXSetZTexture`, and the texture that clears the depth is a table of `u32`, whose bytes are swapped on the PC. It cleared the depth to "near", so nothing drawn after it passed the depth test | `tools/aurora.patch`. The tables in `eggDrawGX.cpp` and `eggAsyncDisplay.cpp` are bytes now |
| Double vision while the camera passes the line-up | Two causes. The mask of the blur read the wrong place, so the whole picture was blurred. And the blur takes four samples a few dots apart: in a large window they no longer touch, and look like separate pictures | `tools/aurora.patch`. `eggDrawPathDOF.cpp` makes the copy for the blur at the size of the Wii (`PortAuroraCopySmall`) |

**Tested hidden:** the VS screen, the explanation, the line-up at normal and double size, "Play ball", and a whole game against the CPU. The script swings and throws every two seconds. Three innings, strikes, outs, hits of the CPU, a run, the change of sides, "You lose", the skill level, and "Play again" up to the next game. No stop and no error message of Aurora.

**Two players and training, tested hidden later that day:** no stop and no visible fault, so no code changed.

- **Two players**, one pitches while the other bats: three innings with singles, runners on the bases, fouls, a diving catch and the change of sides, up to "Tie", the scoreboard, both skill levels and the next game. In a second game with strong swings, home runs count, with their fireworks.
- **Hitting Home Runs:** ten balls, 2 home runs of 485 and 587 feet. The result says 1,072 feet, which adds up. Weak swings with the same timing gave none.
- **Swing Control:** all three zones, the marks of the balls, the points, and "Try again" up to the next game. The record shows there.
- **Batting Practice:** all 30 balls, 18 hits, the counter of hits in a row, a bronze medal.

A script cannot time a swing by the ball. For these runs, a test copy of `RPBsbBatter.cpp` started the swing at the right moment. It is not in the repository. The power of the swing still came from the motion of the remote. One run with the real batter reached the result of Hitting Home Runs too, without a hit.

**Not a fault of the port:** in Hitting Home Runs, the camera can end up nearly inside the batter. The original places it behind the home plate, opposite to the ball (`RPBsbCamera::CalcBehind`). For a ball far to the right, a right-handed batter stands there.

**Not tested:** a hit with a real remote, and a left-handed batter. No run was compared with a Wii. Other effects with four samples, such as the glow of bright places, still copy at the size of the window.

**Not explained:** one run stopped in the menus, with a texture but without any texture coordinate ("unhandled tcg src 21"). It did not happen again in later runs. The shader uses zero for it now, and the stored shader of that run no longer stops the game.

**Checks:** 32-bit, 64-bit and Debug compile, and nothing is missing with Aurora. Without Aurora, 226 symbols are missing, one more than before: `PortAuroraCopySmall`. Clang on `src/port`, `src/egg/gfxe` and `src/egg/core`, 64-bit: only the known file `eggShadowTexture.cpp` has errors. The older tests pass. A whole game of Bowling still runs up to the next one.

## Tennis, 2026-12-26

Tennis started and played, but the game stopped at the first replay, after the first point.

| What was wrong | Cause | Fix |
| --- | --- | --- |
| The game stopped with `start >= 0.f && start <= 1.f` | The replay sets the sharp area of the picture to 100 units in front of the ball. If the ball is nearer to the camera than that, the depth is below 0. The Wii turns a negative float into 0 when it becomes a `u32`. The PC turns it into a huge number | `ConvertViewZToDepth` in `eggDrawPathDOF.cpp` stops at 0 |

The replay cameras of the other sports use the same function. I looked for the same fault in the rest of the source: the written casts by search, and the silent ones in `src/egg`, `src/nw4r` and `src/Pack` with a Clang warning. No other one looked harmful. Two were not followed to the end: the frame number in `RPBoxBoxer.cpp` (Boxing) and the corner of the picture in `eggScreen.cpp`, which would only matter below 0.

**Tested hidden:** a single game against the CPU, from the choice of places to "Match Point", the replays, "You lose", the skill level and "Play again". The first replay at double size, with a smooth blur. All three training games, with points, and each one opened the next. In the swings of the script, the push turns around the remote, because the game looks for that. A toss is the A Button.

**Tested hidden later that day.** Each match ran to its results, the skill level and the next choice of places. Nothing had to be fixed.

| Match | What was seen |
| --- | --- |
| Best of 3, one player, swings from the script | Deuce, "Break Point", a second game with the other side serving, "Match Point", lost 0 to 2 |
| Best of 5, one player | Won 3 to 0, "You win", skill level 138 |
| Single game, two players | The split screen, deuce several times, "Match Point", "You lose" and "You win" side by side |
| Best of 3, three players | The split screen. The first player has both characters of a side. Won 2 to 1 by the other side |
| Single game, four players | The split screen, a remote and a color for each player, deuce, "You win" and "You lose" side by side |

- Each player needs a remote. `--two-remotes` is now `--play-remotes N`, for up to four.
- In all but the first match, a test copy of the players hit the ball by itself and let every eighth one go. That copy is not in the repository. The serves came from the script.
- **Not a fault of the port:** light faces are nearly white at the forehead in the small pictures of the score. The game adds a second light map (`lm_1.bti`) to the color of the skin. With the numbers from the disc, the result is the color in the picture.

**Not tested:** a real remote. Nothing was compared with a Wii. The ball is half red and half yellow. That is the texture on the disc.

**Checks:** 32-bit, 64-bit and Debug compile, with the same number of missing symbols as before. Nothing is missing with Aurora. Clang on `src/egg/gfxe`, 32-bit and 64-bit: only the known file `eggShadowTexture.cpp` has errors. The line-up of Baseball, which uses the same blur, still looks right.

After the change of the option: the whole source compiles for 32-bit, 64-bit and Debug, with 226, 226 and 358 missing symbols as before. Nothing is missing with Aurora. Clang on `src/port`: no errors.

## Golf, 2026-12-26

Golf stopped while it loaded a course.

| What was wrong | Cause | Fix |
| --- | --- | --- |
| The game stopped in `RPUtlMapData::GetObjectNum` | The map of a course (`.pmp`: tee, hole, trees) still had the byte order of the Wii | `PortEndianMap` turns it when it loads |
| One run of about 35 stopped inside Dawn, in `CreateBindGroup`, while a training game loaded | Not proven. Aurora uses the graphics device from its command, render and shader threads. Dawn only guards the device against that when a program asks for it, and Aurora did not ask | `tools/aurora.patch` asks for `ImplicitDeviceSynchronization`. All three backends of this PC offer it. It costs no measurable speed. The stop was too rare to show that it is gone |

**Tested hidden:** Beginner, Expert and the nine-hole game for one player, and Intermediate for two players who share a remote. Each ran to its results, the skill level and the next game. The scorecard of the nine holes adds up: 88 strokes, 52 over par. All three training games ran to their result: Putting, Hitting the Green and Target Practice. Seen on the way: a birdie, bunkers, water, out of bounds, the maps, the wind, the grid on the green. Expert also ran for one minute at double size.

**Not a fault of the port:**

- The selection of a course has a black strip at the left edge in 16:9, 10 of 1280 pixels wide. The layout on the disc puts the parent pane of the picture at x = 18 and the picture at -18, and lets the parent shrink to 608/832 in 16:9. So the picture ends 4.9 units too far to the right. An old TV hid that.
- The window "Starting the game..." seemed to ignore A and B in some runs. In those runs the script pressed them before the window was open. A trace showed the window ready, and only A held. **Scripts have to repeat such presses for a long time:** loading takes real time, so with `--speed` the game gets behind the script.
- A hole ends with "Give up" at three times par.

**Not tested:** three or four players, and a real remote. The scorecard for two players was not in the pictures. Nothing was compared with a Wii.

**Checks:** 32-bit and 64-bit compile, 226 symbols are missing without Aurora as before, and nothing is missing with it. Debug misses 358 instead of 357, the new one is `PortEndianMap`. Clang on `src/port` and `src/Pack/RPUtility`: no errors in 69 files, 32-bit and 64-bit. The older tests pass. Bowling, Tennis and Baseball still play with the changed `aurora.dll`, one to two minutes each. No run stopped since the change.

## Boxing, 2026-12-26

Boxing loaded and ran at the first try. One fault was in the source.

| What was wrong | Cause | Fix |
| --- | --- | --- |
| A boxer or a sandbag took its damage, the push and the place of a hit from wrong numbers | The original casts the punch (`RPBoxPunch`) to a second struct, `RPBoxPunchHit`, with the same places in memory. MSVC puts the pointer to the virtual functions first, so every place is off, on 32-bit and 64-bit | The targets read the `RPBoxPunch` itself. The second struct is gone |

This was found in the code, before the first match ran. So nobody has seen what the fault looked like.

**Boxing needs a Nunchuk.** `--play` moves one now, with three more numbers in each line. `--play-remotes 2` lets a second remote do the same steps, because each boxer needs one. The game checks this itself: it asks for the Nunchuk before Boxing, and wants it unplugged before Tennis. `PortRemote.cpp` reads a real Nunchuk too, see [wii_remote.md](wii_remote.md).

**Tested hidden:** a match against the CPU up to the knockout, the replay and the skill level, a match of two players in the split screen up to its results, and the three training games up to theirs. The first minutes of a match also ran with `--scale 2`.

**Not a fault of the port:**

- The see-through head of Guest A looks like a stone with flat sides. It is the hair of this Mii.
- With an empty `cache` folder, the picture stands still for a moment when an effect shows for the first time. With a full one, 435 pictures in a row had no such stop.
- The window "Starting the game..." missed short presses of A and B while two games ran at once at high speed. The same script worked alone. Hold them for a second in scripts.

**Not tested:** a real Nunchuk, and a left-handed boxer. Nothing was compared with a Wii.

**Checks:** 866 files compile as 32-bit and 64-bit, 226 symbols are missing without Aurora and 358 in Debug as before, and nothing is missing with it. Clang on `src/port` and `src/Pack/RPSports/RPBoxScene`: no errors in 68 files, 32-bit and 64-bit. The older tests pass. One of them plays sound in real time. It failed once while the PC was busy, and passed twice after that.

## Fitness test, 2026-12-26

Scripted runs with a guest Mii, hidden. Nothing had to be fixed.

| What | Result |
| --- | --- |
| Way through the menu | Mii, hand, safety notice, A and B, the first explanation, the page with the graph |
| A first test, played to the end | Hitting Home Runs, Returning Balls and Picking Up Spares in a random order, then the results: age 79 |
| A test with only Boxing | Asks for the Nunchuk first. All three events run, then the results: age 58 |
| "No" to the Nunchuk | The game picks other events and goes on with Golf. The first one, Putting, was only opened |
| Back on the page for the Nunchuk | Asks before it quits, then goes to the main menu |
| A second test on the same day | The button is gray, and a window says that there is one test a day |
| Graph | One, two and three months, with 60 made-up tests and the new one in another color |
| The wrong age (one result in ten) | 20 falls off the screen, and the true age follows |

The scores were checked by hand for the Boxing test. 18 points at the bags give 405, 10 points in Dodging give 0, because its scale starts at 30, and 8 points at the mitts give 133. With the factors of the events this is age 58, as shown.

The batter and the Tennis player of the first test swung by themselves. Boxing, "No", the graph and the wrong age were forced. All of this was in test copies of the program that are not in the repository.

Not seen: a test of a Mii that is saved, because the port has only guests, and how the graph looks after a new start.

## Pause menu and Home Menu, 2026-12-26

Scripted runs, hidden.

| What | Result |
| --- | --- |
| Pause menu in a match of each sport | Continue, Start over and Quit work, with the D-pad and with plus. In Bowling also with the pointer. Golf asks for the course again after "Start over" |
| Pause menu in a training game | Works in Putting and Picking Up Spares. Quit goes back to the training menu |
| Pause menu in the fitness test | It does not open during an event. The original switches it off there (`RPSportsBaseScene`) |
| Home Menu | Opens and closes on the main menu, in a game of Bowling and over the pause menu. The game goes on where it was. The sign that forbids it shows while the title loads another screen |
| Reset (until 2026-12-27) | No goes back, Yes goes to the title screen |
| Wii Menu (now "Quit Program") | Yes ends the program, with exit code 0 |
| Settings of the remote | Volume, rumble and the battery show, and the buttons change them |

**Two faults, both fixed:**

- **Reconnect lost the remote for good.** The Home Menu turns all remotes off and waits a minute for 1 and 2. Aurora never turned them on again, so the player had no control over the game any more, also not with mouse and keyboard. Now the next button brings a remote back. With several remotes, each one keeps its number. The order of the presses does not change it, as it would on a Wii.
- **The volume would have silenced sounds.** As soon as the volume of the remote was above 0, the game would have sent its sounds to a speaker that the port does not have. Now the TV always plays them. This comes from the code, nobody listened to it. Since 2026-12-27 this depends on whether the remote has a speaker.

The letters with serifs in the windows of the Home Menu are the game's own. The text shows the signs for 1 and 2, which the font of the port does not have.

Not tested: Reconnect with a real remote, or with more than one.

**Checks:** 866 files compile as 32-bit and 64-bit, 226 symbols are missing without Aurora and 358 in Debug as before, and nothing is missing with it. Clang on `src/port` and `src/Pack/RPAudio`: no errors in 29 files, 32-bit and 64-bit.

## Your own Miis, 2026-12-26

`src/port/PortMii.cpp` puts the files of the folder `miis`, next to the program, into the Mii database at the start. It takes files with one Mii of a Wii (74 bytes, or 76 with a checksum) and the `RFL_DB.dat` of a Wii.

The game saves the records of a Mii by its place in the database, and deletes them if another Mii or none is there. So:

- A Mii keeps its place as long as its file is there. New ones get the first free place.
- Without the folder, or if a file cannot be read, no Mii goes away.
- Without a file, its Mii and its records are gone, as after deleting it in the Mii Channel.
- A Mii without an ID gets one from the name of its file. So do not rename that file, or the records are gone. The same goes for the second of two different Miis with one ID.

The save file has the ID in the order of the Wii now.

| Test, scripted and hidden | Result |
| --- | --- |
| Miis with 74 and 76 bytes, one without an ID | The game shows them, with names, colors and faces |
| A broken Mii, a text file | Left out, with a message |
| Play a training game, end the program, add a Mii that comes first by name, start again | The game offers the last Mii. Its record and the training game that it opened are there |
| Remove the file of that Mii | It is gone from the list, and its record from the save file |

Not tested: Miis and a `RFL_DB.dat` from a real Wii. The test Miis were made for this, in the same format.

## The config program, 2026-12-26

`wii-sports-config.exe`, next to the game, changes `settings.ini`. The game reads it at the start. `src/config/Config.cpp` is the window, `src/port/PortSettings.cpp` the file.

| Setting | What it does |
| --- | --- |
| Window | Window, borderless or full screen |
| Screen | The screen for it. The file has its place on the desktop. If it is gone, the main one is used |
| Aspect ratio | 16:9, 4:3 or stretched. With 4:3 the game uses its own layout for it, as on a Wii with that setting |
| Resolution | The size of the window. In full screen the size of the picture, also above that of the screen |
| Anti-aliasing | 4 samples for each dot |
| Terminal | Opens a window with the messages of the game. It closes with the game. After an error, the messages are in `error.txt` next to the program |
| Miis | Adds Miis from files, from the `RFL_DB.dat` of a Wii and from a Wii Remote. Removes them into the recycle bin |

"Launch" saves the settings and starts the game. If there is no `game.iso` next to the program, an `.iso` with another name there gets this name. It must have the size of a Wii disc (4,699,979,776 bytes) and start like Wii Sports for the USA, Revision 1, because other games have the same size. The game does this too if it gets no path. Files in other folders keep their names. If there is none, "Launch" asks for the disc image and writes its path into `settings.ini`. The game takes that one if it gets no path. If it is the wrong disc, the game forgets it again.

At the first start, without a `settings.ini`, the game opens this program and waits. "Launch" goes on, "Close" ends the game. Hidden and scripted runs skip this.

While the config program is open, it connects Wii Remotes that hold 1 and 2. "Copy from Wii Remote" is off until one is connected and answers. "Launch" hands the remote to the game, "Close" turns it off. If the game runs already, the config program leaves the remotes alone. The Bluetooth part is in the game: `wii-sports.exe --wait-remotes` runs without a window and tells each step.

Without the terminal, the game has none at all, also after a double click. If it was started from a terminal, its messages stay there.

The game also reads the Miis on a remote itself, for its tab "Wii Remote".

| Test, hidden | Result |
| --- | --- |
| The window, run by a script | All settings are saved, on two screens. Miis from files, a database and a copy of a remote are added once. A file without a Mii is reported |
| First start with a real window, "Close" and "Launch" | The game ends, or goes on and opens its window |
| "Launch", and a file that is no disc | The game starts with the disc of the settings. The other file is forgotten |
| "Copy from Wii Remote", with a simulated remote | The button follows the connection. The Miis are added. "Launch" keeps the remote and "Close" does not |
| The real search for remotes | Starts, and ends with the config program, with "Launch" and if the game runs |
| The terminal, with a game that stopped with an error | Closes since 2026-12-27, and `error.txt` has the messages |
| Bowling at 2560x1440 | Looks right, with and without anti-aliasing |
| Tennis, Boxing and Baseball in 4:3 | The menus, Baseball at bat and the start of Tennis look right |
| Menus, stretched to 2560x1080 | Look right |
| Anti-aliasing in all five sports | At first it stopped the program in Bowling and Tennis. Fixed in Aurora, see [aurora.md](aurora.md). The first scenes look right, also the VS screens of Baseball and Boxing. In Golf the edges are smooth and the rest is the same |
| Two Miis on a remote, from a test file | The tab shows both and one can be chosen. A deleted Mii stays away, and with one damaged copy the other is used |

Not tested: a real remote in the config program, the terminal next to a running game, full screen and windows without a frame, Miis from a real remote, the button "Remove" and the windows that choose files. Also not a whole match with anti-aliasing, and how fast it is.

**Checks:** 869 files compile as 32-bit and 64-bit. 230 symbols are missing without Aurora, four more than before, all of them new functions of `PortAurora.h`. Debug misses 358. Nothing is missing with Aurora. Clang on `src/port` and `src/Pack/RPAudio`: no errors in 32 files, 32-bit and 64-bit.

## Ten notes of the owner, 2026-12-26

| Note | Cause | Change |
| --- | --- | --- |
| Debug information in the terminal | | `PortPair.cpp` prints each search, what it found, which code it tried, the errors of Windows, and the times. It never prints a Bluetooth address |
| Loop too loud | | Half the volume after 5 seconds, only that sound |
| Pulse | | The remote that is being paired grows, shrinks and glows |
| A remote struggles to connect | Windows still knew it. The program removed it and paired only after the next search, about 4 seconds later. The owner says that a real remote connects faster now | It pairs at once |
| Wrong screen, window too large | The window opened on the main screen and was moved later. It was as large as the screen, without room for its frame | It opens on the chosen screen and shrinks until the frame fits. The picture keeps its shape |
| Launch without the pairing window | "Launch" did not pass `--remotes` | It does, and the first start goes on to the window too |
| Silent opening sound | Windows plays only one such sound at a time, and the next one cut it off. A slow start of the sound device may add to it | The window plays through SDL. The device opens first, the first sound follows half a second later, and sounds do not cut each other |
| Strap screen | The pictures of the disc are small | The game takes `pictures/strap.szs` next to the program, if it is there. The owner went back to the original pictures on 2026-12-26. A second version is there since 2026-12-27 |
| Results doubled | The blur takes samples a few dots apart. Its two copies had the size of the window, so the samples no longer touched | Both copies have the size of the Wii |
| Tennis introduction doubled | The same, in the lighter kind of the depth blur | The copy that depth blur and glow share has the size of the Wii (`eggScreenEffectBase.cpp`). This corrects the glow of Boxing too |

**Redrawn strap screen:** `python tools/strap_pictures.py ARCHIVE PICTURES OUT` puts PNG pictures into a copy of `strap.szs`. ARCHIVE is the file from the player's own disc, PICTURES a folder with PNGs named like the pictures in it, OUT is `build/64-Release/pictures/strap.szs`. It adds smaller copies of each picture for small windows. `TexMap` of the layout code stores the LOD bias without a sign, so a value below 0 turns into a large one and the picture gets soft. The tool uses 0.

**The second version (2026-12-27)** is traced in `build/strap-remaster/source`, which is not in git:

- **Drawings:** `card1.js`, `card2.js`, `strap.js` and `logo.js` hold the lines and areas as points in the dots of the original. A fitter (`core.js`) draws them in the size of the original, compares and moves the points. Crowded parts, such as the lock, are set by hand.
- **Letters:** none of the 189 font families on the PC of the owner matches, nor does the game's own font (`pac_nRodDb`, which has another "g"). `letters.js` describes each letter by its strokes, and `fitletters.js` fits it to every place where it occurs. What stays unexplained, as squared difference over squared ink, is 1.3 % for the blue text and 3.3 % for the gray one. The best fonts left 12 to 27 %, each placed letter by letter or word by word.
- **Size:** the pictures have 6 times the size of the originals, and `strap.szs` has 71 MB.
- **Tested:** a hidden run at 4 times the size of the Wii showed both pages in the places of the original, and the arm has no seam where two pictures meet. Not tested: French and Spanish, which keep their original texts, and a normal window.

**Tested:**

- Pairing with simulated remotes: a new one, one that Windows still knew, a slow one and a wrong code. The sound was recorded to a file. The opening sound is in it, and the loop falls to half.
- Tennis introduction, "Hitting Home Runs" and Boxing at 2560x1440 with 4x anti-aliasing, next to the old program and to a run at 854x480.
- Real windows on both screens of the owner: 1440p and 1080p windows, borderless and full screen. The 1440p window became 2405x1353 on the 1440p screen.
- "Launch" and the first start, and a short run into each sport.

**Confirmed by the owner,** with a real remote and real speakers: it connects faster, the opening sound can be heard, and both doubled backgrounds are gone.

**Played by the owner on the same day:** all five sports, Boxing with a real Nunchuk, and the first training game of each sport. They named one fault, the sound for a point in the Tennis training. It is closed, see the next section.

**Not compared:** the results of the other sports, which use the same blur.

## The point sound of the Tennis training, 2026-12-27

The owner heard `SE_TR_Common_Sports_Training_GoodLong` cut off at the start, at every point. The search found no cut, and no code was changed.

**Closed by the owner on the same day:** they listened to the original and to two recordings of the game, and all sound fine.

| Checked | Result |
| --- | --- |
| Data on the disc | The sound is a sequence with one note, not a plain wave. It plays wave 16 of bank 4, in stereo, for 0.99 seconds. The sequences, the bank and the waves are the same in the archives of Tennis and Bowling |
| The wave itself | It reaches full volume within 1 to 2 ms. There is no soft start that could get lost |
| Start of the voices | Both start at the first sample, with constant volume, no filter and no change of speed. The limiter did not act in the frames that were logged |
| Mixer, with the bounce of the ball | From 5 ms on it matches the wave. Before that it does not, at each point that was compared |
| Mixer, without the bounce | The start matches too, up to 0.97 at the point with the least other sound. So the bounce covers the start, and nothing is missing |
| From the mixer to Windows | At all 18 points, the first 40 ms are the same in the buffer for Windows (correlation 0.98 or more, one block of 3 ms had 0.89). `Fill` skipped nothing. Its ring ran empty once, long before the first point |

**How:** a test copy, not in the repository. Its player counted each ball as a point. It ran hidden, at normal speed for the output and at double speed for the run without the bounce. The device got silence.

**Not tested:** a real remote, a window, the sound device of the owner. Nothing was compared with a Wii.

## The credits, 2026-12-27

After "Start game" in the pairing window, a page in white on black shows everybody who worked on the decompilation, its forks, the references, the tools and this port. It fades in and out for 0.8 seconds each, 5 seconds in all, and then the [notices](#the-notices-2026-12-27) follow. Both pages fade through black, so the background never changes between them. The pairing page fades out in 0.5 seconds, and each page has 1 second of black before it. Clicks and Enter do not skip it, Esc closes the program. Without `--remotes` there is no pairing window and no credits.

- **Code:** `PortCredits` in `src/port_aurora/PortRemoteWindow.cpp`. The letters are Segoe UI, because the ones of the game are wide and hard to read when they are small.
- **Data:** `assets/credits` has the list (`credits.txt`), the photos, and the number and photo address of each account (`accounts.json`). `tools/link_check.py` copies the folder next to the program. The head of the list explains its form.
- **A longer list** makes the page smaller, so that all of it fits. Two very long names side by side can touch.

`python tools/credits_update.py` brings it up to date and needs the GitHub CLI, signed in. It follows accounts with a new name, loads changed photos, and adds people with a commit in the decompilation or a reference, a fork with commits of their own, or an open pull request. It removes nobody. A line `-name` keeps somebody out. `--check` only tells, `--photos` does not look for new people. The native port, the tools and all notes are written by hand.

| Checked | Result |
| --- | --- |
| Page at 1280 x 720, 2584 x 1421 and 884 x 661 | Everybody is there, once. The window was off the screen |
| Time, at the two larger sizes | 5.0 and 5.1 seconds. Later in white on black, measured from one page to the next: the background stays black, and only the text and the photos fade |
| Esc during the credits | The program ends with 0 |
| 18 more entries | All fit |
| The script, on a copy of the list | A renamed account, a missing person, a changed photo, an account that is gone and a line `-name` came out right. A second run changed nothing |
| The script, on the real list | 43 people, nobody missing. It takes about 20 seconds |

**Who is on it:** forks without commits of their own are left out. Aurora is one entry, because its contributors did not work on Wii Sports itself. "co-author" in the list means that the person is named in commits, and that nobody looked up what they did.

**Not tested:** a real remote. The fades were only checked at single moments.

## The notices, 2026-12-27

The last page before the game, white on black (`DrawNotices` in `PortRemoteWindow.cpp`). It waits for A: a remote, a click or Space, but not while it fades in (0.25 seconds, after 0.5 seconds of black). Enter does nothing there, because it is plus in the game. The prompt pulses every 2.4 seconds, slowly on purpose, so that it does not flash. Without `--remotes` the page is the only one. It does not show with `--hidden`, `--play` or `--speed`, unless `--notices` is there.

**Why each of them is there.** No source found requires one of them on a screen. This is research, not legal advice.

| Notice | Reason |
| --- | --- |
| Not made or endorsed by Nintendo, trademarks | A US court counted a clear one in favor of the user, though none is required ([Toyota v. Tabari](https://cases.justia.com/federal/appellate-courts/ca9/07-55344/920100708/0.pdf)) |
| Own copy, no game files | Usual for such ports |
| No warranty | Usual for free software |

**Left out by the owner:** health and safety (strap, room, breaks, seizures), because the game and the system cover it. The game shows its strap screen after this page.

**Do not write there:** "no copyright infringement intended" (no defense), "this is legal", or "contains no code of Nintendo" (the source is a decompilation).

**A finished program needs the license texts** of Aurora, Dawn, SDL and the other libraries. `tools/release.py` puts them into the ZIP. The ones that do not come with their sources are in `licenses`: `dawn.txt`, `directx-shader-compiler.txt` and `nod.txt`. Get them again when Aurora takes other versions of these.

| Test, in a window outside the screen | Result |
| --- | --- |
| After the credits, and with only the notices | The page shows, fades and pulses |
| Space on the earlier pages, Space too early, Space that is held, Enter | Nothing happens |
| Nobody presses anything for 5 seconds | The page still waits |
| Space, and a click | The page closes, the game runs |
| Esc | The program ends with 0 |
| `--hidden` alone | No page, the game runs |
| Sounds, with test tones recorded to a file | `Menu.wav` when the page appears, `Load.wav` with A |

**Not tested:** A on a real remote.

## Five notes on the pairing window, 2026-12-27

| Note of the owner | Cause | Now |
| --- | --- | --- |
| No sound | It only played files from `build/64-Release/sounds`, which were lost with the folder | `PortRemoteSound.cpp` plays the sounds from `rp_Common_Sports.brsar` on the disc. Files still come first |
| Pulses without a pairing | The rings on 1, 2 and the red button always pulsed, and the picture of the remote went on for 8 seconds after a failed try | Both pulse only from "Found" until the remote is connected, 15 seconds at most |
| Shaky | A timer and a clock in steps of 16 ms, all letters drawn again for each picture, and a pulse that began with a jump | One picture for each one of the screen (`DwmFlush`), an exact clock, and the letters are drawn only when they change. The pulse starts and ends at rest |
| Pages too close | The next one began at once | 1 second of black before the credits and before the notices |
| Wrong screen and size | The window took the main screen and 1280 x 720 | `GetPlace` calculates like `FitWindow`. The settings and the terminal open on the chosen screen too |

`PortRemoteSoundMake` turns a sequence of the archive into samples: notes, instruments, volume, pitch and the filter. It covers what these sounds need, not music. The connecting sound was compared with a recording of the port's game: correlation 0.99 over the whole sound. The game plays it at 0.45 of this volume.

| Test, with a simulated pairing | Result |
| --- | --- |
| Time between two pictures at 1920 x 1080 | 16.7 ms in the middle, 18.3 ms at most while idle or pairing. Single gaps of 30 to 52 ms when the state changes |
| Picture of player 1 and the rings | Do not change while idle, after a failed try and when connected. They pulse during the pairing |
| Black between the pages | 1.2 seconds, then 1.2 seconds |
| Sound, recorded to a file | Opening, found, loop, second try, start, notices, A |
| Place and size on a second screen at 1920, -93 | The picture of the pairing, the notices and the game all at 2240, 74 with 1920 x 1080. The settings are in the middle of that screen, the terminal at its corner |
| 40 damaged sound archives | No crash |

**Not tested:** a real remote, borderless and fullscreen, screens with another scale, and the sounds by ear.

## The left mouse button is A, 2026-12-27

With a real remote, the game took the place of the mouse but not its buttons, and with a sensor bar not even the place. Now a click is A of the first player there (`SetMouse` in `PortRemote.cpp`). If the sensor bar had the hand, it moves to the mouse 50 ms before A. A click is at least 80 ms long, also without a remote: a touchpad presses and releases between two pictures, and Aurora missed that.

| Test: the strap screen, with clicks sent to the window | Result |
| --- | --- |
| No remote, a click of 150 ms and one of no length | The title comes. Before, the second one did nothing |
| Simulated remote, with and without a sensor bar | The title comes |

**Not tested:** a real mouse, a real remote, and a button in a menu.

A few starts in a row ended with "No displays available" from SDL. It came back once, and then Windows itself had no active screen and no reachable desktop for these seconds, as with a locked PC. The port cannot help that.

## The PC restarted while the port ran, 2026-12-27

Windows stopped with error 0x3B (0xC0000005) in `BTHport.sys`, its own Bluetooth driver. The crash file, read with a script and without the names of Microsoft, says:

- The program was `wii-sports.exe`.
- It was in the request 0x411004. Only `BluetoothSendAuthenticationResponseEx` sends that one: the code for the remote.
- Windows cancelled the request (`IoCancelIrp`, 0xC0000120), and the driver then used an empty pointer.

So the program most likely ended while it sent the code. The file does not say what ended it. Closing the terminal could do it, and so could "Launch" in the settings during a pairing. The driver should not crash from this, but we can avoid it.

**Now a program of its own pairs** (`--pair-helper`, started by `PortPairRemotes` in `PortPair.cpp`). It has no window and no terminal, and ends only between two requests. If the game is gone, it finishes, turns the remote off and ends. All programs of the port also take turns with Bluetooth (`Turn`), and each remote is disconnected once.

**Keep to this in every change:** never send the code outside of the helper, never end the helper from outside, and change nothing in Bluetooth outside of a `Turn`.

| Test with a stand-in for the Bluetooth of Windows | Before | Now |
| --- | --- | --- |
| Program killed, or its terminal closed, while it sends the code | The code is cut off | The helper finishes it and disconnects the remote |
| Window closed, or "Start game", while it sends the code | The code is cut off if it takes longer than the pairing | Waits for it |
| The same after the pairing, during a search | Killed or terminal closed: a request is cut off | Nothing is cut off |
| The game itself, killed while it sends the code | | The code is finished, no program is left |

**Not tested:** the real Bluetooth of Windows, since the restart. Ending the helper in the Task Manager while it pairs could still crash the PC.

## One window, the HOME menu and the mouse, 2026-12-27

**One window.** The pairing, the credits, the notices and the game share one window. `PortWindowOpen` makes it, the pages draw into it, and then Aurora takes it over (`adopt_window` in `tools/aurora.patch`). Between the pages it is black.

**The notices** come faster: 0.5 seconds of black and a fade of 0.25 seconds, instead of 1 and 0.8.

**The mouse.** A mouse that stays at the same place for 5 seconds is hidden, in the pages and in the game. Only a movement shows it again. While the mouse points, the roll of the remote does not turn the hand (`kpad.cpp` in the patch). A movement of 8 pixels or more takes the pointer from the sensor bar for one second, as a click does.

**The HOME menu** has the buttons "Return" and "Quit Program" where the original has "Wii Menu" and "Reset". "Quit Program" asks first and ends the program with code 0. The way back to the title ("Reset") is gone. "Close" at the top is hidden, and its place cannot be pressed. The HOME button still closes the menu.

The names on the original buttons are pictures. `ButtonText` in `HBMBase.cpp` hides them and writes in the font of the game, because the font of this menu has no "Q".

| Test | Result |
| --- | --- |
| Window handles in full screen, normal and borderless | One in each run, never without a window |
| Return, HOME button, Quit Program with No and Yes, the place of "Close" | As described, in hidden runs |
| Mouse on the pairing page and in the game | Hidden after 5 seconds, shown after a movement. With made up messages, not with a hand on the mouse |
| A remote rolled by about 46 degrees, with a mouse pointer | The hand stays upright. Without the change it turns |

## The speaker of the remote, 2026-12-27

A real remote now plays its own sounds. The way there:

1. The mixer makes a bus for each remote, and lowers it from 32000 to 6000 samples per second (`PortSoundMixerGetRemote`).
2. The code of the game takes 40 samples at a time, and `WENCGetEncodeData` turns them into the 4-bit ADPCM of Yamaha, 20 bytes.
3. `PortRemote.cpp` takes the samples from before that step, turns them into 3000 per second and then into ADPCM (`SpeakerFilter`, `SpeakerCode`), and sends 75 reports per second, from the thread that also reads the remote. It starts with six in hand and sends five of them at once, so the remote is always four ahead.

**Late alarms.** The port leaves out repeats of an alarm that are late. Both users of the speaker therefore handle all the data that waits, not one packet per alarm.

**Who plays a sound.** If none of the players it is for has a speaker that works, the TV plays it as before. So a mouse or a gamepad loses nothing. The speaker starts at 7 of 10. The HOME menu changes this, and it is not saved.

| Test with a made up remote that writes down what it gets | Result |
| --- | --- |
| Speed, before the change to 3000 | 149 to 150 reports per second, longest gap 11 ms |
| Sounds | Start of the game, a button, and the volume in the HOME menu arrive and are not silent |
| Volume changed in the HOME menu | The next start of the speaker has the new value |
| TV | Quieter while the remote has the sound, unchanged without a remote |

**A real remote only croaked at 6000 samples per second,** which needs 150 reports per second. [WiiBrew](https://wiibrew.org/wiki/Wiimote) says that a remote takes about 100, unless the host sets shorter intervals for Bluetooth (sniff mode), as the Wii does. We know no function of Windows for that. The same page confirms the setup: 12000000 / 0x7D0 is 6000. The first made up remote took reports at any speed, so the tests did not show it.

| Speed, with a made up remote that takes 100 reports per second | Two seconds of notes take |
| --- | --- |
| 2000, 3000 and 4000 | 2 seconds |
| 6000 | 3 seconds, so the speaker runs dry all the time |

`--test-speaker` plays notes on a real remote with several settings and prints how the sending went. `SOUND_RATE` and `SOUND_LEAD` in `PortRemote.cpp` set those of the game.

**With a real remote (RVL-CNT-01, 2026-12-27):** the owner found 2000 the clearest, and 3000 better in tone. Windows takes the reports at once at every speed, so the times of sending show nothing. But fewer reports come back from the remote:

| Samples per second | Reports to the remote | Reports back, two runs |
| --- | --- | --- |
| 2000 | 50 | 97, 98 |
| 3000 | 75 | 95, 96 |
| 4000 | 100 | 86, 83 |
| 6000 | 150 | 47, 44 |

So above 3000 the sound also costs motion. A guess for the lower clarity at 3000: some reports come late. So the remote now gets a few reports before it needs them (`SOUND_LEAD`). The owner compared 2000 and 3000 without a lead, 3000 with 2 and 4 reports, and 2500 with 2, and chose **3000 with 4**. With sounds of the game and a made up remote, the lead stays at 43 to 53 ms until the end of a sound. A sound starts up to 40 ms later than without it.

**Less noise, later that day.** The owner heard the sounds of the game on the real remote: better, but still with some crunch. The samples were turned into ADPCM twice, by the game at 6000 and by the port at 3000. Now `WENCGetEncodeData` in `PortDevice.cpp` keeps the samples that it gets, and the remote gets only the second ADPCM. `SpeakerCode::WriteAll` also looks for the best codes of a whole report, not of each sample. It takes 0.1 ms per report. The filter is longer, so that tones above the limit do not come back as wrong ones.

| 29 sounds of the menus, all equally loud | Sound over noise, average |
| --- | --- |
| Before | 12.3 dB |
| Now | 17.6 dB |

`--test-speaker` plays its notes the old way, the new way, and the new way with 3400 samples per second. On the real remote the owner chose **the new way with 3000**, which the game uses. In two runs, 93 and 94 reports per second came back at 3000, and 90 and 86 at 3400. **Not confirmed yet:** the sounds of the game with it.

**All 15 training games again, the same day:** scripted, hidden and at twice the speed, with a guest Mii. None stopped, each reached its result, and the log has only the known lines. The first training game of each sport also ran in real time with a made up remote for the speaker: 31 to 67 sounds each, and the speaker never ran empty in a loud part of one.

**Played by the owner later that day:** all 15 training games with a real Wii Remote. They found them good, apart from two faults: a black wall in Bowling and effects that lag, see [below](#the-black-wall-and-the-lag-of-effects-2026-12-27).

## The game ended after the notices, 2026-12-27

"Launch" with the terminal on ended the game now and then, without a message, when Aurora wrote its first line (0xC0000409, an invalid stream).

The game leaves the terminal that it starts with (`FreeConsole`) and opens its own. `FreeConsole` closes the handles by their numbers, but `stdout` and `stderr` kept these numbers. When they were opened again, they closed handles that belonged to something else by then, also each other's. Opening them as `NUL` before that is not enough, because they get the same numbers again. `LeaveTerminal` in `PortSettings.cpp` puts files that nobody needs on these numbers.

| Starts under a debugger, terminal on | Bad handle |
| --- | --- |
| Only with `NUL` | 7 of 12 |
| With `LeaveTerminal` | 0 of 14 |

**To test such a start, do not send the output to a file.** The game then keeps its streams, and the fault cannot happen. Most of the broken starts also work by chance, so look for 0xC0000008 in a debugger instead of counting good starts.

## The black wall and the lag of effects, 2026-12-27

**The wall behind the Mii was black for a moment** in Picking Up Spares and Spin Control, when the page with the record closed. `RPBowSequenceChallengeUpdateIntro` showed the lanes instead of the lounge, but the camera left the lounge one frame later, in `RPBowSequenceChallengeUpdateStageView`. That is in the code of the original too. The PC can hold this one frame for longer, because the next one sets up the stage. Both change in the same frame now. The normal game always did it that way. Power Throws has no lounge.

**Effects stopped the picture** when they showed for the first time, for example hard punches and the bag that flies off. Aurora makes a shader when the game first needs it. Measured in Working the Bag, in real time at 2560x1440 with anti-aliasing, with the same punches:

| Shader cache | Stops over 50 ms from the start of the training | Longest |
| --- | --- | --- |
| Has not seen the training | 12 | 484 ms |
| Of a player who has | 0 | |

Aurora reads the list `initial_pipeline_cache.db` next to the program at the start, and makes the shaders in it in the background. `tools/shader_list.py` makes this file from the caches of finished sessions. With an empty cache and a list of 895, all were ready after 55 seconds, and the title ran without a stop. Who gets to a sport sooner still sees stops: a Bowling game that began after 42 seconds had some until 63 seconds. Shaders that no session has seen are not in the list. The file is not in the repository.

**Not a fault:** the last replay of a strike shows the pins in slow motion (`slowImpactFrames`), a glove stops for a moment when it hits (`mHitStop`), and a hard hit slows a Boxing match down (`RPBoxSlowManager`). The original does that.

## The shaders of the picked sport come first, 2026-12-29

A new player has an empty shader cache. Who picks a sport before the background is done sees a stop for each shader that is missing. Three things help now:

- **The release has a starter list.** `tools/release.py` puts `initial_pipeline_cache.db` into the ZIP and stops if it is missing or has no sports. The list has only settings of the graphics chip. It stays out of the repository.
- **The menus come first, and then the picked sport.** `PortShaders.cpp` tells Aurora which sport runs, and Aurora notes it for each shader it uses. A sport counts as picked in the main menu, in the training menu and before a fitness test.
- **Up to four threads make shaders,** see [aurora.md](aurora.md).

`tools/shader_list.py` merges the notes of several caches. The new list has 1106 shaders, 993 of them with a sport, from the 15 training games and a normal game of each sport. The old one had 971. An older cache or list without sports still works.

Measured at normal speed with an empty cache, hidden, on 8 threads of the processor, one run each. The script picked the sport after 20 seconds and was in the game after about 45:

| Sport | List | Threads for shaders | Stops over 50 ms after the pick | Longest | All together |
| --- | --- | --- | --- | --- | --- |
| Golf | Old | 1 | 5 | 2536 ms | 3670 ms |
| Golf | New, without sports | 1 | 1 | 70 ms | 70 ms |
| Golf | New | 1 | 1 | 85 ms | 85 ms |
| Golf | New | 4 | 1 | 93 ms | 93 ms |
| Boxing | New, without sports | 1 | 6 | 567 ms | 1400 ms |
| Boxing | New | 1 | 2 | 89 ms | 172 ms |
| Boxing | New | 4 | 1 | 83 ms | 83 ms |

So Golf gained from the longer list and not from the order. Boxing gained from the order, because its shaders come late in the list. With four threads, everything was ready after 22 seconds, and with one after 52 to 67.

**With anti-aliasing, each shader is made twice,** once for the scene and once for pictures beside it. Most are never used beside it. The notes tell which ones are, and the others come last.

**`--shaders`** prints how many shaders are left, and every picture that took over 50 ms.

**Not tried:** a slow PC, a real remote, and the fitness test. The other sports were not compared with the old list.
