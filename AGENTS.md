# Setup guide for AI agents

You are helping a person build and play this Wii Sports PC port on their Windows PC. Follow the steps in order. Check each result before you go on.

If you are here to change the code, read [HANDOFF.md](HANDOFF.md) instead.

## Rules

- **Never look for, download or offer a copy of the game.** The person needs a disc image of their own copy. If they have none, stop and say so.
- **Never commit or upload game files.** That covers the disc image and pictures, sounds or Miis from it. The six screenshots in `docs/images` are the only exception.
- **Do not change or delete the person's disc image.** Give its path to the program. If the image lies next to `wii-sports.exe`, the program renames it to `game.iso`.
- **Ask before you install anything.** Name the program and its size first.
- **Do not get finished programs or DLLs from other sites.** The scripts here download what they need.
- Do not change the source to get past an error. Find the cause first, see [Problems](#problems).
- Tell the person before you open a window or pair a remote.

## 1. Check the PC

| Needed | How to check |
| --- | --- |
| Windows, 64-bit | Only Windows 11 was tested |
| Git | `git --version` |
| Python 3.8 or newer | `python --version`. Only 3.12 was tested. No packages are needed |
| Visual Studio with "Desktop development with C++" | See below. Only Visual Studio 2026 Community was tested |
| About 2 GB of free space, and internet | The build downloads libraries |
| Disc image of Wii Sports, US Revision 1 | Ask the person for its path |

Visual Studio:

```powershell
& "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
```

It has to print a folder. The scripts use the CMake and Ninja that come with Visual Studio, so keep "C++ CMake tools for Windows" selected in the installer. The "Build Tools" alone are not found by the scripts.

You do not need a developer prompt. The scripts set it up.

## 2. Check the disc image

It must be US Revision 1. For an `.iso`, the first 8 bytes tell:

```powershell
$f = [IO.File]::OpenRead("C:\path\to\game.iso"); $b = New-Object byte[] 8; $null = $f.Read($b, 0, 8); $f.Close(); [Text.Encoding]::ASCII.GetString($b, 0, 6) + " revision " + $b[7]
```

The right answer is `RSPE01 revision 1`. Any other disc does not work. The program also takes `.rvz`, `.wbfs`, `.wia`, `.ciso` and `.gcz`, but this check does not work for them. The program checks those itself.

## 3. Build

Run these in the main folder of the repository, one after the other:

```powershell
python tools/aurora_build.py
```

```powershell
python tools/link_check.py --aurora
```

Each one can take several minutes. Do not stop them early, and give your tool a long time limit. The first one is needed once, and again after a change of `tools/aurora.patch` or `src/port_aurora`.

It worked if the last line of the second one is `It links. Nothing is missing`, and both programs are there:

```powershell
Get-Item build\64-Release\wii-sports.exe, build\64-Release\wii-sports-config.exe
```

## 4. Test it without a window

This runs the game hidden for 20 seconds and saves pictures of it. Put in the path of the disc image:

```powershell
$p = Start-Process build\64-Release\wii-sports.exe -ArgumentList '"C:\path\to\game.iso"', '--hidden', '--pictures', '4' -PassThru -WindowStyle Hidden; Start-Sleep 20; $p.HasExited; if (-not $p.HasExited) { Stop-Process -Id $p.Id }; Get-ChildItem picture-*.bmp
```

It worked if it prints `False` and lists pictures. Look at one: it shows the safety screen with the wrist strap, or the title. The game does not end by itself, so the command stops it. Delete the pictures afterward and do not share them, they show the game.

## 5. Hand over to the person

Tell them:

- `build\64-Release\wii-sports-config.exe` has the settings. "Launch" asks for the disc image the first time, pairs Wii Remotes, shows the credits for 5 seconds, then the notices, and starts the game after A, Space or a click.
- To pair, hold 1 and 2 on the remote. [docs/wii_remote.md](docs/wii_remote.md) has the details.
- The menus work with the mouse. Left button or Space is A, right button is B. The sports need the motion of a real Wii Remote, and Boxing also needs a Nunchuk.
- The save data is in `build\64-Release\save`. Keep that folder when you clean up.

## Problems

| What you see | What to do |
| --- | --- |
| `vswhere.exe` is not found, or `vcvarsall.bat` fails | Visual Studio or its C++ part is missing, see step 1 |
| `cmake` or `ninja` is not found | Add "C++ CMake tools for Windows" in the Visual Studio installer |
| `Aurora is not there, run tools/aurora_build.py first` | Run the first command of step 3 |
| Aurora's `configure failed` | Read `build/aurora-64/configure.log`. Often a download did not work. Run the command again |
| `cannot open file 'wii-sports.exe'` | The game is still running. Ask the person to close it |
| "This is another disc" | The image is not US Revision 1 |
| The game hangs in a hidden test | It may show an error in a window. Ask the person to look |
| The picture is wrong, or things are missing | Close the game and rename the folder `build\64-Release\cache`. The game makes a new one |
| The remote only flashes | Turn on the terminal in the settings and read the lines with `[pairing`. See [docs/wii_remote.md](docs/wii_remote.md) |
| Paths that are too long | Clone into a short folder such as `C:\dev` |

If it still fails, give the person the exact error, the log file it names and what you tried. Do not say that it works before step 4 has passed.
