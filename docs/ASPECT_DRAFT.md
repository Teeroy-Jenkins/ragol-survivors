# Ragol Survivors 0.9.9.4 - every screen shape on PC, resizable window (2026-12-25)

Status: BUILT into 0.9.9.4 on 2026-12-25 (third 0.9.9.4 build: PC, portable, Xbox ISO, both PSSP ISOs). Pictures: `shots/aspect/`.
Source before this: `../ragol-src-backup-0994b`.

## Design (as approved)
- Fullscreen fills the monitor by itself, no new option. 16:9 stays exactly as it is.
- Wider screens show more field left and right, taller ones more above and below. Nothing is stretched or cut off.
- 3:2 to 21:9 (2.4:1) is filled. Squarer (4:3) or wider (32:9) screens keep bars: the boss rooms and spawn distances end there.
- The window can be dragged to any size or maximised, also during a run. Its size is remembered.
- Foes, crates and portals still appear just outside what you see.
- Menus keep their size and sit in the middle. The HUD sits in the real corners.
- De Rol Le's pipe walls fade into the dark where the picture is wider than the pipe. No art is rebaked (ask first if that changes).
- Xbox: unchanged.

## Approaches
| | For | Against |
|---|---|---|
| **Show more of the world (chosen)** | Fills the screen, no distortion. Godot's docs suggest it ("expand"); Shattered Pixel Dungeon sizes its view from the window too | View-size code has to be a variable on PC |
| Stretch 16:9 | One line | Sprites get wide |
| Zoom in and crop | Small | Cuts menus and the field above / below you |
| Bars (0.9.9.4 as first built) | Nothing to do | Not what was asked |

## How it works
- `FRAME_W` / `SCREEN_H` stay constants on Xbox (854 x 480). On PC they are the variables `g_frame_w` / `g_frame_h`.
- `view_fit(ww, wh, &w, &h)` (main.c): wider than 854:480 -> height 480, width from the window; taller -> width 854, height from the
  window. Even numbers, at most `FRAME_W_MAX` 1152 x `FRAME_H_MAX` 570.
- The frame surface and the render target are made once at the largest size; the game uses their top left `FRAME_W` x `SCREEN_H`.
  So a resize never recreates anything on the GPU.
- `gfx_ui(mode)`: 0 = whole frame, 1 = the 640 x 480 menu column, 2 = the 854 x 480 band (level-up and pause windows). 1 and 2 are centred both ways.
- `gfx_view_changed()` drops the two pictures that depend on the size (space backdrop, Cave vignette).
- During a drag Windows holds the main loop, so an event watch redraws the frame at the new size. The run stands still meanwhile.
- `window.txt` next to `save.dat` keeps the window size (not in the save: the Xbox and `rssave.js` read that).

## Steps
1. Test hooks first: `RS_VIEWTEST` (table of window -> view sizes), `RS_VIEW=WxH` (a fixed view in test runs), `RS_VIEWCYCLE=n` (another
   view every n frames), `tools/viewtest.sh` running them.
2. View size as a variable, big buffers, viewports with a height, mouse positions.
3. Size-dependent tables and pictures: vignette, spheres, crowd shadow grid, space, planet, title bar.
4. Raft fade; far foes are moved back at a distance that grows with the view (760 px at 16:9).
5. Resizable window, live redraw, remembered size.
6. Checks (below), patch notes, readme, PC + portable build.

## Most likely to go wrong (each has a check in `tools/viewtest.sh` or by hand)
- 16:9 no longer the same picture -> pixel compare with the first 0.9.9.4 build, GPU and CPU drawing.
- A write outside the frame at some size -> guard pixels round the visible part of the CPU frame, checked every frame of the cycle run.
- Clicks land beside the button on tall views -> the hot rectangles are compared with where the button is drawn.
- A pack spawns so far out that it is moved at once -> spawn corner distance against the move-back distance for all views.
- The window comes back off-screen or bigger than a smaller monitor -> the size is limited to the desktop.

## Results
- 16:9 is the same game: 36 of 38 pictures (GPU and CPU drawing) identical to the build before, the other 2 (pause page) differ only in
  the live fps number; 12 seeded runs of 4 minutes give the same log. The first compare failed because config.h was edited meanwhile:
  build the reference from the old code with the current config.h / data.c.
- `tools/viewtest.sh` 63 of 63 (23 s), also on the packed exe. Array bounds checks on: nothing.
- Real window: 5 shapes, a fast series of 40 sizes, maximise, restart maximised, restore, quit from fullscreen: right, size remembered.
- savetest, magtest, padtest, runnertest, leaptest, bursttest, ulttest, vstress (10 of 10) pass. xemu: title and demo, 60 fps.
- Spawns (4 stages, 3 shapes): crates, portals and moved-back foes never in view; the endless wall's height follows the view.
- Found on the way: the backdrop drew only its first GPU tile (wrong on big views); the recipe list's wheel area was 107 px too far left
  (old bug); the title's demo left fullscreen (old bug).
- Not tested: a real ultrawide or 16:10 monitor, dragging the border by hand (the same code ran through size messages).
