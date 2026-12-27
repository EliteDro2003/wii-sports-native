# Wii Sports Native

A native Windows version of **Wii Sports** (US Revision 1), in progress.
It builds on the matching decompilation in [wii-sports-decompilation](https://github.com/EliteDro2003/wii-sports-decompilation), which started from [doldecomp/ogws](https://github.com/doldecomp/ogws).

**Status: playable in parts.** The game starts from your disc image, with its menus, music, sounds and save data. All five sports run in all their modes, and so does the fitness test. A real Wii Remote works, and so does its Nunchuk, which Boxing needs. A person has played all five sports with them.

## Progress

_As of 2026-12-26._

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
| Sound | Music, effects, reverb | The speaker of the remote. The TV plays its sounds |
| Controls | Mouse and keyboard, buttons and motion of a real Wii Remote, a real Nunchuk | Pointer with a sensor bar, rumble, several real remotes |

What these numbers do not say:

- Nothing was compared with a Wii, neither the picture nor the sound.
- Most of it was seen in pictures of scripted tests. With a real Wii Remote, a person has played all five sports and the first training game of each. The other training games, the fitness test and games of several players ran only in scripted tests.
- "Works" means that it ran to its end without a stop and without a visible fault. Rare cases can still fail.

The code itself is further than that:

| Code | Progress | | |
| --- | --- | --- | --- |
| Compiles, as 32-bit and 64-bit | `█████████████████████████` | **100%** | 866 of 866 files |
| Links, as 64-bit | `█████████████████████████` | **100%** | nothing is missing |

## Try it

You need Visual Studio with C++, Python and a disc image of revision 1 (`RSPE01`):

1. `python tools/aurora_build.py` downloads and builds [Aurora](https://github.com/encounter/aurora), the graphics library. This is needed once.
2. `python tools/link_check.py --aurora` builds `build/64-Release/wii-sports.exe`.
3. `build/64-Release/wii-sports.exe <path of the disc image>`

The mouse is the pointer. Its left button or Space is A, its right button is B. The keys 1 and 2, the arrows, Enter (plus), Tab (minus) and Backspace (Home) are the other buttons. The save data is in the folder `save` next to the program.

`build/64-Release/wii-sports-config.exe` has the settings: window or full screen, which screen, aspect ratio, resolution and anti-aliasing. "Launch" starts the game, and the first time it asks for your disc image. It does not ask if the image is next to the program: an `.iso` with any name is renamed to `game.iso`. The game opens this program by itself at its first start. It also adds your own Miis, from files or from a connected Wii Remote, and can open a terminal with the messages of the game. They are in the folder `miis` next to the program.

"Launch" also opens a window that pairs up to four real Wii Remotes. Without the settings program, add `--remotes` for it, see [Real Wii Remote](docs/wii_remote.md).

## More

- [What works, with the evidence](docs/findings.md)
- [Things that fans may enjoy](docs/fan_findings.md): leftovers, hidden inputs, bugs of the original
- [Port notes](docs/port_notes.md): what was copied, what is left to do
- [Map of the game code](docs/code_map.md): where things are

## License

The copied code is [CC0](licenses/wii-sports-decompilation-CC0.txt), except the headers in `include/revolution/BTE`, which are under the [Apache License 2.0](include/revolution/BTE/MODULE_LICENSE_APACHE2).

This repository does not contain any game files. You need your own copy of the game.

This is an unofficial fan project. It is not affiliated with or endorsed by Nintendo. Wii and Wii Sports are trademarks of Nintendo.
