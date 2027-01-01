# Wii Sports PC port for Windows

An unofficial **Wii Sports PC port**: the 2006 Nintendo Wii game as a native Windows program, without an emulator.
It is built from the finished [Wii Sports decompilation](https://github.com/EliteDro2003/wii-sports-decompilation), which started from [doldecomp/ogws](https://github.com/doldecomp/ogws), and it runs from your own disc image.

- **All five sports:** Tennis, Baseball, Bowling, Golf and Boxing, with their training games and the fitness test
- **Real Wii Remote and Nunchuk** over Bluetooth, or mouse and keyboard
- **Higher resolutions:** tested up to 2560x1440, with anti-aliasing, in a window or full screen
- **Your own Miis,** from files or from a Wii Remote
- **Save data** on your PC

[Download](#download-and-play) · [Screenshots](#screenshots) · [Progress](#progress) · [Build it](#build-it-yourself) · [FAQ](#faq) · [Documentation](#documentation) · [Credits](#credits) · [License](#license)

**Status: version 1.0.0.** The [patch notes](https://github.com/EliteDro2003/wii-sports-native/releases/tag/v1.0.0) say what is new. The game starts from your disc image, with its menus, music, sounds and save data. All five sports run in all their modes, and so does the fitness test. A real Wii Remote works, and so does its Nunchuk, which Boxing needs. A person has played all five sports and all the training games with them. What nobody has confirmed yet is under [Progress](#progress).

## Download and play

You need 64-bit Windows, of which only Windows 11 was tested, and a disc image of your own copy of Wii Sports, US Revision 1 (`RSPE01`). For the sports you also need a real Wii Remote and Bluetooth, and a Nunchuk for Boxing.

1. Download the ZIP from [the newest release](https://github.com/EliteDro2003/wii-sports-native/releases/latest) and unpack all of it into a folder of its own.
2. Start `wii-sports-config.exe` and click "Launch". The first time it asks for your disc image.
3. Hold 1 and 2 on the Wii Remote to pair it, see [Real Wii Remote](docs/wii_remote.md).

The program is not signed, so Windows may warn before the first start. No game files are included.

At the first start, the program prepares its graphics in the background for up to about a minute. The sport that you pick comes first. Short stops can happen until then.

**Coming from an older version?** Unpack the new one into a new folder, and copy the folders `save` and `miis` and the file `settings.ini` into it from the old one. If your disc image is in the old folder as `game.iso`, move it too.

### Controls and settings

The mouse is the pointer. Its left button or Space is A, its right button is B. The left button also works while a real Wii Remote is connected. The keys 1 and 2, the arrows, Enter (plus), Tab (minus) and Backspace (Home) are the other buttons. The save data is in the folder `save` next to the program. Keep that folder when you change to a newer version.

`wii-sports-config.exe` has the settings: window or full screen, which screen, aspect ratio, resolution and anti-aliasing. "Launch" does not ask for the disc image if it is next to the program: an `.iso` with any name is renamed to `game.iso`. The game opens this program by itself at its first start. It also adds your own Miis, from files or from a connected Wii Remote, and can open a terminal with the messages of the game. The Miis are in the folder `miis` next to the program.

"Launch" also opens a window that pairs up to four real Wii Remotes. Without the settings program, add `--remotes` for it. After it, the credits show for 5 seconds.

Before every start, a page tells what to know before you play. It waits for A: on a Wii Remote, with a click or with Space.

## Screenshots

Taken from this port at 2560x1440 with 4x anti-aliasing. Click one for the full size.

| Tennis | Baseball |
| --- | --- |
| [![Wii Sports Tennis running natively on a Windows PC](docs/images/tennis.jpg)](docs/images/tennis.jpg) | [![Wii Sports Baseball running natively on a Windows PC](docs/images/baseball.jpg)](docs/images/baseball.jpg) |

| Bowling | Golf |
| --- | --- |
| [![Wii Sports Bowling running natively on a Windows PC](docs/images/bowling.jpg)](docs/images/bowling.jpg) | [![Wii Sports Golf running natively on a Windows PC](docs/images/golf.jpg)](docs/images/golf.jpg) |

| Boxing | Pairing a Wii Remote |
| --- | --- |
| [![Wii Sports Boxing running natively on a Windows PC](docs/images/boxing.jpg)](docs/images/boxing.jpg) | [![The window that pairs real Wii Remotes with the PC](docs/images/controller-pairing.png)](docs/images/controller-pairing.png) |

## Progress

_As of 2026-12-30._

### 90% seen working

Each bar counts the parts of the game that ran and looked right, out of all its parts. It does not say how much work is left.

| Part | Progress | | Seen |
| --- | --- | --- | --- |
| **All** | `███████████████████████░░` | **90%** | 47 of 52 |
| Menus and save data | `██████████████████████░░░` | **89%** | 8 of 9 |
| Bowling | `█████████████████████████` | **100%** | 5 of 5 |
| Golf | `█████████████████████████` | **100%** | 8 of 8 |
| Tennis | `█████████████████████████` | **100%** | 7 of 7 |
| Baseball | `█████████████████████████` | **100%** | 5 of 5 |
| Boxing | `█████████████████████████` | **100%** | 5 of 5 |
| Fitness test | `█████████████████████████` | **100%** | 2 of 2 |
| Sound | `███████████████████░░░░░░` | **75%** | 3 of 4 |
| Controls | `██████████████░░░░░░░░░░░` | **57%** | 4 of 7 |

| Part | Works | Not seen yet |
| --- | --- | --- |
| Menus and save data | Title, save data, main menu, choice of players and Miis, your own Miis, skill level, pause menu, Home Menu | Message board |
| Bowling | A game alone and with four players, all three training games | - |
| Golf | Beginner, Intermediate, Expert, all nine holes, two players, all three training games | - |
| Tennis | A single game, best of 3, best of 5, two to four players, all three training games | - |
| Baseball | A game alone and with two players, all three training games | - |
| Boxing | A match alone and with two players, all three training games | - |
| Fitness test | The test, the graph of your results. Only with a guest Mii, which does not keep them | - |
| Sound | Music, effects, reverb, the speaker of the remote, a little duller than on a Wii | |
| Controls | Mouse and keyboard, buttons and motion of a real Wii Remote, a real Nunchuk, rumble | Pointer with a sensor bar, several real remotes |

What these numbers do not say:

- Nothing was compared with a Wii, neither the picture nor the sound.
- Most of it was seen in pictures of scripted tests. With a real Wii Remote, a person has played all five sports and all the training games. The fitness test and games of several players ran only in scripted tests.
- "Works" means that it ran to its end without a stop and without a visible fault. Rare cases can still fail.

The code itself is further than that:

| Code | Progress | | |
| --- | --- | --- | --- |
| Compiles, as 32-bit and 64-bit | `█████████████████████████` | **100%** | 870 of 870 files |
| Links, as 64-bit | `█████████████████████████` | **100%** | nothing is missing |

## Build it yourself

You need Visual Studio with C++, Python and a disc image of your own copy of Wii Sports, US Revision 1 (`RSPE01`):

1. `python tools/aurora_build.py` downloads and builds [Aurora](https://github.com/encounter/aurora), the graphics library. This is needed once.
2. `python tools/link_check.py --aurora` builds `build/64-Release/wii-sports.exe`.
3. `build/64-Release/wii-sports.exe <path of the disc image>`

**Setting it up with an AI assistant?** Tell it to read [AGENTS.md](AGENTS.md) first. It has each step, how to check it, and what to do about errors.

## FAQ

### Can I play Wii Sports on PC without an emulator?

Yes. This port turns the game's code into a normal Windows program. It does not need Dolphin or another emulator. You need a disc image of your own copy.

### Where can I download the Wii Sports PC port?

On [the releases page](https://github.com/EliteDro2003/wii-sports-native/releases) of this repository, as a ZIP for Windows. You can also [build it yourself](#build-it-yourself).

### Does it include the game, a ROM or an ISO?

No. It contains no game files. It reads the pictures, sounds and levels from your own disc image.

### Which version of Wii Sports do I need?

US Revision 1, game ID `RSPE01`. Other versions are not supported.

### Does it work with a real Wii Remote?

Yes, over Bluetooth. Hold 1 and 2 to pair it, see [how to use a real Wii Remote on PC](docs/wii_remote.md). Boxing needs a Nunchuk. Rumble works. The pointer with a sensor bar and several real remotes at once are not confirmed yet.

### Can I play without a Wii Remote?

You can use the menus with mouse and keyboard. To swing, throw or punch you need the motion of a Wii Remote.

### Is this a Wii Sports recomp?

Not in the strict sense. A recompilation (recomp) translates the machine code of a game by program. This is a source port: it compiles readable C++ code from the decompilation (decomp). For a player the result is similar, a native PC version.

### Does it run on Linux, macOS or Steam Deck?

Not now. The port is made for Windows and was only tested on Windows 11.

### Does it support Wii Sports Resort?

No. This is only the first Wii Sports.

## Documentation

| Guide | What it covers |
| --- | --- |
| [Real Wii Remote on PC](docs/wii_remote.md) | Pairing, Nunchuk, tests and problems |
| [What works](docs/findings.md) | Every part of the port, with the evidence |
| [Unused content and bugs](docs/fan_findings.md) | Leftovers of the developers, hidden inputs and bugs of the original |
| [Setup guide for AI agents](AGENTS.md) | The same setup, step by step, for an AI assistant |
| [Port notes](docs/port_notes.md) | What was copied, what is left to do |
| [Map of the game code](docs/code_map.md) | Where things are |
| [Map of the port's own code](docs/port_code.md) | What each file of the platform, the window and the tools does |
| [Aurora](docs/aurora.md) | The graphics library, and what it provides |

## Credits

This port was possible thanks to [kiwi515](https://github.com/kiwi515), who leads [the decompilation](https://github.com/doldecomp/ogws), and everybody who worked on it, on its forks, on the projects that served as references, and on [Aurora](https://github.com/encounter/aurora). The program shows them before the game starts. The list is in [assets/credits/credits.txt](assets/credits/credits.txt).

Are you on the list and want to change your entry or be taken out? Open an issue.

## License

The port's own code, tools and guides are [CC0 1.0](LICENSE): the wii-sports-native contributors give up their rights to them, and anyone may use them for anything, without asking and without naming anyone. There is no warranty. Who sends in a change agrees to the same.

Some parts have other terms:

| Part | License |
| --- | --- |
| The code from the decompilation | [CC0 1.0](licenses/wii-sports-decompilation-CC0.txt), given by its authors |
| Headers in `include/revolution/BTE` | [Apache License 2.0](licenses/Apache-2.0.txt) |
| The lines of Aurora in `tools/aurora.patch` | [MIT](licenses/aurora.txt). Our changes in it are CC0 |
| Libraries in the download | Their own, in its folder `licenses` |
| Profile pictures in `assets/credits` | None. They belong to the people they stand for |

CC0 covers only the rights of the people who wrote this code. It gives nobody rights to the game, its design, its name or its trademarks, which belong to Nintendo.

This repository does not contain any game files. You need your own copy of the game. The screenshots show the game, and what they show belongs to Nintendo.

This is an unofficial fan project. It is not affiliated with or endorsed by Nintendo. Wii and Wii Sports are trademarks of Nintendo.
