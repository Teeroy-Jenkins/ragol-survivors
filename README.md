# Ragol Survivors

A fan-made Survivor-like inspired by Phantasy Star Online, for the original Xbox and Windows.

Pick one of PSO's 12 classes and a Section ID, then survive 15 minutes on Ragol. Your weapons, techniques and traps fire on
their own while you walk. Level up, open red boxes for rare evolutions, then step into the boss portal.

- Four stages, each with its boss: Forest (Dragon), Cave (De Rol Le), Mine (Vol Opt) and Ruins (Dark Falz)
- Four difficulties, from Normal to Ultimate, and an endless mode after the boss
- Rare evolutions and combination weapons, with a Recipe Book that fills in as you find them
- MAGs with Photon Blasts, materials, character looks and records that carry over between runs

What changed in each version: [patchnotes.txt](patchnotes.txt).

> **Private.** The game's art and music come from Phantasy Star Online, so the releases are not for sharing. Phantasy Star
> Online is a property of SEGA. SEGA is not affiliated with this game.

## Playing

Download the newest version from this repository's **Releases** page.

| | File | How |
|---|---|---|
| Windows | `RagolSurvivors-<version>-PC.zip` | Unzip the whole folder anywhere and run `RagolSurvivors.exe` |
| Xbox | `RagolSurvivors-<version>-Xbox.zip` | Unzip it and start `RagolSurvivors.iso` in xemu, or on a modded Xbox that runs homebrew |

Progress is saved in `Documents\My Games\Ragol Survivors` on Windows and in `E:\UDATA\52530001` on the Xbox.

## Controls

### Controller

Left stick / D-pad move, A confirm, B back (level-up: B skip, Y reroll, X banish, once your MAG's level unlocks them). A or right trigger fires the Photon Blast
(when the gauge is full); X in a run toggles Photon Blast auto cast (a short "Auto cast Photon Blast: ON/OFF" message).
Start pauses (Resume, Options, Quit run: A twice). Weapons fire on their own. On the title, Y (or 40 s idle) starts a demo
run played by the bot, which shows the frame rate; any button ends it. Demo runs never touch the save.

### Keyboard and mouse

WASD or arrow keys move, Space (or Enter) confirms and fires the Photon Blast, Esc pauses in a run and cancels in menus,
C toggles Photon Blast auto cast (and banishes on level-up), F rerolls. Mouse: pointing at a menu item selects it, left click
chooses it (the on-screen key prompts are clickable too), right click cancels a menu but never pauses. The prompts show
the keyboard keys on PC and the pad buttons on Xbox.

## Building

You need Windows, [MSYS2](https://www.msys2.org) in `C:\msys64` with the MinGW64 versions of gcc and SDL2 plus make,
[Node.js](https://nodejs.org), and for the Xbox version [nxdk](https://github.com/XboxDev/nxdk) in `%USERPROFILE%\dev\nxdk`
(or set `RAGOL_DEV` to the folder nxdk is in).

1. **Get the files made from PSO's data.** They are not in the repository, only in the releases:
   - from the PC zip: the `assets` folder, into this folder
   - from `RagolSurvivors-<version>-build-files.zip`: `chime_ephinea.h`, `font_pixel.h` and `ragol.ico`, into `src`
2. **If this folder's path has spaces**, make a junction to it, because nxdk can't handle them:
   `mklink /J %USERPROFILE%\dev\ragol-survivors "<this folder>"`
3. **Build:** double-click `build.bat`, or run `build.sh [xbox|pc|all]` in any bash. It makes `RagolSurvivors.iso` and `ragol_pc.exe`.
   `build_portable.bat` makes the Windows version for playing, in `dist`.

The version on the title screen is the newest one in `patchnotes.txt`. Balance and tuning values are in
[src/config.h](src/config.h) and [src/data.c](src/data.c).

More: [how the game works](docs/DESIGN.md) and [development notes](docs/DEVELOPMENT.md) (what each file does, making the
assets from a PSO disc, tests).

## Third-party parts

- [nxdk](https://github.com/XboxDev/nxdk): `src/pbkit_local.c` and `src/xbox_video.c` are changed copies of its files, with their credits and MIT licence kept
- [SDL](https://www.libsdl.org) (zlib licence) and GNU libiconv (LGPL), as DLLs in the Windows version
- [unscii](http://pelulamu.net/unscii/) font, public domain
