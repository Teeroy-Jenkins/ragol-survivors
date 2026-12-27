# GPU rendering plan (draft 2026-12-18, awaiting approval)

## Where the frame time goes today (measured)

PC test build, 100 s late-run autoplay from 13:00 with god mode on, HUmar, average per frame (ms on a modern PC):

| area   | ground | ground layer | sprites | shots + effects | damage numbers | HUD + overlays | **draw total** | game update |
|--------|-------:|-------------:|--------:|----------------:|---------------:|---------------:|---------------:|------------:|
| Forest | 0.09   | 0.04         | 0.21    | 0.72            | 0.08           | 0.28           | **1.41**       | 0.17        |
| Mine   | 0.08   | 0.03         | 0.21    | 0.52            | 0.06           | 0.29           | **1.19**       | 0.11        |
| Ruins  | 0.08   | 0.02         | 0.16    | 0.97            | 0.07           | 0.28           | **1.58**       | 0.12        |
| 300-foe crowd | 0.08 | 0.00   | 0.23    | 0.09            | 0.02           | 0.23           | **0.65**       | 0.20        |

- Drawing is **about 90% of the CPU frame**. Game logic is small.
- **Effects are the biggest cost** (glows, beams, rings, spheres: each one touches every pixel it covers on the CPU). Then the HUD (panels and text are per-pixel blends), then sprites.
- The table leaves out the Xbox-only cost of the 1.5x upscale into the 1280x720 frame: about 3.7 MB written every frame.
- The Xbox's Pentium III 733 is roughly 15-25x slower than this PC on memory-bound pixel loops. That puts heavy scenes at about 20-35 ms, under 60 fps. This is an estimate: xemu does not time the CPU accurately, so only real hardware can confirm it.

**Conclusion: sprites, background, text, HUD _and_ effects all go to the GPU.** If effects stay on the CPU, the biggest cost stays.

