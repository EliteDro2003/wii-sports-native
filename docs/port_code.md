# Map of the port's own code

This page is for a first visit to the code that makes the game run on the PC. The game itself is in [code_map.md](code_map.md), and the reasons and tests behind each part are in [findings.md](findings.md).

Each file starts with what it does. The functions that other files use are explained in the header with the same name, and the smaller ones above their code.

## The parts

| Part | Folder | What it becomes |
| --- | --- | --- |
| The game, with small changes for the PC | `src`, `include` | `wii-sports.exe` |
| The platform: what the Wii and its SDK did | `src/port`, `include/port` | `wii-sports.exe` |
| Additions to Aurora: window, remotes, pages before the game | `src/port_aurora` | `aurora.dll` |
| Fixes in Aurora | `tools/aurora.patch` | `aurora.dll` |
| The settings program | `src/config` | `wii-sports-config.exe` |

Aurora is a DLL because the game replaces `operator new` with its own heaps. For the same reason, code in `src/port` must not use `operator new`. The game and `src/port_aurora` meet only in [PortAurora.h](../include/port/PortAurora.h), which has plain C functions.

## From the start to the first picture

1. `main` in [main.cpp](../src/main.cpp) sets up the messages for a crash and calls `PortOptionsRead`, which reads the parameters and the settings. Without a `settings.ini` it opens the settings program first.
2. `PortDiscOpen` opens the disc image of the player and checks that it is the right game.
3. `PortOptionsBeforeGame` shows the pages before the game: pairing, credits and notices.
4. The game starts as on the Wii. When it asks for its memory, `PortSystem.cpp` gives it two blocks and registers them with `PortAddress`.
5. `GXInit` in `PortGraphics.cpp` starts Aurora in the window that the pages used.
6. `VIInit` in `PortVideo.cpp` starts the alarm that takes the place of the TV.

## The platform: `src/port`

### Program and settings

| File | What it does |
| --- | --- |
| [PortOptions.cpp](../src/port/PortOptions.cpp) | Parameters of the program, also for tests: hidden runs, pictures, scripted remotes. The list is in [PortOptions.h](../include/port/PortOptions.h) |
| [PortSettings.cpp](../src/port/PortSettings.cpp) | `settings.ini`, the chosen disc image, and the terminal. Both programs use it |
| [PortPath.cpp](../src/port/PortPath.cpp) | Paths next to the program |
| [PortCrash.cpp](../src/port/PortCrash.cpp) | Prints the place and the stack of a crash |

### System

| File | What it does |
| --- | --- |
| [PortThread.cpp](../src/port/PortThread.cpp) | Threads, mutexes, messages, alarms and interrupts. One thread of the game runs at a time. See also [PortInterrupt.h](../include/port/PortInterrupt.h) |
| [PortSystem.cpp](../src/port/PortSystem.cpp) | Memory, errors, power button, settings of the console, and the processor |
| [PortMath.cpp](../src/port/PortMath.cpp) | Matrices and vectors, which the SDK has in assembly |
| [PortFont.cpp](../src/port/PortFont.cpp) | The font that is built into the Wii, drawn with a font of Windows |

### Picture

| File | What it does |
| --- | --- |
| [PortPipe.h](../include/port/PortPipe.h) | Writes to the graphics pipe. All drawing goes through it or through GX functions of Aurora |
| [PortGraphics.cpp](../src/port/PortGraphics.cpp) | The GX functions that Aurora lacks, or that need more than Aurora does |
| [PortVideo.cpp](../src/port/PortVideo.cpp) | Screen timing (VI), about 60 pictures per second, and what happens when the player closes the window |
| [PortShaders.cpp](../src/port/PortShaders.cpp) | Makes the shaders of the picked sport first |

### Sound

| File | What it does |
| --- | --- |
| [PortSound.cpp](../src/port/PortSound.cpp) | The functions of AX and AI: voices, and an alarm that makes a frame every 3 ms |
| [PortSoundMixer.cpp](../src/port/PortSoundMixer.cpp) | What the sound chip did: decodes, filters and mixes the voices |
| [PortSoundOutput.cpp](../src/port/PortSoundOutput.cpp) | Plays the result through Windows, or writes a WAV file |

### Files and data

| File | What it does |
| --- | --- |
| [PortDisc.cpp](../src/port/PortDisc.cpp) | Opens the disc image, and brings the end of each read to the thread of the game. Also reads the data that the original has in its program (`main.dol`) |
| [PortNand.cpp](../src/port/PortNand.cpp) | Save data, as files in the folder `save` |
| [PortMii.cpp](../src/port/PortMii.cpp) | Puts the Miis of the folder `miis` into the Mii database |
| [PortEndian.cpp](../src/port/PortEndian.cpp) | Turns the numbers of game files into the byte order of the PC. The larger formats have files of their own: [effects](../src/port/PortEndianEffect.cpp), [Mii faces](../src/port/PortEndianFace.cpp), [layouts](../src/port/PortEndianLayout.cpp), [models](../src/port/PortEndianModel.cpp), [sound](../src/port/PortEndianSound.cpp) |
| [PortAddress.cpp](../src/port/PortAddress.cpp) | Numbers of 32 bits in place of pointers, for formats that have no room for more |
| [PortSideData.cpp](../src/port/PortSideData.cpp) | Objects that are larger on the PC than their room in a file |

