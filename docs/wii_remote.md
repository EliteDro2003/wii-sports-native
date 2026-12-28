# How to use a real Wii Remote on PC

The Wii Sports PC port can use real Wii Remotes and Nunchuks over Bluetooth, on Windows. The owner played all five sports with them on 2026-12-26. Rumble works too, confirmed on 2026-12-27. There is no separate result for the pointer.

## What you need

- A Wii Remote. The older model and the later one ("-TR" on the label) should both work.
- A Bluetooth adapter in the PC, or a DolphinBar in mode 4.
- A sensor bar for pointing. It only has lamps, so any bar with its own power works, and so do two candles about 20 cm apart. Without one, the mouse points, and the remote does the rest.

## 1. Connect it to Windows

### With the config program

Open `wii-sports-config.exe` and hold 1 and 2 on the remote, until it says "Wii Remote connected". "Copy from Wii Remote" only works then. "Launch" starts the game, which goes on with the same remote. "Close" turns the remote off.

### With the window

```
build\64-Release\wii-sports.exe --remotes <disc image>
```

The window "Controller pairing" shows both ways to pair, the state of the pairing, and the four players. Hold 1 and 2 until it says that the player is connected, or press the red button. Up to four remotes can join, one after the other. Each one rumbles when it connects. "Start game" leads to the credits for 5 seconds, then to the notices, and then to the game: click it, press Enter, or point at it and press A. The notices wait for A on any connected remote, a click or Space. The search for new remotes ends there, so connect all of them first. Esc closes the program, also on the later pages.

The window opens on the screen, at the size and in the kind of window that `wii-sports-config.exe` has for the game. The pictures and the letters come from the disc image. The back of the remote with the battery case is drawn by the program.

**Sounds:** the window plays sounds of the game from the disc image. WAV files in a folder `sounds` next to the program take their place. If the first file is missing, it tries the next, and then the disc. None come with the port. Never put sounds of a game in git.

| When | File | Sound of the disc (`RP_COMMON_SE_...`) |
| --- | --- | --- |
| The window opens, and the notices appear | `Menu.wav`, `remotes.wav`, `strap_push_ab.wav` | `WIN_OPEN_01` |
| No remote is there, every 4 seconds | `Waiting.wav` | None |
| A click, or a button of a connected remote | `Select.wav` | None |
| It found a remote | `Found.wav`, `calibration_check_in.wav` | `MESS_OK_01_TVSP` |
| It pairs, every 1.25 seconds, at half the volume after 5 seconds | `Choose 4.wav`, `calibration_checking_loop.wav` | `CON_Change_01` |
| The first try failed, and it tries again | `Again.wav` | `KEY_BACK_01` |
| A remote connects | `Approved.wav`, `calibration_ok.wav` | `MESS_OK_02_TVSP` |
| The fourth remote connects | `All connected.wav`, `calibration_all_ok.wav`, `Approved.wav`, `calibration_ok.wav` | `MESS_OK_02_TVSP` |
| A remote is gone | `Back.wav` | `KEY_BACK_01` |
| "Start game", and A on the notices | `Load.wav`, `calibration_all_ok.wav` | `KEY_A_02` |

The file `sounds.ini` in that folder can set the two times for the repeats, in milliseconds: `Pairing` and `Waiting` under `[Repeat]`.

**If a remote does not connect,** turn on the terminal in `wii-sports-config.exe`. Lines with `[pairing ... s]` show each search, what it found, which code was tried, and the errors of Windows.

**Chosen by the owner on 2026-12-27:** the sounds of the disc in the table, the 1.25 seconds, and none for waiting and for a click. They replace WAV files that were lost with an old `build` folder. **Deferred:** some parts of the look of the window are still off. Which ones is not written down yet.

### Without the window

Run this, and hold 1 and 2 on the remote until it says "Paired":

```
build\64-Release\wii-sports.exe --pair-remote
```

Then it runs the test of step 2. With the path of the disc image behind it, the game starts instead.

- **1 and 2:** the remote forgets the PC when it turns off. Use `--pair-remote` again next time.
- **The red button in the battery case**, in place of 1 and 2: the remote remembers the PC, and any button connects it later. It forgets the Wii that it was paired with.

