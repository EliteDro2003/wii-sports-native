# Real Wii Remote

The game can use real Wii Remotes over Bluetooth. **No real remote has been tried yet.** Everything below was tested with a program that acts like one. This page has the steps for the first real test.

## What you need

- A Wii Remote. The older model and the later one ("-TR" on the label) should both work.
- A Bluetooth adapter in the PC, or a DolphinBar in mode 4.
- A sensor bar for pointing. It only has lamps, so any bar with its own power works, and so do two candles about 20 cm apart. Without one, the mouse points, and the remote does the rest.

## 1. Connect it to Windows

If Windows already lists "Nintendo RVL-CNT-01", press a button on the remote. If its lamps go out after a while, remove the entry and pair it again:

1. Press Win+R and start `control printers`. In that window choose "Add a device".
2. Hold 1 and 2 on the remote together, or press the red button in the battery case.
3. Choose "Nintendo RVL-CNT-01". If Windows asks for a code, leave it empty and go on.

The Settings app of Windows 11 may insist on a code. People report that the window of the old Control Panel does not.

With a DolphinBar, choose mode 4 and press its button and the red button of the remote. Windows needs no pairing then.

## 2. Test the remote without the game

Run this, then press a button on the remote. The test runs for a minute.

```
build\64-Release\wii-sports.exe --test-remote
```

| Do this | It should print |
| --- | --- |
| Lay it on a table with the buttons up | y near -1.00, x and z near 0 |
| Press each button | The name of the button. B also rumbles |
| Point at the screen | 2 dots and a pointer. The middle is 0 0, left and up are negative |
| Look at the number of reports | About 25 for each line. Fewer means a bad connection |

The first lamp of the remote should be on.

## 3. Play Bowling

Start the game as usual, with a window. The remote takes the place of mouse and keyboard as long as it is connected.

| Option | Use |
| --- | --- |
| `--bar-below` | The sensor bar is below the screen |
| `--no-remote` | Ignore real remotes |

Things to look at: the pointer in the menus, the swing and the release of B, spin, rumble on the buttons, and what happens when the battery is taken out.

## How it works

`src/port_aurora/PortRemote.cpp` is part of `aurora.dll`, because it needs C++ threads and SDL. Aurora itself only makes a Wii Remote out of a mouse, a keyboard or a gamepad.

- One thread looks for remotes every two seconds. Each remote has a thread that reads its reports.
- A remote counts as connected after it answers. A DolphinBar shows four remotes even if there are none.
- The remote sends buttons, acceleration and four dots of its camera, about 100 times per second. The Wii takes 200 samples per second. So the game gets values that are 15 ms late, and those between two reports are filled in.
- The acceleration uses the calibration in the memory of the remote. The original game never reads it and uses fixed numbers. They are used here if the remote has none.
- The pointer is computed the way KPAD does it, with roll, with one visible end of the bar, and with gravity as a check. Aurora's own way mixes up left and right and ignores roll.
- `WPADControlMotor` goes to the real remote first, and else to Aurora.
- The search is off with `--hidden`, `--play` and `--speed`.

The facts about the reports come from the decompiled WPAD and KPAD and from public documentation. No code of an emulator was used.

**Not supported:** Nunchuk, the speaker of the remote (the TV plays its sounds), the battery level in the HOME menu, and Mii data on the remote.