### Devices

| File | What it does |
| --- | --- |
| [PortDevice.cpp](../src/port/PortDevice.cpp) | What the game asks of a remote besides its buttons: speaker, Miis, pairing. Also the message board, which always fails |

## In the DLL: `src/port_aurora`

| File | What it does |
| --- | --- |
| [PortAurora.cpp](../src/port_aurora/PortAurora.cpp) | Window, start and end of a picture, settings of the picture, and remotes made up for tests |
| [PortPair.cpp](../src/port_aurora/PortPair.cpp) | Pairs Wii Remotes with Windows. A helper program does it, because a program that ends in the middle can crash the Bluetooth driver |
| [PortRemote.cpp](../src/port_aurora/PortRemote.cpp) | Reads real Wii Remotes: buttons, motion, pointer, Nunchuk, rumble, speaker and Miis. Also the mouse |
| [PortRemoteWindow.cpp](../src/port_aurora/PortRemoteWindow.cpp) | The pages before the game: pairing, credits and notices |
| [PortRemoteSound.cpp](../src/port_aurora/PortRemoteSound.cpp) | Makes the sounds of those pages from the disc |
| [PortWindow.hpp](../src/port_aurora/PortWindow.hpp) | The one window that all of them share |

[aurora.md](aurora.md) explains what Aurora provides and what the patch changes. [wii_remote.md](wii_remote.md) has the details of the remotes.

## The settings program: `src/config`

[Config.cpp](../src/config/Config.cpp) is all of it. It writes `settings.ini` and the folder `miis`. For a real remote it starts the game with `--wait-remotes`, and reads one word per line from it.

## Changes inside the game code

The source of the game came from the decompilation with commit `a068245`. This shows everything that the port changed in it since then:

```powershell
git diff a068245 -- src include ":!src/port" ":!src/port_aurora" ":!src/config" ":!include/port"
```

These kinds are all over the code and have no comment of their own:

| What you see | Why |
| --- | --- |
| `PortEndian...(pFile)` at the start of a loader | The file has the byte order of the Wii |
| `PortAddressFromPointer`, `PortPointerFromAddress` | The format has 32 bits for a pointer |
| `PortSideDataGet` | The object does not fit into its room in the file |
| `GXSetArray` with a size and `GX_ARRAY_LE` | Aurora needs to know how much to read, and in which order |
| `GXColor{...}`, `ALIGN(32)` in front | MSVC does not accept the original form |
| The real class in place of a struct with padding | The PC has another layout for objects |

Casts, prototypes with the right types and plain C++ in place of assembly have none either. A change to what the game does has a comment at its place, often with `PORT:` in front.

## The tools

| File | What it does |
| --- | --- |
| [aurora_build.py](../tools/aurora_build.py) | Downloads Aurora, puts the patch on it, and builds `aurora.dll` |
| [link_check.py](../tools/link_check.py) | Builds the game and the settings program, and lists missing symbols |
| [clang_check.py](../tools/clang_check.py) | Finds compile errors with Clang, in Bowling and `RPUtility` unless told otherwise |
| [sdk_list.py](../tools/sdk_list.py) | Writes [sdk_functions.md](sdk_functions.md) |
| [bowling_steps.py](../tools/bowling_steps.py) | Writes a file for `--play` that bowls |
| [shader_list.py](../tools/shader_list.py) | Makes the starter list of shaders from caches |
| [credits_update.py](../tools/credits_update.py) | Updates the names and photos of the credits |
| [strap_pictures.py](../tools/strap_pictures.py) | Puts redrawn pictures into the strap screen |
| [release.py](../tools/release.py) | Makes the ZIP of a release |

## Rules for new code

- Say at the top of a file what it does, and which part of the Wii it stands for.
- Explain a function in its header if other files use it, and above its code if not. Leave out what the name says already. A function of the SDK needs a comment only if it acts differently here.
- Say why, not only what. Most of this code looks odd until one knows what the Wii did.
- The port is [CC0](../LICENSE). Take no code from projects under the GPL, or from ones without a license. Code under MIT or Apache 2.0 is fine if its license goes into `licenses`.
- Put `PORT:` in front of a comment in the code of the game.
- After a change in `src/port_aurora` or `tools/aurora.patch`, run `tools/aurora_build.py` before `tools/link_check.py --aurora`.
