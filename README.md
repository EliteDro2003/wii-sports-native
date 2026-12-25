# Wii Sports Native

A planned native Windows version of **Wii Sports** (US Revision 1).
It builds on the matching decompilation in [wii-sports-decompilation](https://github.com/EliteDro2003/wii-sports-decompilation), which started from [doldecomp/ogws](https://github.com/doldecomp/ogws).

**Status: just started.** The source is copied from the decompilation. The code compiles with Visual Studio, except two files that need data from the disc. It does not link or run as a whole yet. A test program draws shapes and text with the game's own code.

- [Port notes](docs/port_notes.md): what was copied, what is left to do
- [Map of the game code](docs/code_map.md): where things are

The copied code is [CC0](licenses/wii-sports-decompilation-CC0.txt), except the headers in `include/revolution/BTE`, which are under the [Apache License 2.0](include/revolution/BTE/MODULE_LICENSE_APACHE2).

This repository does not contain any game files. You need your own copy of the game.

This is an unofficial fan project. It is not affiliated with or endorsed by Nintendo. Wii and Wii Sports are trademarks of Nintendo.
