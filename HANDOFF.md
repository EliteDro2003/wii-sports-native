# Handoff

Current state of this repository, for the next Claude session or person. Update it at the end of every working session.

_Last updated: 2026-12-30_

## Goal

Run Wii Sports (US Revision 1) natively on Windows, built from the C++ source of the finished decompilation. Linux and macOS come later, from this same repository. Bowling was the first sport to get playable, and all five are now.

This is a source port, not a static recompilation.

## State

- The source is imported from the decompilation at `4c655feb`. The shared headers are changed for the PC, see below.
- The whole source compiles with CMake and MSVC, as 32-bit and 64-bit. As 64-bit with Aurora it links, and nothing is missing. `src/port` has the platform code: threads, memory, settings, math, a system font, sound, the graphics pipe, screen timing, save data, the disc and stand-ins for pairing and the message board.
- **The real game starts from the disc image.** It shows the strap screen, the title, the question about save data, the main menu and the selection of players, Mii and hand. It creates its save file and finds it again on the next start. **Bowling loads and shows the lane.** A scripted swing of the remote throws the ball. The pins fall, are counted and shown in the replay, and the second throw follows. A scripted game of ten frames runs up to the results, the skill level and back to the menu, with one player and with four. The three training games run too. The Miis have their colors, in the menus and in Bowling. Music, effects and reverb play through the default device of Windows.
- **All five sports and their training games run** in scripted tests, and the owner played all of them with a real Wii Remote and Nunchuk.
- All 870 source files compile as 32-bit and as 64-bit with MSVC (2026-12-30). Only the 64-bit program was ever run with the game. `tools/clang_check.py` covers the 99 files of `RPUtility` and Bowling.
- [docs/findings.md](docs/findings.md) lists what works and what does not, with the evidence. Keep it up to date.
- [docs/fan_findings.md](docs/fan_findings.md) collects things that fans of the game would enjoy: leftovers of the developers, hidden inputs, unused content, bugs. The owner wants it to grow. Add to it whenever something turns up.
- [docs/port_code.md](docs/port_code.md) says what each file of the port does. Add new files there.
- [docs/port_notes.md](docs/port_notes.md) lists what was copied, what was left out and why, and the task list. [docs/code_map.md](docs/code_map.md) explains the game code.

## Notes from the owner's test, 2026-12-26

**Nine are done, and the redrawn strap screen (8) waits for the owner's opinion.** Causes and tests are in [docs/findings.md](docs/findings.md#ten-notes-of-the-owner-2026-12-26). The owner played with this build and confirmed four of them: a real remote connects faster (4), the opening sound can be heard (7), and the doubled backgrounds are gone (9, 10). They named no fault in the others.

1. The terminal shows debug information about the pairing.
2. The sound of the pairing loop drops to half the volume after 5 seconds.
3. The picture of the remote that is being paired pulses, and only then.
4. A remote that Windows still knows is paired at once, not after the next search.
5. The window opens on the chosen screen and fits it with its frame. Since 2026-12-27 so do the pairing window, the settings and the terminal.
6. "Launch" and the first start open the pairing window.
7. The sound for opening the window plays.
8. **The strap screen is redrawn a second time (2026-12-27), and the owner has not judged it yet.** The first version looked off to the owner and was lost with an old `build` folder. This one is traced from the pictures of the disc: both cards at the right, the hand at the left, the logo and the English texts in their original letters. Everything is in `build/strap-remaster`, only on the PC of the owner. The game uses `build/64-Release/pictures/strap.szs`; without that file it shows the original pictures. The French and Spanish texts are not redrawn. **Never put these pictures or `strap.szs` in git,** they are made after Nintendo's. How it works: [docs/findings.md](docs/findings.md#ten-notes-of-the-owner-2026-12-26).
9. The background of the training results is no longer doubled.
10. Nor is the one of the Tennis introduction.