`--pair-remote` removes Wii Remotes from Windows that were paired without a code. Such an entry looks fine in Windows, but the remote only flashes and never connects. That was the case in the first test on 2026-12-26. Windows cannot send the right code itself: it is a Bluetooth address, as six bytes that nobody can type. The window does the same. The code is in `src/port_aurora/PortPair.cpp`, and the window in `PortRemoteWindow.cpp`. Holding 1 and 2 has worked with a real remote. The red button was not tried.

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
| Plug in a Nunchuk, and hold it level with the stick up | A second line, "Nunchuk", with y near -1.00, x and z near 0, and stick 0 0 |
| Press C and Z, move the stick | The names C and Z. Left and down are negative |
| Look at the number of reports | About 25 for each line. Fewer means a bad connection |

The first lamp of the remote should be on.

## 3. Play Bowling

The remotes turn off when you close the game, the pairing window or the terminal, or press Ctrl+C. After 1 and 2, pair again next time. After the red button, any button connects the remote. A crash and the Task Manager leave them on: hold the power button of the remote. `--test-remote` leaves them on too, so that the game can follow.

Start the game as usual, with a window. The remote takes the place of mouse and keyboard as long as it is connected. Only the left mouse button still works: a click is A of the first player at the place of the mouse, also with a sensor bar. The remote points again one second later.

| Option | Use |
| --- | --- |
| `--bar-below` | The sensor bar is below the screen |
| `--no-remote` | Ignore real remotes |

**Boxing needs a Nunchuk for each player.** The game asks for it before Boxing, and wants it unplugged before the other sports. The owner has played Boxing with a real one.

Things to look at: the pointer in the menus, the swing and the release of B, spin, rumble on the buttons, and what happens when the battery is taken out.

## How it works

`src/port_aurora/PortRemote.cpp` is part of `aurora.dll`, because it needs C++ threads and SDL. Aurora itself only makes a Wii Remote out of a mouse, a keyboard or a gamepad.

- One thread looks for remotes every two seconds. Each remote has a thread that reads its reports.
- A remote counts as connected after it answers. A DolphinBar shows four remotes even if there are none.
- The remote sends buttons, acceleration and four dots of its camera, about 100 times per second. The Wii takes 200 samples per second. So the game gets values that are 15 ms late, and those between two reports are filled in.
- The acceleration uses the calibration in the memory of the remote. The original game never reads it and uses fixed numbers. They are used here if the remote has none.
- The pointer is computed the way KPAD does it, with roll, with one visible end of the bar, and with gravity as a check. Aurora's own way mixes up left and right and ignores roll.
- A Nunchuk can go in and out at any time. The remote says so by itself and then stops its reports. The program lets the Nunchuk send without its code, reads its calibration, and asks for report 0x37. That one has less room for the dots of the camera, so the camera gets another mode too. Where the stick is at first counts as its middle, as on the Wii.
- `WPADControlMotor` goes to the real remote first, and else to Aurora.
- The Miis on the remote are in its memory at 0x0FCA, in two copies. The game asks for them on the tab "Wii Remote" of the choice of Miis, and a thread reads them. `--wait-remotes FILE PROGRAM` writes them into a file, and the config program uses that. `--remote-miis FILE` takes such a file as the memory of a remote, for tests. The program only reads this memory, it never writes to it.
- The search is off with `--hidden`, `--play` and `--speed`.

The facts about the reports come from the decompiled WPAD and KPAD and from public documentation. No code of an emulator was used.

**The speaker** plays the sounds of the remote. The volume is in the HOME menu under "Wii Remote Settings". Without a real remote the TV plays them. It sounds duller than on a Wii, because Bluetooth on Windows carries less data to the remote. To test it, with the game closed:

```powershell
build\64-Release\wii-sports.exe --pair-remote --test-speaker
```

A remote that is connected already flashes until a program uses it. `--pair-remote` notices that after 10 seconds and goes on.

**Not supported:** the Classic Controller and the battery level in the HOME menu.
