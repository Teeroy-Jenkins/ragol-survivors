# Ragol Survivors

A fan-made Survivor-like inspired by Phantasy Star Online, built for the original Xbox and Windows.

Pick one of PSO's 12 classes and a Section ID, then survive 15 minutes on Ragol. Your weapons, techniques and traps fire on
their own while you walk. Level up, open red boxes for rare evolutions, then when all is said and done, step into the boss portal and experience doom.

- Four stages, each with its boss: Forest (Dragon), Cave (De Rol Le), Mine (Vol Opt) and Ruins (Dark Falz)
- Four difficulties, from Normal to Ultimate, and an endless mode after the boss
- Rare evolutions and combination weapons, with a Recipe Book that fills in as you find them
- MAGs with Photon Blasts, materials, character looks and records that carry over between runs

Patch notes exist: [patchnotes.txt](patchnotes.txt)

> DISCLAIMER: AI tools were used in making this game. Some of the game's art and music come from or is derived from Phantasy Star Online.
> Phantasy Star Online is a property of SEGA. SEGA is not affiliated with this game.

## Installing

Download the newest version from this repository's **Releases** page.

| | File | How |
|---|---|---|
| Windows | `RagolSurvivors-<version>-PC.zip` | Unzip the whole folder anywhere and run `RagolSurvivors.exe` |
| Xbox, hard drive | `RagolSurvivors-<version>-XboxHDD.zip` | Unzip it and copy the folder `Ragol Survivors` to your games folder (for example `E:\Games` or `F:\Games`) on a modded Xbox. Your dashboard lists it like any other game |
| xemu, or a disc image | `RagolSurvivors-<version>-Xbox.zip` | Unzip it and start `RagolSurvivors.iso` in xemu, or on a modded Xbox that starts disc images |

Progress is saved in `Documents\My Games\Ragol Survivors` on Windows and in `E:\UDATA\52530001` on the Xbox.

## Controls

### Controller

- Left stick/D-pad:    move
- A button:            confirm / fire the Photon Blast when the gauge is full
- B button:            back
- X button:            toggle Photon Blast auto cast
- Start button:        pause (in a run) / back (in menus)

### Keyboard and mouse

- WASD / arrow keys:   move
- Space (or Enter):    confirm / fire the Photon Blast when the gauge is full
- Esc:                 pause (in a run) / back (in menus)
- C:                   toggle Photon Blast auto cast (in a run) / banish an offer (level-up)
- F:                   reroll the offers (level-up)
- Mouse:               point to select, left click to choose, right click = back
- Alt+Enter:           fullscreen on / off (also in Options > System)

## Build it yourself, on purpose even

You need Windows, [MSYS2](https://www.msys2.org) in `C:\msys64` with the MinGW64 versions of gcc and SDL2 plus make,
[Node.js](https://nodejs.org), and for the Xbox version [nxdk](https://github.com/XboxDev/nxdk) in `%USERPROFILE%\dev\nxdk`
(or set `RAGOL_DEV` to the folder nxdk is in).

1. **You will need to prep the files made from PSO's data.** They are not in the repository, only in the releases:
   - from the PC zip: move the `assets` folder, into this folder
   - from `RagolSurvivors-<version>-build-files.zip`: move `chime_ephinea.h`, `font_pixel.h`, `ragol.ico` and `titleimage.xbx`, into `src`
2. **If this folder's path has spaces**, make a junction to it, because nxdk can't handle them:
   `mklink /J %USERPROFILE%\dev\ragol-survivors "<this folder>"`
3. **Build:** double-click `build.bat`, or run `build.sh [xbox|pc|all]` It makes `RagolSurvivors.iso` and `ragol_pc.exe`.
   `build_portable.bat` makes the Windows version for playing, in `dist`.

The version on the title screen is the newest one in `patchnotes.txt`. Balance and tuning values are in
[src/config.h](src/config.h) and [src/data.c](src/data.c).

More: [how the game works](docs/DESIGN.md) and [development notes](docs/DEVELOPMENT.md) (what each file does, making the
assets from a PSO disc, tests).

## Third-party parts

- Phantasy Star Online is a property of SEGA. This is a fan-made project unaffiliated with SEGA.
- [nxdk](https://github.com/XboxDev/nxdk): `src/pbkit_local.c` and `src/xbox_video.c` are changed copies of its files, with their credits and MIT licence kept
- [SDL](https://www.libsdl.org) (zlib licence) and GNU libiconv (LGPL), as DLLs in the Windows version
- [unscii](http://pelulamu.net/unscii/) font, public domain