## How other survivor-likes do it
Vampire Survivors (Phaser/WebGL) and the open-source clones (Godot/Unity starter kits, SFML and C ones) all draw the same way: texture atlases, one big sprite batch per frame broken only at a texture or blend change, pooled objects, and effects as textured quads with additive blending. They never draw per pixel on the CPU. [cute_spritebatch.h](https://github.com/RandyGaul/cute_headers) is the closest model for what we need: it builds atlases at run time from sprites as they are first drawn.

## Design

### 1. Keep the `gfx_*` API, swap what is behind it
game.c and menus.c keep calling `gfx_sprite_ex`, `gfx_glow`, `gfx_text`... (~65 functions). On the GPU build each call appends a quad (or a few) to a per-frame vertex buffer instead of writing pixels. The draw order stays exactly as it is now (painter's order), so sorting, layering and see-through behaviour don't change. A batch is flushed only when the texture page, palette or blend mode changes.

### 2. Sprites: paletted textures, run-time atlas cache (no rebake)
- The NV2A draws 8-bit paletted textures natively (`SZ_I8_A8R8G8B8` + `SET_TEXTURE_PALETTE`). We keep our exact 256-colour palettes: **pixel colours stay identical.**
- Normal / flash / frozen modes and skin or hair variants are just a different 1 KB palette. Mirroring is flipped texture coordinates. All free, as now.
- See-through palette entries get alpha 128 in the palette. Photon-light (additive) entries are drawn in a second, additive pass with a palette that holds only those entries.
- **Memory:** all sprites unpacked would be 33.7 Mpx (34 MB at 8 bits), too much for 64 MB. So sprites are decoded from the RLE data we already hold, **the first time they are drawn**, into a fixed pool of 1024x1024 texture pages (about 12-16 MB). Pages are packed per group (one enemy type / class), and the least recently used page is evicted. One stage's working set (its enemies + your class + MAG + props) fits comfortably.
- **No sprite rebake is needed.** sprites.dat stays as it is. (Optional later: per-stage atlas packs baked offline would cut load-time decoding and RAM. That *is* a rebake, so I'd show you first.)

### 3. Background
Map tiles (2560x2560, 8-bit + palette, already in RAM) are stored once as 100 paletted 256x256 textures (same 6.5 MB, no extra copy) and drawn as 10-40 quads per frame. Arena, Vol Opt room, Falz room and the menu space backdrop become textures too. The raft water foam (procedural, every frame) is the one candidate to keep on the CPU into a small texture, or to move into a shader later.

### 4. Effects on the GPU
Each effect becomes geometry plus a small gradient texture, with additive or alpha blending:
- glow / glow_ex → quad with a radial falloff texture (the same (1-t)^2 curve as now; the "crisp" light style = a stepped copy of that texture)
- glow_ring / ring / ellipse → triangle-strip rings
- beam / needle / beam_across / spike / swing / cone → strips with across-falloff textures
- sphere3d (the stacked explosion spheres with rims) → depth/stencil buffer in place of the CPU's per-pixel stamp buffer
- rect_blend / dim / vignette / shadows → coloured quads, a vignette texture
- The effect opacity slider and the screen shake stay as they are (vertex alpha, camera offset).

### 5. Text and HUD
The PSO pixel font, the AA fonts, the button glyphs and icons go into one texture atlas. Panels, gauges and frames become coloured quads. `gfx_clip` becomes the GPU scissor, and the UI column becomes a translation.

### 6. Frame output
Draw into an **854x480 render target**, then run the existing present pass (1.5x sharp upscale to 720p, or squeeze to 480p). The picture keeps its current pixel density and look (pixel-density rule), the fill cost is 2.25x lower than drawing at 720p, and the xemu fast path stays. The CPU builds frame N+1 while the GPU draws frame N (double-buffered vertex ring), and the swap happens at vblank as now.

### 7. PC build
PC gets an OpenGL backend with the same palette model: an 8-bit index texture plus a palette lookup in the shader, so both builds share the batcher and the atlas cache. The software renderer stays as a fallback and for headless bot/balance runs (`SDL_VIDEODRIVER=dummy`).

## Stages (each one checked on PC + xemu, side-by-side shots for you before it ships)
1. Backend + batcher + render target + rects/text/HUD (menus fully on the GPU).
2. Sprites (atlas cache, palettes, flash/frozen/skins, outlines, see-through/additive) + ground/rooms. Gameplay on the GPU, CPU effects temporarily drawn into an additive overlay layer.
3. Effects port, one family at a time, with before/after shots for approval.
4. Pacing (CPU/GPU overlap), an on-screen perf overlay (CPU ms / GPU ms / batch count) for testing on real hardware, then remove the overlay layer.

## User decisions (2026-12-18)
- Internal resolution: **854x480 render target + upscale** (look unchanged).
- Software renderer: **kept as a fallback** (GPU init failure, headless bots, screenshot diffs).
- Effects: **same look, small differences OK**. Before/after shots for each effect family go to the user for approval.

## Stage 1 status (2026-12-18): built, behind flags, off by default
- Code: `src/rgpu.c/.h` (batcher + stamp cache, PC SDL-renderer backend; the PC backend uses SDL_RenderGeometry instead of the OpenGL backend planned in section 7), `src/xgpu.c` (`xgpu_rt_init` / `xgpu_rt_draw`: NV2A backend + present), `src/rg_vs.vs.cg` / `src/rg_ps.ps.cg`, `src/pbkit_local.c` (nxdk pbkit.c + `pb_target_surface` + `pb_ragol_depth_as_color`), gfx.c GPU branches for rects, tris, icons, panels, cursor and all text. Sprites, ground and effects are still drawn on the CPU (the "CPU layer", drawn first each frame).
- Flags: `CFG_PC_GPU` (or env `RS_GPU=1`), `CFG_XBOX_GPU`. Both 0 until stage 2: in menus, CPU-drawn sprites sit under the GPU panels (in gameplay the world is held on the CPU, so it's correct there).
- PC check: menus pixel-identical to the CPU renderer (options, records, recipes: 0 px differ); only the sprite-under-panel spots differ.
- xemu check (RAM dumps, frame parked by the dev "HOLD" word): 720p output matches the CPU-style 1.5x sharp upscale of the RT (max 1 level over 921,600 px); gameplay HUD correct; ~57 fps in the demo.
- Xbox memory (measured): ~38 MB free before GPU init, **only 2.3-3.4 MB free during play at 720p**. Hence: the 720p RT and the upscale's middle buffer (half height, two passes per frame) live in pbkit's unused depth buffer, 1 stamp page (2 MB), 16384 vertices. A separate RT + layer ran the heap out (sound allocation crash); drawing straight into the CPU frame memory dropped xemu to 2.4 fps (xemu syncs CPU-written surfaces every frame). Triple buffering must stay (1 back buffer hung).
- **Stage 2 consequence:** the planned 12-16 MB sprite texture pool can't fit next to the resident sprites.dat (24.6 MB). Stage 2 needs memory first: per-stage sprite packs (a rebake: show the user first) or streaming sprites from disc / a smaller pool with heavier eviction.

## Stage 2 memory: sprite packs (route C, user choice 2026-12-18): ON in the Xbox ISO (user approved 2026-12-18)
- `tools/spritesplit.js` splits sprites.dat into a core (5.6 MB: all records, palettes, variants, weapons, MAGs, props) + `spk_menu.dat` (large menu art, 5.2 MB) + `spk_forest/cave/mine/ruins.dat` (that stage's enemies, 1.1-2.4 MB) + `spk_cls_A..L.dat` (one class's body/hair/head/face/barriers, 0.3-0.5 MB). Byte copy, `--check` proves all 29,422 sprites identical. No re-render.
- gfx.c: packed records have pad = 2 + pack; a pack is read whole on first draw; `gfx_packs_run` (game_start) keeps only the run's stage + class, `gfx_packs_menu` (menus.c go() out of M_RUN) drops them. PC keeps the whole sprites.dat (no packs, same code path as before).
- Makefile `SPRITE_PACKS` (default 1 since the user approved) splits the ISO's copy after the asset copy and runs the check. assets/ is never changed.
- PC check: 17 menu screens, 12 runs (4 stages x 3 classes), a boss, results, endless on 3 stages and Falz phase 4: all screenshots byte-identical between whole and split; menus load only spk_menu, runs only their stage + class.
- xemu (GPU on + packs): 18.2 MB free during the title demo run (was 2.3-3.4 MB), 57-59 fps, picture correct.
- Note: the Xbox Makefile doesn't track header dependencies: `touch src/*.c` after changing config.h.

## Stage 1 follow-up (2026-12-18): UI sprites on the GPU
- User report: the Section ID symbol was missing from the player info window with the GPU path on (CPU sprite under the GPU panel). Fix: sprites drawn outside the held game world (HUD, menus) go through the stamp cache too (gfx.c gpu_sprite: normal + see-through stamp, plus an additive stamp for photon-light pixels; flip, integer scale, alpha, solid/outline and tease handled). The game world itself stays on the CPU until stage 2.
- PC CPU vs GPU: HUD, class select, Section ID, shop, MAG + appearance menus, results: no pixel off by more than 8 (max 2-5). xemu: symbol visible, 59 fps, 14.3 MB free in the demo with packs + 3 stamp pages (CFG_GPU_XBOX_PAGES 3).
- CFG_XBOX_GPU / CFG_PC_GPU still 0 in the shipped builds.

## Stage 2 decisions (user, 2026-12-18)
- Xbox sprite textures: **8-bit paletted** (NV2A `SZ_I8_A8R8G8B8`, swizzled pages, 1 byte/pixel). Index pixels are stored once per sprite; normal / flash / frozen / skins / outline colour / light pass are palettes picked at draw time.
  xemu note (source read 2026-12-18): xemu converts paletted textures to RGBA on the CPU, whole texture, cached per (texture, palette address). So palettes live at fixed slot addresses and pages are packed per sprite group (few page x palette pairs); pages are filled before play so they are never dirty in a run.
- Run loading: **decode the stage's sprites up front** at run start (stage enemies, class, weapon poses); **show a simple loading screen if it takes longer than 0.8 s**.

## Stage 2 status (2026-12-18): sprites + field ground + Dragon arena on the GPU, behind the flags (still off)
- rgpu.c: paletted textures (`rg_tex_*`; Xbox = swizzled `SZ_I8_A8R8G8B8` in contiguous memory, PC = linear + a texture x palette -> ARGB cache like xemu's), 256 palette slots (`rg_pal`, LRU, fixed addresses), `rg_pquad`, `rg_layer_add`. RgCmd now carries tex + pal. xgpu.c: `set_tex_p8` (+ `NV097_SET_TEXTURE_PALETTE`, DMA B), `xgpu_alloc` refuses below `CFG_XBOX_GPU_RESERVE_KB` (4 MB) free.
- gfx.c sprite atlas: 512x512 8-bit pages (256 KB), sprites cropped, indices stored once; palettes per kind (normal with half-alpha see-through, light-only additive pass, silhouette, silhouette+light) keyed by group + mode/skin/tease. Groups prefer their own pages, else share free room; whole-page LRU when the pool (`CFG_GPU_XBOX_ATLAS_PAGES` 40 / PC 96) is full. All sprite paths (normal, blend, outlined, scaled/tease, UI) try the atlas first, then the stage-1 stamps, then the CPU.
- Run start: `gfx_atlas_warm_run` decodes the class layers, stage enemies (bosses last), MAGs, props, boxes, barriers; `main_loading_frame` (plain "Now loading..." + bar) only past 0.8 s. PC: ~2600 sprites in 11-13 ms.
- Ground: `TImg` = an 8-bit image as 256x256 paletted tiles. The field map streams from disc straight into tiles (no linear 6.5 MB copy; grid/props/walls kept), the Dragon arena too (file pixels freed).
- World: with GPU ground, game_draw puts the world on the GPU; the CPU frame surface is cleared black and gathers the still-CPU effects, added over the world (`gfx_world_gpu`). Interim look difference until stage 3: CPU glows now sit over sprites drawn after them (gems, hit sparks under damage numbers). Vignette got an exact GPU stamp (Cave look kept).
- PC check (CPU vs GPU, 30 s runs, 4 stages): Forest 17 px off by > 8, Mine 117, Ruins 126, Cave 787 (all = glow order); menus max 3-4 levels. Shots: gpu_stage2/.
- xemu (GPU test ISO, Forest demo): 59.6 fps, 7.2 MB free with 2 stamp pages (CFG_GPU_XBOX_PAGES 3 -> 2), CPU ~8 ms + GPU wait ~3.3 ms per frame, ~35 batches (26 paletted).
- Test ISOs: `make XDEFS=-DCFG_XBOX_GPU=1` (config.h takes the override). xemu tooling note: connecting to its gdb stub PAUSES the VM and 'D' does not resume it: end every session with a 'c' packet.

### Boss rooms on the GPU (2026-12-18, flags still off)
- rgpu: ARGB textures next to the paletted ones (`rg_tex_new32`, `rg_tex_put32`, `rg_tex_clear`; Xbox `SZ_A8R8G8B8`, no palette) for art with too many colours / semi-alpha (raft 7.3K colours, Vol Opt layers up to 8.6K). `rg_ptris` = textured triangles in texel coordinates.
- gfx.c helpers: `Img32` (ARGB image in power-of-two pieces; own alpha / opaque / flash), `wrap_rect` (repeating texture drawn as tile cells: textures stay clamped), convex polygon clip + cells (`pclip_*`, `pcells`) for textured polygons.
- Raft: water frames + streak mask paletted, walls as runs of equal height, wake/collar foam = paletted textures written per frame (only the rows used). Foam density per 2x2 block is now a byte table worked out once per raft position / swimmer parity (CPU path too: within 1 level of colour on a few dozen pixels).
- Vol Opt: rooms as TImg, layers as Img32 (+ flash copies), clip via rg_clip.
- Falz: floor = 8 shade bands x 64 pieces + inner disc through `pcells`; the spreading ring = a polygon clip; night fade = a second image with alpha. Sampling note: PC D3D samples pixel centres (bias 0), Xbox -0.25 (xemu +0.75); the CPU truncates negative coordinates toward zero, so above the floor centre the GPU mapping adds one texel. Do not judge scaled textures with the SDL software renderer (SDL_VIDEODRIVER=dummy): use SDL_RENDER_DRIVER=direct3d11.
- Memory: each room's file is freed once its textures exist. `room_build` frees atlas pages (oldest first, never this frame's) until the build fits, then `room_rewarm` puts the run's sprites back in one go at the portal (Falz needs ~5.6 MB of textures while its 4.8 MB file is still held, so it frees ~29 pages; raft 18; Vol Opt 0). `gfx_rooms_drop` frees the other stages' rooms at run start.
- PC check (D3D, CPU vs GPU, pixels off by > 8): raft 0-1156 per second (glows), Vol Opt 0-708 (glows), Falz 700-3300 during transitions (glows, outline, Falz wings over beams) - all the stage 3 glow order.
- xemu (test ISOs: `XDEFS='-DCFG_XBOX_GPU=1 -DCFG_TEST_AREA=n'` start the demo run at the boss portal; never in shipped builds): raft ~55 fps, CPU 11-17 ms (34 ms before the foam tables, 69 ms on the CPU path); Vol Opt 56-60 fps, CPU 7.5 ms; Falz 59 fps, CPU ~9 ms, 4.1 MB free after the re-warm. Run load: atlas warm 120-175 ms + pack reads ~1 s. Shots: gpu_stage2/boss_rooms/.
- Debug record `g_rg_debug[16..23]` (Xbox): warm ms, sprites, pack read ms, atlas pages, loading frames, room build ms, room flags (bit = built, bit<<4 = failed), pages released.
- Room files stream (2026-12-19): `Src` reads a room file in 128 KB chunks straight into the textures (raft, Vol Opt, Falz, Dragon arena); the whole file is read only for CPU drawing or after a failed GPU build. Builds make every texture first (0 = out of memory, nothing read yet: free atlas pages, retry) and read the file once in order (-1 = read error). PC: CPU and GPU shots pixel-identical to before in all four rooms. xemu: pages released raft 18 -> 6, Falz 29 -> 12; Falz room build 709 ms including reading its 4.8 MB (1487 ms when each retry re-read the file); memory cycles 6.4 MB free on the title / 3.4 MB in a run over 6 demo runs (no leak).
- Title batches (2026-12-19): 525 -> 7. The planet's rim light alternated a blended dot and an added halo 260 times; now all dots, then all halos (menus.c backdrop_planet; user kept the look 2026-12-19). Rim ~9 levels per channel brighter on ~570 px (CPU path too; the halo-first order was 2.5x further off). Other menus: 7-55 batches. PC audit: `RS_CMDLOG=<frame>` prints that frame's command list (rgpu.c).
- xemu numbers drift with host load (a game running on the host halved xemu's frame rate and doubled GPU waits): compare in-guest CPU ms, not fps, across sessions.

## Stage 3 status (2026-12-19): effects on the GPU, behind the flags (still off), awaiting the user's look approval
- Light texture (gfx.c "GPU light"): one 1024x512 8-bit texture baked once at run start (palette = white, alpha = index). Glow discs at every radius 1..40 exactly (full discs to 24, mirrored quarter discs above), then ~10% steps to 124 (scaled past), crisp + smooth sets; beam/ring profiles k = (1 - d/h)^2 for half widths 1..33 with 64 rows of dither; swing radial profile; a (1 - d)^2 disc for beam_across's rounded back. Crisp = the same stepped shades + 4x4 dither, baked into the texture (dither phase follows the texture, not the screen).
- Primitives: glow / glow_ex = 1 or 4 quads; beam / beam_across = strips (pieces <= 64 px); needle / needle_across / spike = tapered strips (brightness in vertex colours); glow_ring = a bent strip; swing = angle strips, t^2 in vertex colours; Gibarta cone = a vertex-shaded grid (18 streak bands); PB glyph = the mask frame in its own 128x128 texture + a 64-triangle rainbow fan. rgpu: rg_pquads / rg_cquads (free quads).
- Spheres: the merge lives in the RT's alpha (T = what still shows through): balls RG_AMIN, sprites drawn after a ball in front of it RG_AERASE (their pixels clear the mask), one RG_DSTA rectangle lays the colour in after the depth-sorted pass (gfx_sphere_flush in game_draw), then RG_ASET resets. Colour draws never write alpha (Xbox colour mask RGB / PC custom SDL blend modes); the PC RT is presented with blend NONE.
- CPU layer: s_px is a macro; while the world is on the GPU any CPU write clears the layer first and marks it used (rg_layer_dirty). Otherwise no layer upload / draw at all (saves the 1.6 MB clear + full-screen layer pass per frame).
- PC check (new RS_GPUCMP=1: each shot frame is drawn again on the CPU from the same state -> shot_NNN_cpu.bmp; the field map is kept on the CPU too in that mode): Forest crowd 1-7K px of 410K off by > 8 (dither phase, ring edge pixels), spheres ~1.5K (outline pixels). Visible differences: Gibarta cone and swing are smooth where the CPU shows stepped/stippled bands. Shots: gpu_stage3/.
- Xbox: test ISO builds (gpu3_test.iso, XDEFS=-DCFG_XBOX_GPU=1); NOT yet run on xemu (fps / CPU ms / vertex count unmeasured; vertex cap 16384).
- Note: CPU vs GPU in two separate PC runs can drift apart (pre-existing nondeterminism, old build too): use RS_GPUCMP.

### Stage 3 follow-up (2026-12-19): crisp swing/cone, vertex budget, first xemu numbers
- User chose "make them crisp": the swing's light is baked once as a 512x128 texture (sweep x radius, t^2 x profile, crisp dither per texel); the Gibarta cone's light is computed per frame into a 256x128 polar texture (128 angle columns, a radius row per pixel, up to 4 cones a frame) and drawn as a 64x3 quad wedge. Texels ~1 px so the stipple stays fine; it follows the curve instead of the screen grid (user approved the look).
- Vertex budget: a late Forest crowd used 18-38K vertices (Xbox cap was 16384: quads were silently dropped). Culprits: gfx_ellipse_blend (shadows, smoke: one rect per row, ~11K) and HUD panel_fill (3 quads per row). Now: ellipses up to 64x32 = one exact white stamp per (rx, ry), tinted; panels up to 40K px = one stamp of the CPU's exact colours. Mean ~10K, peaks ~17-25K -> CFG_GPU_XBOX_MAX_VERTS 32768 (+320 KB). Pixel checks unchanged.
- Batches: 400-650 in a crowd (sprites from atlas pages interleave with stamp-page shadows / rects in the depth-sorted list). Pre-existing, not a regression; candidate for stage 4 (e.g. a white texel + shadow shapes inside every atlas page, or shadows in their own pre-pass - a look change, ask).
- Tools: RS_VSTAT=1 (PC, mean/peak vertices + batches every 300 frames); g_rg_debug [24] vertices, [25] dropped (cumulative), [26] peak, [27] CPU layer quads; CPU path now also fills [6] frames / [10] CPU / [11] GPU / [12] vblank. CFG_TEST_T0=780 (Xbox test ISOs: demo starts at 13:00, Lv30 picks, no damage). Scratch poller fast.js (halt with 0x03, pmemsave the record, 'c'; resume the VM first if a monitor "stop" left it halted).
- FOUND: nxdk's strtof/strtod/strtold are assert(0) stubs. scale_text() (data.c) used strtof since 0.8.3 -> every Xbox build since then crashes (bug check 0x1E in the debug-text printer) the first time a level-up card / Equipment Info shows unit or gear text. Fixed in source (parse_num, same floats as strtof for all 1119 numbers in the texts); NOT released.
- xemu, demo at 13:00 (gameplay segments, ~20 s each; xemu does not time the P3 accurately, compare relative):
  CPU renderer: CPU 5.4-11.4 ms a frame (title 11.5 ms).
  GPU path: CPU 1.1-4.4 ms (mean 2.5, p95 4.8), GPU submit+wait 3-7 ms (mean 4.1), 58.4 fps mean, no dropped vertices. Title on GPU still ~9 ms CPU (it uses the CPU layer: 4 quads).

## Stage 4 status (2026-12-19): pacing, perf overlay, no CPU layer, shadow pre-pass (flags still off)
- **CPU/GPU overlap (Xbox, `CFG_XBOX_GPU_OVERLAP` 1):** `xgpu_rt_draw` waits for the previous frame's GPU work only just before it submits the next one, then queues the swap and waits for the vblank without waiting for the GPU. Two vertex buffers (+640 KB) alternate per frame (`rg_begin`). Anything the frame in flight samples is written only after `gpu_sync()` (rgpu.c): a texture / ARGB texture put, clear or free, a palette slot or stamp page reused, the CPU layer. A frame costs max(CPU, GPU) instead of CPU + GPU, with one frame of extra latency. PC: the SDL renderer pipelines on its own.
- **Perf overlay (`CFG_PERF_OVERLAY`: 0 never, 1 = click both sticks / PC F3, 2 = on from the start):** two lines bottom-left: fps, CPU ms (update + building the frame, peak over 60 frames), GPU ms (Xbox: a probe frame every 30 waits for its own GPU work and times it), wait for the previous frame, batches, vertices, dropped vertices, forced syncs, missed vblanks per second, free memory. Also works on the CPU renderer (A/B). g_rg_debug grew to 32 words: [28] submit, [29] probe GPU, [30] missed vblanks, [31] syncs | overlap << 16.
- **CPU layer gone from menus:** every GPU frame starts with an opaque GPU clear (black, or `gfx_clear`'s colour: `rg_layer_clear`) instead of the 1.6 MB CPU fill + full-screen layer pass. The layer comes back only when something writes `s_px` (it then fills the surface with the recorded colour, `rg_layer_first`). PC `RS_CPUTRACE=1` names the function that fell back. The title's only fallback was `gfx_space`: the backdrop is drawn in 2x2 blocks, so it's now a 427x240 ARGB texture (512 KB) drawn at 2x plus ~220 odd "dust" pixels as 1-px rects (same picture); the Xbox frees the 1.6 MB baked copy (net +1.1 MB free everywhere).
- **Shadow pre-pass (user OK 2026-12-19, `CFG_SHADOW_PREPASS` 1):** your and the foes' ground shadows are drawn before all sorted sprites (both renderers). Crowd batches ~400-500 -> ~250-340 on PC. Look change: 21-223 px per crowd frame (a shadow no longer darkens the feet of a sprite behind it); shot `gpu_stage4/shadow_prepass_before_after_diff.png` (before | after | changed pixels). PC `RS_SHCMP=1` (with RS_GPUCMP) also saves `shot_NNN_cpu_old.bmp` without the pre-pass.
- **xemu (gpu4_test.iso, demo at 13:00):** title CPU 1.4 ms (stage 3: ~9 ms; CPU renderer 12.8 ms), 18.5 MB free on the title; gameplay CPU 1-3.7 ms (spikes ~8), wait for the previous frame ~0 ms, probe GPU 2.5-5.7 ms at 93-390 batches, 0 forced syncs (1 now and then), no dropped vertices, picture correct (`gpu_stage4/xemu_crowd_overlay.png`).
- **Real-hardware test ISOs** (project folder): `gpu4_stress.iso` (GPU, overlay on, runs/demo start at 13:00 with no damage), `gpu4_play.iso` (GPU, overlay on, normal game), `cpu4_play.iso` (CPU renderer + overlay, the baseline). All three also have every stage, difficulty and character open (`CFG_TEST_UNLOCK_ALL`, menus.c, user 2026-12-19). Test-only flags: never ship CFG_TEST_T0 / CFG_TEST_UNLOCK_ALL.
- Remaining batch splits (PC command log): enemies of different types alternate in depth order (page + palette per type: inherent), photon chips cost 2 batches each (additive glow from the light texture, then rects from a stamp page), 15 ground tiles = 15 textures. Next candidate if real hardware shows the GPU is the limit: premultiplied alpha (one blend mode for alpha + additive, sprite light pass folded into one palette) and bigger ground textures.

## Real hardware round 1 (2026-12-19)
- 480p right-edge bar: pbkit's scissor rectangles stayed at the video mode size (720), clipping the 854-wide RT. Now set per surface (pbkit_local.c set_draw_surface). Test 480p in xemu with -DCFG_XBOX_HD=0.
- pb_init clears stale tile regions left by the previous program; no framebuffer tile when its pitch differs from the scanout pitch.
- No game-side exit combo (user: the dashboard IGR must work as on retail games). Options > System > Screen size (85-100 %) for TV overscan.
- Perf overlay lines 3-4: CPU split by phase + the worst frame per second, to find the 8-10 ms (peak 30) seen on the console.
- Round 2: the CPU spikes (worst 33 ms) were the wall flow field rebuild (flow_update) - now looked up once per rebuild and built over several frames. Screen size shows an edge guide while selected.
- Raft foam + Gibarta cone: two texture sets, alternating frames (no per-frame GPU sync).
- Dark Falz memory (xemu): fight 3.3-4.1 MB free, lowest 0.85 MB while the Falz room loads (room build frees sprite-cache pages as designed), never failed.
