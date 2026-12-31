# Port notes

Facts and tasks for the native version. Most come from the notes of the decompilation repository.

## Where the source comes from

`src/`, `include/` and `docs/code_map.md` are copies from [wii-sports-decompilation](https://github.com/EliteDro2003/wii-sports-decompilation) at commit `4c655feb` (24 December 2026). The shared headers are changed since then, see `HANDOFF.md`.

| Copied | Left out, because the port replaces it |
| --- | --- |
| The game (`Pack`) | Most of the RVL SDK source (graphics, audio, disc, NAND, controllers, OS). Its headers are here |
| NW4R, EGG, RVLFaceLib, homebuttonMiniLib | The Bluetooth stack (BTE). Its headers are here, because `WPAD.h` and `scapi.h` need them |
| SDK parts without hardware access: `ARC`, `CNT`, `MEM`, `TPL` | The C library (MSL), the compiler runtime and the debugger (MetroTRK) |

Two files that the source includes hold game data, so they are not in the repository: `Pack/RPAudio/rp_Static_sound.brsar.inc` and `Pack/RPSports/RPSportsCommon/strap.szs.inc`. The decompilation build extracts them from the disc. The port reads this data from the program on the player's own disc (`PortDiscGetProgramData` in `src/port/PortDisc.cpp`).

## Tasks

- [ ] Compile the game code with Clang. Remove MWCC pragmas, inline asm and paired-single intrinsics.
- [x] Use [Aurora](https://github.com/encounter/aurora) for GX and disc access. The saves are our own files
- [x] Replace the RVL SDK functions that the game calls: OS, VI, AX audio, WPAD/KPAD. See [port_code.md](port_code.md)
- [x] Endianness: byte-swap assets and files on load (big-endian to little-endian)
- [x] 64-bit: fix assumptions about 4-byte pointers in structs and file formats
- [x] Boot to the title screen, then make Bowling playable with a real Wii Remote. The owner played all five sports with one
- [ ] Play the sports without a real Wii Remote. The mouse works in the menus only
- [ ] Compare the behavior with Dolphin

## Facts from SportsRecomp

[SportsRecomp](https://github.com/Hottuck71/SportsRecomp) is a static recompilation of the same game. It is GPL-3.0: use facts from it, not code, unless this project accepts the GPL.

- The game draws Mii light maps into the frame buffer lines below the 456-line picture, so the buffer must stay 640×528. This port draws them into a buffer of their own.
- A TEV alpha-read bug in Aurora made Mii bodies black. It was the same here, and `tools/aurora.patch` fixes it. EFB copies need stamps written on the CPU thread.
- The 2006 SDK's WPAD never reads a remote's own accelerometer calibration. KPAD status is 0x84 bytes.
- The tennis swing detector (`0x8024BE00`) starts at 1.075 g along the remote. A serve toss is about 2 g out of its face.