**Done: the sound for a point in the Tennis training.** The owner had heard it cut off at the start. A search on 2026-12-27 found no cut, from the sound file to the buffer of Windows. The owner then compared the original with two recordings of the game, said that all sound fine, and closed it as the design of the sound. No code was changed, and nothing was compared with a Wii. See [docs/findings.md](docs/findings.md#the-point-sound-of-the-tennis-training-2026-12-27).

## Start here

1. Run `python tools/clang_check.py`. It should print the numbers in the next section. `--bits 32 -j 6` and `--bits 64 -j 6` can run at the same time.
2. Start the game: `python tools/aurora_build.py` once and again after a change of `tools/aurora.patch`, `python tools/link_check.py --aurora`, then `build/64-Release/wii-sports.exe <disc image>`. Without a path it takes `game.iso` next to the program. For tests without a window, add `--hidden --pictures 2 --play steps.txt`, see `include/port/PortOptions.h`. A crash prints the place and the stack.
3. **A real Wii Remote works, and a real Nunchuk too.** On 2026-12-26 the owner played all five sports with them, and the first training game of each. They named no fault except the point sound of the Tennis training, which turned out to be fine, see above. On 2026-12-27 they played all 15 training games. Nobody has played the fitness test or a game of several players with real remotes yet. It pairs with `build/64-Release/wii-sports.exe --remotes <disc image>` while 1 and 2 are held. See [docs/wii_remote.md](docs/wii_remote.md). **Deferred by the owner:** some sounds and some parts of the look of the pairing window are still off. Ask which ones before you change them. The owner first opened Baseball on 2026-12-26 and said that it mostly works. The two faults they named are fixed: the black VS screen and the double vision in the line-up, see [docs/findings.md](docs/findings.md#baseball-2026-12-26). Baseball runs in all its modes in scripted tests since then. Tennis runs in all its modes in scripted tests, see [docs/findings.md](docs/findings.md#tennis-2026-12-26). Golf runs in all its modes in scripted tests, see [docs/findings.md](docs/findings.md#golf-2026-12-26). Boxing runs in all its modes in scripted tests, see [docs/findings.md](docs/findings.md#boxing-2026-12-26). `PortRemote.cpp` reads real Nunchuks since the same day, see [docs/wii_remote.md](docs/wii_remote.md). The fitness test runs to its results, with a guest Mii. **The README has a bar for each part of the game.** Each bar counts parts that were seen. Update it when a new part has run. For a normal game of Bowling, `python tools/bowling_steps.py steps.txt --game --force 4.5 --turn 0.1 0.2 0.3 --move 0.12 0.2 0.08 0.16` writes the steps for `--play`: the way through the menus and the swings of ten frames. It needs an existing save file. Add `--speed 3` to the game to be done in three and a half minutes. At 6 this PC loses frames, and swings fail. `--debug-menu` opens the debug menu of the developers in Bowling and its training games. Its line "強制ステージクリア" makes every throw clear the stage.
4. Listen to the game again. The owner heard gaps in the sound at the first start and in Bowling. They are fixed, but only programs have checked the fix. To hear the hard case, delete the folder `cache` next to the program first: then every shader is new. For a file to listen to, add `--sound game.wav`, which also works hidden. Never put such a file in git. The code is in `src/port/PortSound*.cpp`, see [docs/findings.md](docs/findings.md#sound-2026-12-25).
5. Memory: The arenas and the data of the program are registered with `PortAddressRegister` when the game asks for its memory. Any other memory with models, textures, effects or sound has to be registered too. `tools/sdk_list.py` writes [docs/sdk_functions.md](docs/sdk_functions.md), the SDK functions that the source needs without Aurora.

## Compile check, 2026-12-24

99 files: 47 in `src/Pack/RPUtility`, 52 in `src/Pack/RPSports/RPBowScene`. No errors as 32-bit or as 64-bit.

What changed in the shared headers:

- Inline assembly is plain C++ now. A test of the new math, conversions and pointer helpers passed with MSVC as 32-bit and 64-bit. It is not in the repository.
- `FInv` is an exact `1 / x`, and `FrSqrt` an exact `1 / sqrt(x)`. The Wii refined an estimate, so the last bits can differ.
- `u32` and `s32` are `unsigned int` and `int`. The `unsigned int` overloads next to `u32` ones became duplicates and are gone. Each had the same body, or only called the `u32` one.
- `include/decomp/compat.h` is a real replacement and hides nothing. The check uses it, so the copy in `tools/clang_check/` is unused.
- Hardware registers and the OS globals at fixed addresses (`OS_BOOT_INFO` and others) are only declared. The platform code must define the ones that the linker asks for.
- `OSPhysicalToCached`, `OSPhysicalToUncached` and `OSCachedToPhysical` are gone, because the PC has no such addresses. Code that needs an address with 32 bits uses `port/PortAddress.h`.
- The effect tracks (`ef_res_emitter.h`) keep offsets in the file data instead of pointers.

The check finds compile errors only. It says nothing about linking or about correct behavior.

## Traps

- **Some game code depends on the Wii's object layout, and compiles anyway.** Files describe real objects with padding such as `u8 _10[0x440]`, or the same object with a different struct in each file. The PC lays out vtables, base classes and pointers differently, so this will crash. Use the real types. To find candidates in Bowling and `RPUtility`: `git grep -nE "u8 _[0-9A-F]+\[0x"` (19 files).
- **`extern "C"` prototypes can be wrong without any error.** Many files declare functions of other files themselves. `RPBowCtrlReset` had two arguments swapped, which works on PowerPC and not on the PC. Compare them with the definition, and move them to a shared header. The same goes for a struct that is passed by value (the Wii passes a pointer) and for a returned struct.
- **File structs with pointer members change size on 64-bit.** All known ones are fixed. A new one needs a `static_assert` on its size, because the compiler does not report it. The same goes for arrays of `Res...` objects such as `ResTex`, which hold a pointer.
- **`include/nw4r/math.h` hides the system's `math.h`** if `include/nw4r` is a normal include folder. Search it last (`-idirafter`). `CMakeLists.txt` does this with `CMAKE_CXX_STANDARD_INCLUDE_DIRECTORIES`.
- **MSVC needs `/Zc:__cplusplus`.** Without it, `lang.h` takes the compiler for C++98 and redefines `noexcept`. `ALIGN` must stand in front of a declaration, MSVC accepts it nowhere else.
- **Do not store pointers in the data of a file.** They do not fit on 64-bit. Keep the offsets, and put pointers in a separate struct when loading, as `RPUtlKclFile` and `RPUtlKclHeader` do. If the file has a slot of 4 bytes for a pointer, use `port/PortAddress.h`.
- **Only one thread of the game runs at a time,** as on the Wii, and threads change only inside of OS functions. A loop that waits for an interrupt needs `OSYieldThread()`. Threads of other libraries, such as the callbacks of Aurora, must not call the game or the OS. They use `PortInterruptPost` (`port/PortInterrupt.h`).
- **Aurora has to stay a DLL.** The game replaces `operator new` with its own heaps. When Aurora was linked into the program, it stopped before `main`, because the heaps did not exist yet. The same is true for any other C++ library. Port code must not use `operator new` either.
- **Colors as one number are `0xRRGGBBAA`.** Do not cast the memory of a `GXColor` to `u32`, the PC has the other byte order. Use `ut::Color(color).ToU32()`.
- **Write to the graphics pipe only through `port/PortPipe.h`** or the GX functions. Every `GXBegin` needs its `GXEnd`, or Aurora stops the program.
- **A bad shader stops every later start too.** Aurora keeps its settings in the folder `cache` next to the program. Delete that folder, see [docs/aurora.md](docs/aurora.md).
- **A test cannot see a real remote.** `--hidden`, `--play` and `--speed` turn the search for remotes off. `src/port_aurora` is part of `aurora.dll`: run `tools/aurora_build.py` after a change there, then `tools/link_check.py --aurora`.
- **A training scene of Bowling builds two lanes in one work buffer.** If the pins grow, `gPhysicsBuffer` in `RPBowLane.cpp` has to grow too. The `static_assert` there counts both.
- **The process ends with `TerminateProcess`,** after `PortVideoStop`. With `_Exit`, the shader compiler of Direct3D crashed.
- **`windows.h` does not go together with the WPAD, KPAD and SC headers.** They define `INT32` in another way. Use one of them per file.
- **All game data is big-endian.** The loaders call a `PortEndian...` function (`port/PortEndian.h`), which turns the numbers in place, once. Done: ARC, TPL, BTI, fonts, messages, layouts, models with their animations, effects, sound archives, lights, the Mii files, the collision and the values of Bowling, the maps of the Golf courses. Every other file still needs it. Look at the real struct: a 16-bit scale in the message files was turned with its neighbors at first, and all text was invisible.
- **A union of a number and its bytes has the other order on the PC.** `RFLSetCoordinate` broke the heads of the Miis that way. Use shifts.
- **A texture or other GPU data that is written as `u32` in the code has swapped bytes on the PC.** Write it as bytes. The texture that clears the depth had this fault.
- **A negative float that becomes a `u32` is 0 on the Wii and a huge number on the PC.** Limit it to 0 before the cast. The replay of Tennis stopped the game this way.
- **An effect that counts in dots of a copy looks different in a large window.** Aurora copies at the size of the window. Put `PortAuroraCopySmall` around the copy, and check with `--scale 2`. If the result is copied again, that copy needs it too. Compare with a run at 854x480, where the fault cannot happen.
- **Aurora's frame buffer ends with the picture.** The Wii's has 528 lines, and the game draws helper pictures below the visible part. Use `GXCreateFrameBuffer` for them, as `eggLightTextureManager.cpp` does.
- **Our fixes for Aurora are in `tools/aurora.patch`.** The source in `build/` is not in git, so a change made only there gets lost.
- **Memory of a texture can only be freed after `GXDrawDone`.** Aurora reads it later than the Wii, on another thread. The Mii library freed the parts of the faces too early, and the eyes were full of dots.
- **Do not wait for Aurora on the thread of the game.** A new shader can take a second, and the sound is made by alarms of the game. Wrap such a call in `PortInterruptWait` (`port/PortInterrupt.h`). Alarms and more important threads go on in the meantime.
- **A voice belongs to the mixer.** The game writes to its own copy (`AXVPB.pb`), and only the parts with a sync flag count. Without the flag, a change does nothing. What the game reads back is one frame old.
- **The samples in the sound files stay big-endian.** `PortSoundMixer.cpp` turns them while it plays. Only headers are turned by the loaders.
- **The sounds of the remote need a speaker that works.** `RPSndSpeakerMgr::setRemoteSend` asks `WPADIsSpeakerEnabled`, and otherwise the game plays them on the TV. Keep that, or players with a mouse hear nothing.
- **A real remote takes about 100 reports per second.** More of them make the speaker croak. A made up remote for tests has to have this limit too.
- **An alarm that is late comes once, not as often as it should have.** Code that handles one packet per alarm falls behind. Let it handle everything that waits.
- **Bit fields of file data are declared in reverse order.** MSVC fills them from the lowest bit, the Wii from the highest.
- **A cast from `void*` to a base class without virtual functions can be wrong.** MSVC puts the vtable pointer in front of it. Cast to the real class first, as in `ef_memorymanagertmp.h`.
- **Some buffers of the original only fit 32-bit.** The Mii library had room for a struct with 4-byte pointers, and the heap for assert messages was too small.
- **Display lists stay big-endian.** Aurora reads them in the order of the Wii. Code that looks into them itself has to turn the numbers, and must stop at the end of the list.
- **Aurora stops the program when a display list reads outside an array.** The Wii just reads other memory. Set every array that a model loads from, also for shadows.
- **`clang-tidy --allow-no-checks` does nothing when no check is on, and still exits with 0.** The script tests itself with a deliberate error first. Keep that.

## Known hard parts

- [Aurora](https://github.com/encounter/aurora) (MIT) covers 229 of the 422 SDK names: most of GX, DVD, the Wii Remote (without its speaker), math and the clock. It has no sound, no threads and no Wii save data. The threads are our own. Our GX and DVD headers match its types and parameters. Keep it so, because the linker does not notice a difference. Read [docs/aurora.md](docs/aurora.md) before you use it.
- [SportsRecomp](https://github.com/Hottuck71/SportsRecomp) already runs the game as a static recompilation. Use it to compare behavior. It is GPL-3.0: take facts, not code, because this project is CC0.
- Two data blocks of the program are not in the repository, because they are game data. The port reads them from `main.dol` on the player's disc (`src/port/PortDisc.cpp`).

## Machine

| Item | Where |
| --- | --- |
| Python 3.12 | `C:\Users\Development\AppData\Local\Programs\Python\Python312\python.exe`, in another Windows account. It is not on PATH. The bare `python` is only the Microsoft Store placeholder |
| Visual Studio 18 Community | MSVC 14.52, Windows SDK 10.0.26100. Its folder also has CMake and ninja |
| Clang | Not installed. Visual Studio has only `clang-tidy` and `clang-format` (LLVM 22). To build with Clang, install LLVM (`winget install --source winget LLVM.LLVM`) or the Clang tools of Visual Studio. Ask the owner first |
| Disc image | `../wii-sports-decompilation/orig/RSPE01_01/RSPE01.iso`, the owner's own dump. Read it there. Do not change it or copy it into git |
| Decompilation | `../wii-sports-decompilation`. It is finished. Do port work only here |

## Rules from the owner

- Never commit game files or anything taken from the disc. The only exception is the six screenshots in `docs/images`, which the owner asked for on 2026-12-26 for the README. Never use downloaded copies of the game or leaked source.
- End every commit message with a `Co-Authored-By` line that names the Claude model used.
- Commits use the name `EliteDro2003` and an empty email. Both are set in the local git config of this checkout. Keep them, and set them again in a new clone.
- Ask before you push. The repository is public since 2026-12-26, so everyone sees a push at once.
- The port's own code is CC0 1.0 (`LICENSE`), chosen on 2026-12-31. Do not add code under the GPL or without a license. The README lists the parts with other terms.
- Keep the documents about the desktop version only. The owner had other plans removed from them.
- Keep slow commands short: split them and run the parts at the same time.
- In the decompilation repository, chat replies are terse by default ("caveman mode"). Ask whether the owner wants that here too.

## Make a release

1. Build with `python tools/link_check.py --aurora`, then `python tools/release.py v0.1.0` with the new version. The ZIP goes to `build/release`.
   It needs the starter list `build/64-Release/initial_pipeline_cache.db`, which is not in the repository. After a change of the drawing, or of Aurora's settings for shaders, play each sport and make the list again with `tools/shader_list.py`.
2. Unpack it somewhere else and start it with a `PATH` that only has the folders of Windows. That shows whether a DLL is missing.
3. Ask the owner, then push, and make the release with `gh release create`. The website is `site/index.html`, and GitHub shows the copy on the branch `gh-pages`.

The first one is v0.1.0 of 2026-12-27, a pre-release. v1.0.0 of 2026-12-30 is the first full release. The owner chose to publish the finished program.

## Open decisions for the owner

- **Photos in the public repository.** `assets/credits` has the profile photos of 43 GitHub accounts, some with real faces. A push publishes them. The other way is to keep only the names in git and to load the photos while building.
- **Install LLVM** or the Clang tools of Visual Studio, or build with MSVC first.

## Session log

- **2026-12-24 (setup):** created the repository, imported the source, ran the compile check, added `tools/clang_check.py` and this file.
- **2026-12-24 (headers):** fixed the shared headers and the four source files with missing math names. The check went from 2 to 99 files as 32-bit and to 93 as 64-bit.
- **2026-12-24 (loaders):** fixed the last six files as 64-bit, and three layout mismatches in Bowling. Tested the loaders with synthetic data. Started `docs/findings.md`.
- **2026-12-24 (aim):** `RPBowCtrl.cpp` uses the real types. The aim has one layout and one set of prototypes in the new `RPBowCtrl.h`. Tested with stubs at both sizes.
- **2026-12-25 (camera):** corrected the paths in this file. The game flows of Bowling use the real `RPBowCamera`, and `RPBowSequenceCamera` is gone. All 99 files still pass at both sizes.
- **2026-12-25 (lane sound):** `RPBowLane.cpp` uses the real `RPBowSoundObject`. All 99 files still pass at both sizes. Found four more files that call the sound object through vtable slots.
- **2026-12-25 (other sounds):** those four files call the real functions now. No Bowling file has its own view of the sound object any more. All 99 files still pass at both sizes.
- **2026-12-25 (pin and ball):** the lane code uses the real types, and `RPSportsUtlModelRigid` has functions for its parameters, spin and replay state. A `static_assert` checks that the larger 64-bit pins fit into the work buffer. Tested the replay copies and the recorder at both sizes.
- **2026-12-25 (standing pins):** `RPBowLaneGetStandingPins` returns `PinStatus`, as its callers expect. The MSVC symbols match in all five files, as 32-bit and 64-bit.
- **2026-12-25 (`GXColor`):** all C++ files use `GXColor{...}`, which MSVC accepts. It compiles 24 of the 26 files that this touches, with the three Bowling game flows. `RPBoxGlove.cpp` and `HBMBase.cpp` had other errors, see the next entry.
- **2026-12-25 (Home Menu, boxing glove):** `RPBoxGlove.cpp` and all six files of `homebuttonMiniLib` compile with Clang and MSVC, as 32-bit and 64-bit.
- **2026-12-25 (build):** added `CMakeLists.txt` and `tools/link_check.py`. Bowling compiles with MSVC and misses 356 symbols when linking. The list is sorted in `docs/findings.md`. Nothing was run.
- **2026-12-25 (declarations):** fixed the six wrong declarations and two double definitions that the first link found. 351 symbols are missing now, and all of them are in other folders or in the Wii SDK.
- **2026-12-25 (math and sound manager):** the four files that Bowling needs compile now: `math_types.cpp`, `math_arithmetic.cpp`, `snd_AxManager.cpp` and `RPSysStringUtility.cpp`. Of the 351 missing symbols, 323 are in files that compile, and 28 are Wii SDK functions.
- **2026-12-25 (whole link):** the link covers the whole source now, except the files that do not compile (15 as 32-bit, 37 as 64-bit). The port needs 406 functions and variables of the Wii SDK. The link also found three wrong declarations and six functions that nothing defines.
- **2026-12-25 (nine names):** those nine are fixed. Every symbol that is still missing is Wii SDK or belongs to a file that does not compile. The Home Menu has no code to delete itself, because the original has none. The port has to add it if it needs it.
- **2026-12-25 (rest of the source):** 35 more files compile, so only the two that need disc data are left out. 427 symbols are missing at both sizes, and 422 are Wii SDK. Added `port/PortAddress.h`. Fonts, texture palettes and the Golf collision are no longer changed in memory. Tested the new code with synthetic data at both sizes. Nothing was run with real game data.
- **2026-12-25 (Aurora):** compared the 422 SDK names with the source of Aurora. The result is in `docs/aurora.md`. No platform code was written, and Aurora was not built.
- **2026-12-25 (headers):** `GXTexObj`, `GXTlutObj`, `DVDFileInfo`, `GXSetArray` and four smaller things now match Aurora. The texture objects of materials moved out of the model files (`port/PortSideData.h`). Both sizes compile and link as before, 427 symbols are missing. Tested with synthetic data at both sizes, not with a real model. `ResTexPlttInfoData` still had the wrong size on 64-bit.
- **2026-12-25 (file structs):** fixed `ResTexPlttInfoData`, the texture patterns and the five structs of the effect files. Compared all class layouts at both sizes to find them. Both sizes compile and link as before. Tested with synthetic files.
- **2026-12-25 (threads):** wrote the 31 functions for threads, mutexes, messages, alarms and interrupts, the first platform code. 396 symbols are missing now, 391 of them Wii SDK. Tested alone at both sizes. No game code has run on it yet.
- **2026-12-25 (Aurora built):** `tools/aurora_build.py` builds Aurora as 64-bit, and `tools/link_check.py --aurora` links the source with it. 186 symbols are missing, sorted in `docs/aurora.md`. No window, no drawing yet.
- **2026-12-25 (small platform parts):** wrote the 106 simple functions: math, settings, processor, the rest of OS, and sound without a mixer. Aurora is a DLL now, because it got its memory from the heaps of the game. 84 symbols are missing with Aurora, 290 without. Heaps, system font and voices of the game ran in a test.
- **2026-12-25 (graphics pipe and screen):** connected the graphics pipe to Aurora, wrote the rest of GX and the screen timing (VI). 59 symbols are missing with Aurora, 270 without. The start of the game's system and its frame loop ran, hidden and in a window, and the colors were compared. Fixed colors in the wrong byte order and `TextWriterBase::Printf`. Details and choices are in `docs/findings.md`.
- **2026-12-25 (the game starts):** added save data as files, stand-ins for pairing and the message board, the disc image, and the byte order of the common file formats. The program links with Aurora. The real start runs up to the menus, and the save file works. Bowling crashes while it loads. All runs were hidden, because the screen of the PC was locked.
- **2026-12-25 (Bowling loads):** Bowling shows the lane and runs up to the first throw, 82 seconds without a crash. Replaced the fixed-offset views, fixed prototypes with arguments in another order, and turned the collision and the value files. Started `docs/fan_findings.md`. All runs were hidden.
- **2026-12-25 (first throw):** `--play` can move the remote, and `tools/bowling_steps.py` writes the swings. The ball rolls, 9 and 8 pins fell in two runs, and the score sheet counts. Fixed a ball that curved into the gutter, because `CalcContact` left its results unset. Four hidden runs did not crash or stop.
- **2026-12-25 (whole game):** three scripted games of Bowling. One ended with 82 points on the scorecard. One went on to the skill level and back to the menu, with a strike. The third had a spare, but its script ended one ball too early. Nothing crashed, and no game code had to change. Added `--speed`, which runs the clock of the game faster. All runs were hidden.
- **2026-12-25 (colors of the Miis):** the Miis have the right colors in the menus and in Bowling, and all six guest heads show in every run. Two faults were in Aurora (`tools/aurora.patch`), two in our source: the place of the light maps and the axes of the heads. All runs were hidden.
- **2026-12-25 (sound):** wrote the mixer and the output to Windows, and brought in the effects from the decompilation. The title, the menus and a whole game of Bowling have sound. The decoder agrees with values that the files hold for this. A run in real time had no gap. Nobody has listened to it yet, and nothing was compared with a Wii.
- **2026-12-25 (first listening):** the owner played with sound and reported a crack at the start, gaps in Bowling, and Miis with broken eyes. The gaps came when Aurora made new shaders and the game waited. The sound goes on now: with an empty shader cache, a run in real time had 10 gaps before and none after, two times. The eyes read memory that was already free. The jagged hair of Guest A is the real shape of the model. Added `--scale`. The owner has not listened to the new version yet.
- **2026-12-26 (training games, four players):** all three training games of Bowling run, and so does a whole game with four players. Fixed a work buffer that was too small on 64-bit, and a material that Aurora refused. Added `--debug-menu`, which opens the hidden debug menu, and Japanese letters in the system font. All runs were hidden.
- **2026-12-26 (real Wii Remote, prepared):** `src/port_aurora/PortRemote.cpp` reads real remotes over Bluetooth: buttons, motion, pointer, rumble and lamps, for up to four. Added `--test-remote`, `--no-remote` and `--bar-below`. Tested only with a program that acts like a remote. The pointer gives the same results as the KPAD code of the Wii, and the game bowled a strike with it. Later that day the owner paired a real one with the new `--pair-remote`, and it measures right.
- **2026-12-26 (window for pairing):** `--remotes` opens a window in the style of the menus. It shows how to pair, the state, and the four players, and then starts the game. Its art comes from the disc and its sounds from WAV files of the player. Tested only hidden, with simulated remotes and simulated Bluetooth.
- **2026-12-26 (Baseball):** the VS screen shows, and the line-up has no double vision, also in a large window. Two faults were in Aurora (`tools/aurora.patch`), one in our source, and one came from the size of the window. A scripted game of three innings runs up to the results and into the next one. All runs were hidden.
- **2026-12-26 (Tennis):** a scripted game runs from the choice of places to the results, and all three training games run. Fixed one stop at the first replay, a negative float that became a `u32`. All runs were hidden.
- **2026-12-26 (Golf):** scripted games ran on all courses, and in all three training games. Fixed the byte order of the course maps. Aurora asks Dawn to guard the device between threads now, after one rare stop. The README shows the progress of each part. All runs were hidden.
- **2026-12-26 (Boxing):** a scripted match runs to the knockout, the replay and the skill level. All three training games run to their results, and a match of two players runs in the split screen to its results. Fixed one fault: a boxer or a sandbag read the power and the damage of a punch from wrong places, on 32-bit and 64-bit. `--play` can move a Nunchuk now, and `--play-remotes 2` adds a second remote. Real Nunchuks came later that day, see below. All runs were hidden.
- **2026-12-26 (Nunchuk):** `PortRemote.cpp` reads real Nunchuks: motion, stick, C and Z, plugged in or out at any time. `--test-remote` prints them. Tested with a program that acts like a remote with a Nunchuk, also with a loose plug, another extension and a bad calibration. The simulated remote played Boxing in real time, hidden. Nobody has tried a real Nunchuk yet.
- **2026-12-26 (Baseball, the rest):** a game of two players and all three training games run to their results in scripted tests, with hits, runs and home runs. Nothing had to be fixed. All runs were hidden. The swings were timed by a test copy of the batter, which is not in the repository.
- **2026-12-26 (Tennis, the rest):** best of 3, best of 5, and matches of two, three and four players run to their results in scripted tests. Nothing had to be fixed. `--two-remotes` became `--play-remotes N`, for up to four. All five sports have now run in all their modes. All runs were hidden. A test copy of the players hit most of the balls, it is not in the repository.
- **2026-12-26 (Fitness test):** two scripted tests run to their results, one with the three first events and one with only Boxing. The graph, the window for a second test on one day, the choice without a Nunchuk and quitting work too. Nothing had to be fixed. All runs were hidden. The port has only guest Miis, so no result is kept after the game closes.
- **2026-12-26 (Pause menu, Home Menu):** both work, in scripted tests. Fixed: "Reconnect" in the Home Menu turned the remote off for good, and the volume there would have sent sounds to a speaker that the port does not have. All runs were hidden. Nobody has tried Reconnect with a real remote.
- **2026-12-26 (Own Miis):** the folder `miis` next to the program holds Miis of the player, and the game keeps their records. See the end of [docs/findings.md](docs/findings.md). Not tried with Miis of a real Wii.
- **2026-12-26 (Config program):** `wii-sports-config.exe` sets the window, screen, aspect ratio, resolution and anti-aliasing, and adds Miis from files or a Wii Remote. "Launch" starts the game, and the game opens it at the first start. It connects remotes while it is open, and can give the game a terminal. `tools/link_check.py --aurora` builds it too. The game reads Miis from the remote. Anti-aliasing needed a fix in Aurora: run `tools/aurora_build.py` again. All runs were hidden. The owner wants to test it on a 2560x1440 screen.
- **2026-12-26 (Ten notes of the owner):** pairing messages, sounds, pulse, faster pairing, the right screen, the pairing window after "Launch", support for redrawn strap pictures (not in use), and no more doubled backgrounds. See the end of [docs/findings.md](docs/findings.md#ten-notes-of-the-owner-2026-12-26).
- **2026-12-26 (Search and setup guide):** the README names what people search for ("Wii Sports PC port", "Windows", "recomp") and has a FAQ. [AGENTS.md](AGENTS.md) leads an AI assistant through the setup on the PC of a player. `site/index.html` is a landing page like the one of the decompilation. The README shows six screenshots at 2560x1440 with Guest B. The one of the pairing window comes from a test copy with a simulated remote. The owner made the repository public on the same day. The page is online at https://elitedro2003.github.io/wii-sports-native/, from the branch `gh-pages`. After a change of `site/index.html`, put the new file there too. When a claim in the README changes, change the page and the GitHub description too.
- **2026-12-27 (Tennis point sound):** looked for the cut in the point sound and found none, from the sound file to the buffer of Windows. No code was changed. The owner compared three recordings, found them fine and closed it.
- **2026-12-27 (Credits):** a page with everybody who made this possible shows for 5 seconds between the pairing window and the game. `tools/credits_update.py` updates it from GitHub. An earlier version that scrolls is saved in `build/credits-scroll`, only on the PC of the owner, with a note on how to bring it back. See the end of [docs/findings.md](docs/findings.md#the-credits-2026-12-27). Not tried with a real remote.
- **2026-12-27 (Notices):** a page with the disclaimers shows before every start and waits for A. See [docs/findings.md](docs/findings.md#the-notices-2026-12-27) for the reasons and the tests. The folder `build` was missing at the start of this day, and with it the sounds that the owner had chosen for the pairing window.
- **2026-12-27 (Five notes on the pairing window):** sounds from the disc, a pulse only while it pairs, smooth movement, black gaps between the pages, and all windows on the chosen screen. The owner has not judged it yet. See [docs/findings.md](docs/findings.md#five-notes-on-the-pairing-window-2026-12-27).
- **2026-12-27 (Restart of the PC):** the Bluetooth driver of Windows crashed the PC, most likely because the program ended while it sent the pairing code. A helper program pairs now, which nothing cuts off. Nobody has tried it with a real remote since. The terminal closes with the game, and errors are in `error.txt`. See [docs/findings.md](docs/findings.md#the-pc-restarted-while-the-port-ran-2026-12-27).
- **2026-12-27 (Left mouse button):** it is A also with a real remote, and very short clicks count. The owner chose new sounds for the pairing window, see [docs/wii_remote.md](docs/wii_remote.md). See [docs/findings.md](docs/findings.md#the-left-mouse-button-is-a-2026-12-27).
- **2026-12-27 (one window, HOME menu, speaker):** the pages and the game share one window, the notices come faster, a mouse that does not move is hidden, and the HOME menu has "Return" and "Quit Program". The speaker of the remote gets its sounds. Tested with simulated remotes only. See [docs/findings.md](docs/findings.md#the-speaker-of-the-remote-2026-12-27). Later that day: a real remote croaked at 6000 samples per second, so it now gets 3000, with four reports ahead. The owner chose that by ear with `--test-speaker`.
- **2026-12-27 (end after the notices):** the game could end by itself after the notices, because its output streams were broken by the change of the terminal. Fixed in `PortSettings.cpp`. See [docs/findings.md](docs/findings.md#the-game-ended-after-the-notices-2026-12-27).
- **2026-12-29 (shaders of the picked sport first):** the ZIP gets a starter list of shaders, the picked sport comes first, and up to four threads make them. Measured with an empty cache in Golf and Boxing, with scripts only. v1.0.0 has it. See [docs/findings.md](docs/findings.md#the-shaders-of-the-picked-sport-come-first-2026-12-29).
- **2026-12-30 (documentation):** every file of the port says at its top what it does, and its functions have comments. Added [docs/port_code.md](docs/port_code.md), and corrected guides that were out of date. No code changed. The README has a new picture of the pairing page. The whole source compiles as 32-bit too, which was checked again.
- **2026-12-30 (v1.0.0):** the first full release. Compared with v0.1.0, only the shaders of the picked sport first and the starter list are new for a player.
- **2026-12-31 (license):** the owner chose CC0 1.0 for the port's own code. Added `LICENSE`, the MIT text of Aurora for `tools/aurora.patch`, and a table in the README. The ZIP of v1.0.0 does not have `LICENSE.txt` yet, the next one will.
