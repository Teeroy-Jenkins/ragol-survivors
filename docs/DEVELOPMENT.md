# Ragol Survivors: development notes

What every file does, how the assets are made, and how to test. How the game plays is in [DESIGN.md](DESIGN.md); the other
documents here are the design notes that comments in the source refer to.

## Layout

| Path | What |
|---|---|
| `src/common.h` | shared types, enums, platform + gfx API |
| `src/data.c` | all tables: classes, items, units, Section IDs, enemies, waves, events, difficulty |
| `src/game.c` | the run: simulation, weapons, enemies, pickups, particles (glow / spark / smoke / shard / ember), HUD (PSO-style status window with HP + PB top left, meseta/kills top right, action palette bottom right; edge arrows for red boxes / the boss when off screen or under a panel; drop boxes outlined white), per-weapon damage tally for the results screen, overlays, autoplay bot (context steering: 16 headings scored open ground + pickups - nearby enemies/shots, turn-rate limited) |
| `src/menus.c` | title, Pioneer 2 hub, class / Section ID / area select, results (with a damage-dealt report per weapon), shop, records |
| `src/gfx.c` | all drawing: on the graphics card through `src/rgpu.c` (Xbox: `src/xgpu.c`) by default, with a software renderer as the fallback: paletted RLE sprites (normal / flash / frozen palettes, mirrored left side; palette indices from the start stored in entry 0 red are additive photon pixels, drawn with a saturating add), ground tile, text, primitives, additive glow / beam / ring / swing effects, and the PSO window kit (chamfered gradient panels, title tabs, cursor, selection frame, gauges, button glyphs, `A:Choose|B:Back` prompts) |
| `src/main.c` | platform layer (Xbox: nxdk; PC: SDL2 test build). Xbox video: 720x480 (CFG_XBOX_VIDEO_W), the 854x480 frame squeezed anamorphic into a second framebuffer and page-flipped on vblank (no tearing, 60 fps cap). PC: SDL renderer with vsync; the frame takes the window's shape (`view_fit`: 854x480 at 16:9, up to 1152x480 at 21:9 and 854x570 at 3:2; [ASPECT_DRAFT.md](ASPECT_DRAFT.md)), the window's size is kept in `window.txt` beside the save |
| `src/config.h` | build-time tuning knobs |
| `src/recipes.c` | rare evolutions and combo rares, the Recipe Book |
| `src/rgpu.c`, `src/xgpu.c` | graphics card drawing: the shared batches + the PC side, and the Xbox side (NV2A) |
| `src/pssp.c` | Xbox: the link to PSSP's quest "Survivors of Ragol" (reward tokens, the way back to PSO) |
| `src/pcpaths.c` | PC: where the save and the window's size are kept |
| `src/audio.c` | sound: PSO music streamed from the disc's ADX files + synthesized effects, mixed at 48 kHz. Xbox output first tries the MCPX APU: one VP voice (voice 64, 16-bit stereo, CFG_FMT samples-per-block 1 = 4-byte frames (0 made the APU read 2 bytes a frame: half-speed music with a click every 16384 frames); a 16M-frame linear buffer whose SGE table maps every page onto an 8192-frame ring, so the voice never hits its loop point; a thread mixes ahead of its play position and jumps ahead if overtaken). That path goes through xemu's Volume slider and the console's own mixing, so there level 10 plays the music at PSO's own loudness (each step down = -3 dB; output limiter). If the voice does not play (its position does not move within 60 ms), it falls back to its own AC97 driver (a thread keeps 6 x 512-frame DMA buffers queued; it only ever writes LVI, since re-setting the run bit or resetting the bus master makes the AC97 replay stale buffers and xemu abort; xemu's Volume slider does not reach this path). The hub Sound screen shows which one is in use. Music / effects volume 0-10 (default 10; saves from before the rescale are reset to 10 once via SaveData.vol_ver) from the pause menu or the hub Sound screen, saved |
| `tools/sprites.js` | renders the PSO models to `assets/sprites.dat`: body + head + hair + hat (`cap00`, missing before = flat Force heads); every class holds its own starting weapon (ItemModel.afs XJ model on hand joint 0x30, some scaled up to read at sprite size, photon parts translucent + glowing (baked into additive palette entries, plus a soft halo); twin weapons (daggers, mechguns) also on the off hand, joint 0x23, mirrored across X (OFF_MIRROR; the old Z mirror flipped the off-hand weapon front to back); XJ material type 3 = texture id) and uses that weapon's walk/run motion and stand pose (PSO's action provider tables, slots 15/0/8); `plbig_*` = 1.45x renders for class select; `br_<look>_<class>_*` = barrier overlays (the equipped barrier's model on the left forearm, only its pixels in front of the body; all 8 directions, since the mirrored body for 5-7 would put the shield on the right arm, so 5-7 are real renders drawn unflipped, run pose half a cycle on; `tools/barsheet.js` previews them, `SHIELD_SCAN=0-36` renders every PSO shield model); `box_tool_*` / `box_rare_*` = PSO's green tool box and red rare box drop models (item.bml ixm_box03 / ixm_box05) + meseta crystal (ixm_box04), 16 turning frames (monomates and other tools use the green tool box; the telepipe is drawn in code, `draw_telepipe`); material type 2 = blend, only dst 1 (additive) is translucent; `fbox_n_*` = the Forest field crate (fs_obj_hako01) for breakable boxes, 45 px tall; `prop_*` = Forest scenery obstacles (`PROP_DEFS`: tank, monument, container, Forest 2 mossy pillars, boulders; writes `tools/props.json` + `src/props.h` with their collision ellipses); `warp_base` / `warp_top` = PSO's Forest boss warp slab and floating frame. `--preview` also writes `sprites_preview.png/.txt` |
| `tools/sheet.js` | contact sheet of sprites by name prefix (a trailing `$` = exact name, `COLS` env = columns), for checking art |
| `tools/testiso.sh` | dev: builds the Xbox target into whichever of `test_a.iso` / `test_b.iso` xemu has not locked |
| `tools/redboxtest.js` | dev: red boxes per run and stage against `CFG_REDBOX_EARLY` / `_LATE` (two bots that chase runners); run after changing runners, spawns or those values. Needs an exe built with `-DRS_BENCH` |
| `tools/looktest.js` | dev: two runs in one session with different classes, every held weapon and facing: the graphics card's picture of the character against the CPU's (`RS_CLASSES`, `RS_EQCYCLE`, `RS_GPUCMP`); run after touching equip packs or the sprite atlas |
| `tools/viewtest.sh` | dev: PC screen shapes (window -> frame sizes, clicks, the view changing size during play, portal placement); run after touching anything that draws or uses SCREEN_W / SCREEN_H |
| `tools/ragol.c` | makes `assets/ragol.dat`, the map of the turning planet behind the title and the main menu |
| `tools/titleimage.js`, `tools/xbetitle.js` | the picture dashboards show (made from a title screenshot), and the step after every Xbox build that puts it, the full title and our title ID into `default.xbe`, as in retail games |
| `tools/looprec.c` | dev: `looprec SECS out.wav` records what Windows is playing (WASAPI loopback) and prints levels, to check xemu audio |
| `tools/forestmap.js` | bakes the Forest field `assets/forest_map.dat`: one 2560 px tile the game repeats, 8-bit + palette, a winding loop path with four connectors that join the neighbouring tiles, scenery props (from `tools/props.json`) placed off the paths with baked shadows, and a path-distance grid (crates, portal, start spot); `--preview` writes `shots/forest_map_preview.png`. Run after `tools/sprites.js` when the props change |
| `tools/ground.js` | old seamless 1024x1024 floor tile `assets/ground_forest.bmp` (fallback when `forest_map.dat` is missing) |
| `tools/mapscan.js`, `mapone.js`, `mapclusters.js`, `mapobj.js` | research: contact sheets of a PSO map's `n.rel` meshes (pick props by section:index); `mapobj.js` reads XJ trees with file-offset pointers |
| `tools/bmp2png.js` | converts test screenshots |
| `tools/balance.sh` | autoplays all 12 classes headless and prints how each run ended (balance check) |
| `tools/winrate.sh` | bot clear rate per class over N seeds (`tools/winrate.sh 16 101 22` = 16 runs per class, 22 jobs; log in winrate.log) |
| `tools/itemdmg.sh` | average damage per item over bot runs (`RS_LOADOUT=1`), to spot overpowered / weak weapons (`tools/itemdmg.sh 4 501 22`; log in itemdmg.log) |
| `tools/evotest.sh` | every combo rare and armor / barrier evolution in its own short bot run (`RS_GIVE` parts at Lv8 + `RS_REDBOXES`), prints each loadout with damage per item (`tools/evotest.sh 120`) |
| `tools/crop.js` | crop + upscale a test screenshot BMP to PNG (`node tools/crop.js shots/shot_004.bmp out.png x y w h 2`) |
| `tools/icons.js` | cuts the action-palette icons from the disc (technique / trap hexes, tekker pictures, unit pictograms) into `assets/icons.dat`; `--preview` writes `assets/icons_preview.png` |

## Building

**Tuning:** every single-number knob (difficulty tables, the damage of every boss attack, run length, drop rates, meseta, player speed / run animation, enemy growth, endless, MAG EXP, video and frame pacing) is in [src/config.h](../src/config.h); the per-item / per-enemy / per-class tables are in src/data.c. Edit, then rebuild.

Setting up a PC to build: see [README.md](../README.md#building).

`build.sh xbox` makes `bin/default.xbe` + `RagolSurvivors.iso` (assets go to `D:\assets\`).
`build.sh pc` makes `ragol_pc.exe`. `all` builds both.

The version on the title screen is the newest one in `patchnotes.txt` too: both scripts run `tools/version.sh`, which writes `src/version.h`.

`tools/portable.sh` makes a portable Windows copy: `dist/RagolSurvivors-<version>/`, the version being the newest one in `patchnotes.txt` (`RagolSurvivors.exe` without a console window,
SDL2.dll + SDL3.dll + every mingw64 DLL they import, found recursively (SDL3 needs libiconv-2.dll), the game assets, `README.txt` from
`tools/portable_readme.txt`) and `dist/RagolSurvivors-<version>.zip`. The PC builds read `assets/` next to the exe, wherever they are started from, and keep `save.dat` (progress + options) in `Documents\My Games\Ragol Survivors` (a `save.dat` left next to the exe by older builds is copied there once; `--save path` overrides). Button prompts on PC follow the last device used (pad = Xbox buttons, keyboard/mouse click = key names).

To regenerate the sprite atlas (needs the extracted PSO disc in `../../dvd`, and `_npc_previews/tools/render.js` + `_modtools/lib.js` from the PSSP workspace
this folder normally sits in), use the parallel, incremental bake
`tools/bake.js`: it runs `tools/sprites.js` once per job (`mag`, `ws_`, `pl_A`..`pl_L`, `br_` barrier overlays, `box`,
`fbox`, `prop`, `warp`, `secid`, one per enemy `en_<name>`, equip packs `eq_A`..`eq_L`; `--list` prints them) on all
cores, keeps each job's result in `bake_cache/`, and merges them into `assets/sprites.dat` + `eq_<L>.dat`. Only the
jobs you name are re-rendered (prefixes work: `pl_` = all classes). Full bake ~6 min (was 77 min single-threaded),
one class ~20 s, merge alone < 1 s. Approval workflow: stage into a scratch folder, diff, then install:

```powershell
node tools/bake.js pl_A en_booma --out shots/stage          # renders only these, assets/ untouched
node tools/atlasdiff.js assets/sprites.dat shots/stage/sprites.dat --sheet shots/stage/diff.png   # old | new grid
node tools/bake.js --install shots/stage                    # after approval: cache + assets/
node tools/bake.js --all                                    # everything, straight into assets/
node tools/icons.js
node tools/forestmap.js
```

The job cache is only valid for the code that made it: after editing `tools/sprites.js` (or `render.js`), re-render
every job the edit can touch (when unsure, `--all --out <dir>` and `atlasdiff` shows what actually changed).
`--preview` writes `sprites_preview.png/.txt`; env vars (NO_BARRIERS, MAG_PSO, ...) pass through to the jobs.
`node tools/sprites.js` alone still works (one process, everything, single core: much slower).

The music is copied from the PSO disc (`../../dvd/adx`) into `assets/`: `title.adx` (TITLE), `city.adx` (CITY),
`forest.adx` (FOREST_B), `dragon.adx` (DRAGON) and `menu.adx` (ADVR, which PSO plays on every front-end menu; TITLE only on the title screen).
The menus after a run pick one of `chaoticbar.adx` (SHOP), `valentine.adx` (Valentine), `easter.adx` (Easter) and `weirdnight.adx` (HALLOWEEN), until the
title screen or the next run; `RS_MUSICLOG=1` prints which song starts (PC). ADX block scale = stored value + 1 (CRI format). Same personal-use rule as the sprites.

## Releasing

1. Add a "Version x.y.z" entry at the top of `patchnotes.txt`.
2. `build.sh all`, then `tools/portable.sh` (it leaves a `dist/` folder alone while the game runs from it).
3. Run the tests: `tools/savetest.js`, `magtest.js`, `leaptest.js`, `runnertest.js`, `padtest.js`, `looktest.js` (each needs the exe's path),
   `tools/ulttest.sh`, `viewtest.sh` and `vstress.sh`.
4. `tools/release.sh` puts the files for a GitHub release in `dist/release/`.

## Running

- **Xbox / xemu:** boot `RagolSurvivors.iso`. Saves go to `E:\UDATA\52530001\save.dat`. The save before it is `save.bak` (loaded by itself when `save.dat` is damaged; the damaged one is kept as `save.bad`).
- **Save editor:** `node tools/rssave.js show | export save.json | import save.json | set KEY=VALUE ...` reads and writes
  the save inside xemu's disk image (close xemu first), or a PC `save.dat` with `--file path`. Old save backed up to `savebackup/`.
- **PC test build:** `ragol_pc.exe` (keyboard + mouse, see "Controls (PC test build)"). Launch it from the MSYS2 MINGW64 shell: when it is
  started from Git Bash, SDL fails to open the asset files.
- **Headless autoplay** (bot plays a run, writes screenshots to `shots/`; `--class N` picks the class, the
  run result is printed):
  ```
  SDL_VIDEODRIVER=dummy ./ragol_pc.exe --auto 300 --fast --shots 20 --seed 7
  ```
- **Balance check:** `tools/balance.sh 1000 7` (MINGW64 shell) runs every class for 1000 s with seed 7.
- **Music decoder check:** `./ragol_pc.exe --wav forest.adx out.wav [secs]` writes 20 s (or secs) of decoded music plus
  `out.wav.sfx.wav` with every sound effect.
- **xemu:** port 1 must be bound to a controller or the keyboard. Close xemu with Machine > Exit: a
  force-closed xemu does not save its input bindings. Leave Settings > Audio > "Use DSP" off (the default):
  the game plays through an APU voice that xemu only mixes on that path, and the Volume slider then applies.
- **Box art check (PC):** `RS_BOXTEST=1` puts a tool box, a red box and a telepipe next to the player at run start. `RS_PIPETEST=1` drops a telepipe at your feet (warps once it arms), `=2` 110 px to the right. `RS_MONOTEST=1` drops a monomate at your feet and prints the drop factor and what it heals (`RS_HP=0.1` starts you hurt). `RS_TRAPTEST=1` gives an android all three traps at Lv3. `RS_STILL=1` keeps the autoplay bot standing still (screenshots). `RS_FACE=0-7` makes the bot run that way (0 down, 2 right, 6 left; with `RS_STILL` it only faces it), e.g. barrier overlays: `RS_GIVE=27:8 RS_FACE=6`. `RS_MATS=lv,lv,...` sets every class's material levels in save order (Power, Mind, HP, Defense, Evade, Luck, TP) for a test run. `RS_PAD=1` draws Xbox pad glyphs instead of PC key names. `RS_RBLEVELS=n` forces the size of a red box level roll.
- **Click check (xemu):** play the title screen, `tools/looprec.exe 12 rec.wav`, and look for clicks; the APU fix
  took a 12 s title recording from 26 clicks to 1 (same as the PC build).
- **Late-run check (PC):** `RS_T0=893` starts the clock at 14:53 with 29 level-ups queued (boss portal at 15:00).
- **Bot (PC):** `RS_BOT=old` runs the pre-2026-12-05 bot (twitchy; earlier balance numbers were measured with it). Seeds 7 + 11, all classes: old 6/24 clears, new 5/24 (2026-12-05).
- **Arena check (PC):** `RS_ARENA=1` starts at 15:00 standing in the boss portal; `RS_BOSSHP=0.03` scales the boss's HP;
  `RS_ENDLESS=1` makes the bot walk into the exit portal (without it the bot ends the run 4 s after a clear).
  `tools/shot.sh <name> "<args>" ENV=..` takes one screenshot without MSYS2 on PATH (catches a missing runtime DLL).
- **Arena textures:** `node tools/arena.js` bakes `assets/arena_floor.bmp` + `arena_rock.bmp` from `dvd/scene/map_boss01.xvm`.
- **Last frame (PC):** with `--shots`, the frame the autoplay stops on is also saved as `shots/final.bmp` (e.g. `--auto 318.4 --shots 400 --seed 7 --class 10` lands on the results screen).

- **Smooth font:** `node tools/fontaa.js` builds `src/font_aa.h` (Tahoma Bold 22 / Bold 12 / Regular 14, GDI+ grayscale AA)
  for the main menu entries + info card and the class captions in the character grids (`gfx_ftext*`, FA_*).
- **Letter spacing:** both font tools write a table with the px to add per letter pair (`tools/kern.js`): at least one clear pixel
  between two letters, and even gaps in the smooth fonts. After a font change run the game once with `RS_TEXTCHECK=1`
  (it lists every text that no longer fits its place).
- **Font:** `node tools/font.js` builds `src/font_pixel.h` (proportional, 1 bpp) from PSO's own text font `dvd/pso_font.bmf`
  (the default); `node tools/font.js --ttf "Dotum" --px 12` uses an installed TTF instead (GDI, no anti-aliasing, so Dotum/Gulim
  come out as their built-in 12-px bitmaps; Windows: Settings > Apps > Optional features > Korean Supplemental Fonts).
  `--preview shots/font.png` writes a sample. `gfx_text_center_fit` condenses text that does not fit (repeated columns dropped),
  `gfx_tiny` is a 3x5 tag font for cells too small for the main font.
- **All screens (PC):** `tools/screens.sh` -> `shots/scr_*.png` (menus, HUD, level-up, red box, pause pages) for layout checks.
  `RS_MENU_HOLD=1` keeps the bot on a menu, `RS_HOLD_PICK=1` keeps it on the level-up / red box screen.
- **UI screenshots (PC):** `RS_MENU=<M_* number>` opens a front-end screen (9 Options, 10 materials character select),
  `RS_MAGMENU=lv,lv,lv,lv,lv,lv` the MAG screen with those MAG levels (`RS_MAGSEL` picks one, `RS_MAGDET=0/1/2` its Details page); in a run `RS_MAG=<mag>:<level>` equips a MAG
  (test runs start from an empty save, so without it the bot has no Photon Blast),
  `tools/uitest.sh` shoots the pause menu, its Options page and the auto cast message (`RS_PAUSE`, `RS_PAUSE_OPTS`, `RS_TOAST`).
  `RS_OPTS=<bits>` sets the options for a test run (1 = Photon Blast auto cast); `tools/autopbtest.sh` compares manual and auto cast.
