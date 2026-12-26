# Wii Sports Native

A planned native Windows version of **Wii Sports** (US Revision 1).
It builds on the matching decompilation in [wii-sports-decompilation](https://github.com/EliteDro2003/wii-sports-decompilation), which started from [doldecomp/ogws](https://github.com/doldecomp/ogws).

**Status: early.** The game starts from your disc image, shows the title and the menus, and creates its save file. A test has played whole games of Bowling with one and with four players, and its three training games, a whole game of Baseball, and Tennis with its three training games. It plays the music and the sounds. A real Wii Remote works. Nobody has compared the sound with a Wii.

To try it, you need Visual Studio with C++, Python and a disc image of revision 1 (`RSPE01`):

1. `python tools/aurora_build.py` downloads and builds [Aurora](https://github.com/encounter/aurora), the graphics library. This is needed once.
2. `python tools/link_check.py --aurora` builds `build/64-Release/wii-sports.exe`.
3. `build/64-Release/wii-sports.exe <path of the disc image>`

The mouse is the pointer. Its left button or Space is A, its right button is B. The keys 1 and 2, the arrows, Enter (plus), Tab (minus) and Backspace (Home) are the other buttons. The save data is in the folder `save` next to the program.

For a real Wii Remote, add `--remotes`. It opens a window that pairs up to four, see [Real Wii Remote](docs/wii_remote.md).

- [Port notes](docs/port_notes.md): what was copied, what is left to do
- [Map of the game code](docs/code_map.md): where things are

The copied code is [CC0](licenses/wii-sports-decompilation-CC0.txt), except the headers in `include/revolution/BTE`, which are under the [Apache License 2.0](include/revolution/BTE/MODULE_LICENSE_APACHE2).

This repository does not contain any game files. You need your own copy of the game.

This is an unofficial fan project. It is not affiliated with or endorsed by Nintendo. Wii and Wii Sports are trademarks of Nintendo.
