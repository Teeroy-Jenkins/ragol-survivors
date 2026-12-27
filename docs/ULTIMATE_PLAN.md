# Ultimate Mode Overhaul Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Make difficulty 3 (Ultimate) a PSO-style endgame: longer run with late waves, PSO Ultimate art, new boss attacks, and a 5th Dark Falz phase in his 3rd form.

**Architecture:** Ultimate stays `s_cfg.diff == 3`; every change branches on one helper `is_ult()`. Ultimate art is baked by the existing tools from PSO's Ultimate files into separate files / sprite packs that load only on Ultimate runs. Boss changes live inside the existing boss update functions in `src/game.c`.

**Tech Stack:** C (SDL2 PC build + nxdk Xbox build via `build.sh`), Node.js bake tools in `tools/`, PSO data in `../../dvd`.

**Spec:** `ULTIMATE_DRAFT.md` (same folder). Read it before any task.

**Not a git repo:** there are no commits. Each task ends with a PC build + its test instead. Bake / install steps never run before the user approves previews.

## Global Constraints

- Ultimate = `s_cfg.diff == 3`. Normal / Hard / Very Hard behave exactly as before (every task's test also runs once on `RS_DIFF=2` where it touches shared code).
- No change to existing difficulty values (`CFG_DIFF_*`, existing wave rows 0-900, existing `CFG_*` balance numbers). New numbers go in new `CFG_ULT_*` / `CFG_FZ5_*` defines in `src/config.h`.
- Portal: 18:00 (`1080`) Forest / Cave / Mine, 20:00 (`1200`) Ruins, Ultimate only. ENDLESS+ on Ultimate = portal time + 180 s.
- Previews before ANY sprite / background install: write preview PNGs to `shots/ult_*`, send them to the user, wait for approval. Bake with `--out` to a stage folder first (`tools/bake.js --out`), install only after approval.
- Ultimate assets load only on Ultimate runs (Xbox 64 MB). Lowest-free-memory in the Falz fight must stay ≥ the 0.85 MB measured at 0.9.6; `tools/vstress.sh` must PASS.
- Pixel density: 1 texel ≤ 1 px (see pixel-density note); PSO texture rules as in the bakers.
- Late-wave numbers and the MAG colour are shown to the user and approved before being entered.
- Memory cut order if the Falz fight does not fit: unload Ultimate enemy pack on entering the Falz room → glyph circle drawn as rings → form 3 left/right facings only → (ask first) lower-res form 3.
- Every build: `patchnotes.txt` entry (version number = user's call; ask at Task 13).

## Review Focus

1. **Old saves / other difficulties:** loading an RSGE save, and playing Hard, must behave exactly as before (Task 1 and Task 12 tests run `RS_DIFF=2`, Task 12 loads a pre-change save).
2. **Endless after an Ultimate clear:** choosing endless after the boss at 18:00 / 20:00 must start ENDLESS+ at portal + 180, not at 21:00 and not instantly (Task 1 test).
3. **Freeze / chill stacking:** Sil Dragon chill + frost patch + Vol Opt prison must respect the existing freeze / chill diminishing returns and never lock the player permanently (Tasks 6, 8 tests).
4. **Falz phase 5 entered while a transition or Darvant cleanup is still running** (skip hook jumping from phase 4): no leftover form-2 attacks, form 2 sprite gone, one HP bar (Task 11 test).
5. **Ultimate packs missing / failing to load** (e.g. PC run with an old `assets/`): the game must fall back to normal sprites / maps, never crash (Tasks 4, 5 tests).

---

### Task 1: Ultimate run clock, boss time, ENDLESS+ start, test hook

**Files:**
- Modify: `src/common.h` (AreaDef), `src/data.c` (area table), `src/game.c` (spawn_director ~5840, endless_director ~5744, RS_T0 / arena test hooks ~3361-3385, any 900 assumptions), `src/config.h`

**Interfaces:**
- Produces: `int is_ult(void)` (game.c, `s_cfg.diff == 3`); `float run_portal_time(void)` (1080 / 1200 on Ultimate, else 900); AreaDef gains `const WaveDef *ult_waves; int nult_waves; const EventDef *ult_events; int nult_events;` — on Ultimate the director uses rows from `waves` with `t1 <= 900` plus `ult_waves`, and `events` with `t < 900` plus `ult_events` (which hold the `EV_BOSS` at `run_portal_time()`); `CFG_RUN_TIME_ULT 1080.0f`, `CFG_RUN_TIME_ULT_RUINS 1200.0f`, `CFG_ULT_ENDLESS2_AFTER 180`; PC env `RS_DIFF=<0-3>` sets `s_cfg.diff` for autoplay runs; log line `printf("BOSS EVENT at %.1f s (diff %d)\n", ...)` when the EV_BOSS event fires; log line `printf("ENDLESS+ on at %.1f s\n", ...)`.

- [ ] **Step 1: Add `RS_DIFF` and the two log lines first**, build PC (`./build.sh pc`), run `SDL_VIDEODRIVER=dummy RS_DIFF=3 RS_T0=890 ./ragol_pc.exe --auto 30 --fast --seed 1 --class 0 | grep "BOSS EVENT"`. Expected today: `BOSS EVENT at 900.x s (diff 3)` (the failing baseline).
- [ ] **Step 2: Implement** `is_ult`, `run_portal_time`, the AreaDef fields and the director / event selection. Until Task 2, each stage's `ult_waves` = one row `{900, portal, <copy of the 720-900 row's types/rate/cap>}` and `ult_events` = just `{portal, boss, 1, EV_BOSS}`. Point the RS_T0 / RS_ARENA test jumps (lines ~3373, ~3381) at `run_portal_time()`. ENDLESS+ start on Ultimate = `run_portal_time() + CFG_ULT_ENDLESS2_AFTER`. Audit every other 15:00 assumption (`grep -n "900\|15:00" src/*.c`: the 0.9.2 "clock after 15:00" display, enrage / unlock / records logic) and switch the ones meaning "portal time" to `run_portal_time()`.
- [ ] **Step 3: Verify:**
  - `RS_DIFF=3 RS_T0=1070` area 0 → `BOSS EVENT at 1080.x s (diff 3)`.
  - `RS_DIFF=3 RS_AREA=3 RS_T0=1190` → `1200.x`.
  - `RS_DIFF=2 RS_T0=890` → `900.x (diff 2)`.
  - `RS_DIFF=3 RS_ENDLESS_NOW=1` after the boss on area 0 → `ENDLESS+ on at 1260.x`; area 3 → `1380.x`.
  - No line says `BOSS EVENT at 900` on diff 3.

### Task 2: Ultimate late waves and events (user approves numbers first)

**Files:**
- Modify: `src/data.c` (`s_<stage>_ult_waves`, `s_<stage>_ult_events` for forest / cave / mine / ruins), `src/config.h` if a cap knob is needed

**Interfaces:**
- Consumes: Task 1's `ult_waves` / `ult_events` fields.

- [ ] **Step 1: Draft the numbers** per stage: 2 wave rows covering 900 → portal (Ruins: 900-1050, 1050-1200; others 900-990, 990-1080), rate above the 720-900 row (start point: ×1.15 and ×1.3), cap 300, the stage's toughest 4 types; 1-2 events per stage in that window using existing `EV_*` patterns. Write them as a table in a message to the user and **wait for approval**.
- [ ] **Step 2: Run `tools/vstress.sh`** with a temporary cap raise only if the user wants caps above 300; otherwise skip.
- [ ] **Step 3: Enter the approved rows.**
- [ ] **Step 4: Verify:** a bot run per stage, `RS_DIFF=3 RS_T0=880 RS_HP=99999 ./ragol_pc.exe --auto 260 --fast --seed 1`, logs the new events firing at their times (add `printf("EVENT %d at %.1f\n", pattern, s_time)` in spawn_event if absent) and the alive count stays ≤ cap; same run on `RS_DIFF=2` shows no events after 900.

### Task 3: Elites from 12:00 on Ultimate

**Files:**
- Modify: `src/game.c` (elite spawning, today inside the endless path), `src/config.h` (`CFG_ULT_ELITE_START 720`)

**Interfaces:**
- Consumes: `is_ult()`.
- Produces: log `printf("ELITE %s at %.1f\n", name, s_time)` (if not present).

- [ ] **Step 1: Run the baseline** `RS_DIFF=3 RS_T0=700 RS_HP=99999 --auto 120` → expect no `ELITE` lines (fails the new requirement).
- [ ] **Step 2: Implement:** on Ultimate, regular run, `s_time >= CFG_ULT_ELITE_START`: the same elite rule as endless (one every `CFG_ELITE_SECS`, same HP / damage / reward multipliers). Not in boss arenas.
- [ ] **Step 3: Verify:** first `ELITE` line at 720-755 s on diff 3; none on `RS_DIFF=2` over the same window.

### Task 4: Ultimate enemy + boss sprites (PREVIEW GATE)

**Files:**
- Modify: `tools/sprites.js` (ENEMIES rows: optional Ultimate source; Dragon / De Rol Le boss rows ~1641-1654; Vol Opt in `tools/volbake.js` if its sprites live there), `tools/spritesplit.js` (packs `forest_u`, `cave_u`, `mine_u`, `ruins_u`), `src/gfx.c` (`NUM_SPK` 17 → 21, `s_spk_name`, `gfx_packs_run` loads `<stage>_u` only on Ultimate), `src/game.c` (enemy sprite lookup ~3148)

**Interfaces:**
- Produces: sprite names `en_u_<name>_<dir>_<frame>` (same naming / facings / sizes as `en_<name>`); lookup rule: on Ultimate try `en_u_<base>` first, fall back to `en_<base>` per frame; `void gfx_packs_run(int area, int ult)` (add the `ult` parameter).
- Ultimate sources (spec, "PSO source material"): `_a` / `_ap` bmls in `gsl_aforest01/02`, `gsl_acave01-03`, `gsl_amachine01-02`, `gsl_aancient01-03`; bosses `gsl_aboss01.gsl/bm_boss1_dragon_a.bml`, `gsl_aboss02.gsl/bm_boss2_de_rol_le_a.bml`, `gsl_aboss03.gsl/bm_boss3_volopt_ap.bml`. Model / motion file names inside each `_a` bml: list them with the bml reader (`bmlRead`) and match the normal row's model.

- [ ] **Step 1: Add the Ultimate rows** and render previews only: `node tools/sprites.js --only en_u_ --preview --out <stage dir>` → side-by-side sheet normal vs Ultimate per enemy and boss in `shots/ult_enemies_<stage>.png`.
- [ ] **Step 2: Send the sheets to the user and wait for approval** (note which enemies have no `_a` pack and keep their normal sprite).
- [ ] **Step 3: After approval:** bake + install (`tools/bake.js --install`), split packs, loader + lookup changes.
- [ ] **Step 4: Verify:**
  - PC `RS_DIFF=3 RS_AREA=0 RS_T0=300` screenshot (`tools/shot.sh ult_forest`) shows Ultimate enemies; `RS_DIFF=2` shows normal ones.
  - With `spk_forest_u.dat` renamed away, the Ultimate run still draws normal sprites (no crash).
  - `RS_ATLLOG` shows `forest_u` loaded only on diff 3.

### Task 5: Ultimate stage and boss-arena backgrounds (PREVIEW GATE)

**Files:**
- Modify: `tools/forestmap2.js` (or whichever forest baker produced the installed `forest_map.dat`), `tools/cavemap.js`, `tools/minemap.js`, `tools/ruinsmap.js`, `tools/arenabake.js`, `tools/raftbake.js`, `tools/volbake.js`, map props in `tools/sprites.js`; `src/gfx.c` (`map_load` ~1381, arena loaders ~2896, raft / Vol Opt room loaders)

**Interfaces:**
- Produces: a `--ult` flag on each baker that reads the `map_a…` / `map_aboss0N` files (spec list) and writes `<name>_u.dat` (e.g. `forest_map_u.dat`, `arena_map_u.dat`, `cave_raft_u.dat`); same layout, walls, collision grids and props positions as the normal file. `map_load(int area)` opens the `_u` file when `is_ult()` and it exists, else the normal one; same for each arena loader.

- [ ] **Step 1: Add `--ult`** and render previews only (each baker's mock / preview path) → `shots/ult_map_<stage>.png` and `shots/ult_arena_<boss>.png`, normal vs Ultimate side by side.
- [ ] **Step 2: Send previews to the user and wait for approval.**
- [ ] **Step 3: After approval:** bake + install the `_u` files, loader changes.
- [ ] **Step 4: Verify:**
  - A screenshot per stage on diff 3 shows the Ultimate map; diff 2 shows the normal one.
  - A bot run on diff 3 (`--auto 120`, all 4 areas) logs no stuck / out-of-wall positions (same collision).
  - With a `_u` file removed, the stage falls back to normal.

### Task 6: Sil Dragon ice breath

**Files:**
- Modify: `src/game.c` (Dragon breath spawning, `HZ_FIRE` handling in `hazards_update` ~3600, hazard drawing), `src/config.h` (`CFG_ULT_FROST_SECS 2.0f`, `CFG_ULT_FROST_R 40.0f`, `CFG_ULT_FROST_MOVE` = `CFG_CHILL_MOVE`)

**Interfaces:**
- Consumes: `is_ult()`, existing chill (`CFG_CHILL_SECS` / `CFG_CHILL_MOVE` + its DR).
- Produces: hazard kind `HZ_FROST` (ground patch, `CFG_ULT_FROST_SECS` long, slows while inside); death text "ice breath".

- [ ] **Step 1: Baseline:** `RS_DIFF=3 RS_AREA=0 RS_ARENA=1 RS_HP=99999 --auto 60` with a new log `printf("DRAGON SHOT %s\n", ice ? "ice" : "fire")` → prints `fire` (fails).
- [ ] **Step 2: Implement:** on Ultimate the fan's shots are ice (blue shards / trail, ice particles on landing); a hit applies chill through the existing chill path; each landing adds `HZ_FROST`.
- [ ] **Step 3: Verify:**
  - Diff 3 prints `ice`; diff 2 prints `fire`.
  - A test with the player parked in a frost patch (`RS_STILL`) shows move speed back to normal ≤ `CFG_ULT_FROST_SECS` after the patch ends, and chill DR applies (log the chill seconds given per hit: they shrink on repeats as today).

### Task 7: Dal Ra Lie: leap over the raft + drifting mines

**Files:**
- Modify: `src/game.c` (`derolle_update` ~3537, mine e-shot update / draw ~8573, hazard for the landing lane), `src/config.h` (`CFG_DRL_LEAP_TELL 1.0f`, `CFG_DRL_MINE_DRIFT 40.0f` px/s, `CFG_DRL_MINE_BURST_N 6`)

**Interfaces:**
- Consumes: `is_ult()`, `hz_add`, `derolle_shot`.
- Produces: hazard kind `HZ_LANE_V` (vertical body-crash lane across the deck) or reuse of `HZ_BEAM` geometry rotated; log `printf("DRL LEAP\n")`, `printf("DRL MINE BURST\n")`.

- [ ] **Step 1: Baseline:** `RS_DIFF=3 RS_AREA=1 RS_ARENA=1 RS_HP=99999 --auto 90` → no `DRL LEAP` lines.
- [ ] **Step 2: Implement:** on Ultimate, state 3 becomes a leap: a shadow lane across the deck at his crossing line, `CFG_DRL_LEAP_TELL` s tell, crash damage `e->dmg` along it, sprite drawn lifted on an arc, then he is on the other side (state 0). Mines drift toward the player at `CFG_DRL_MINE_DRIFT` and on timeout fire `CFG_DRL_MINE_BURST_N` `derolle_shot`s in a ring at `e->dmg * 0.6f`.
- [ ] **Step 3: Verify:** diff 3 run logs `DRL LEAP` once per round and `DRL MINE BURST` lines; diff 2 logs none and still dives (existing behaviour); `tools/bossfight.sh "1"` fight length on diff 3 is reported to the user (no target, information only).

### Task 8: Vol Opt ver.2: electric prison + twin lasers

**Files:**
- Modify: `src/game.c` (`vo_update` ~3876, `vo_beams` ~3958, `vo_draw_over` ~4440, player movement clamp while caged), `src/config.h` (`CFG_VO_PRISON_TELL 1.0f`, `CFG_VO_PRISON_SECS 2.0f`, `CFG_VO_PRISON_HALF 70.0f`, `CFG_VO_PRISON_DMG 0.3f` per shock tick)

**Interfaces:**
- Consumes: `is_ult()`, `vo_dmg()`.
- Produces: log `printf("VO PRISON %s\n", caught ? "caught" : "escaped")`, `printf("VO TWIN LASERS\n")`.

- [ ] **Step 1: Baseline:** `RS_DIFF=3 RS_AREA=2 RS_ARENA=1 RS_HP=99999 --auto 150` → no `VO PRISON` lines.
- [ ] **Step 2: Implement:** at most once per face round: a square of half-size `CFG_VO_PRISON_HALF` around the player, `CFG_VO_PRISON_TELL` s glow, then if the player is inside: movement clamped to the square for `CFG_VO_PRISON_SECS`, shock ticks `vo_dmg() * CFG_VO_PRISON_DMG`; phase 2 on Ultimate: two lasers sweeping in opposite directions (same speed / escalation).
- [ ] **Step 3: Verify:**
  - Diff 3 logs both `caught` (bot standing still, `RS_STILL`) and `escaped` (normal bot) across seeds 1-3.
  - The clamp always releases after 2 s (log the release).
  - Diff 2 shows no prison and one laser.

### Task 9: Dark Falz phases 1-4 Ultimate tweaks

**Files:**
- Modify: `src/game.c` (Falz attacks ~4106-4300, ring / orb hazards, form drawing)

**Interfaces:**
- Consumes: `is_ult()`.
- Produces: on Ultimate, dark / quake rings radius ×1.25, homing orb lifetime ×2, afterimages (3 fading copies of the form sprite) while form 2 orbits / turns.

- [ ] **Step 1: Baseline:** add `printf("FZ RING r %.0f\n")` / `printf("FZ ORB life %.1f\n")`; `RS_DIFF=3 RS_AREA=3 RS_ARENA=1 RS_FZPHASE=3 RS_HP=99999 --auto 120` shows the normal values.
- [ ] **Step 2: Implement** the three tweaks.
- [ ] **Step 3: Verify:** diff 3 values = 1.25× / 2× of diff 2's; afterimages visible on a diff 3 screenshot (`tools/shot.sh ult_falz_p4` with `RS_FZPHASE=4`).

### Task 10: Falz form 3 sprites + glyph arena (PREVIEW GATE)

**Files:**
- Modify: `tools/sprites.js` (`FALZ_FORMS` ~1744: add `falz3`; plus the transformation frames), `tools/falzbake.js` (glyph circle: baked image `falz_arena_u.dat`, or code-drawn rings per the memory cut order)

**Interfaces:**
- Produces: sprites `en_falz3_<dir>_<frame>` per motion: wait, yubi (point), uptec, dwntec, lkiri, rkiri, jyousyou, kakou, dead; transformation `en_falz3op_0_<frame>` (`df3_op_` drives df2 body / base + df3 body / wing). Facings: 8 (or left / right pair if memory forces it — show both options in the preview). Models `df3_s_body.nj` + `df3_s_wing.nj` from `gsl_boss04.gsl/darkfalz_dat.bml`, merged at one origin as the existing forms do.

- [ ] **Step 1: Render previews:** form 3 in every motion (key frames), facings, size next to form 2; the glyph circle mock (see-through rainbow glyph rings over a dark void, rain) next to the user's reference images → `shots/ult_falz3_*.png`, `shots/ult_glyph_arena.png`.
- [ ] **Step 2: Send them to the user and wait for approval** (facing count and glyph look decided here).
- [ ] **Step 3: After approval:** bake + install into the `ruins_u` pack / `falz_arena_u.dat`.
- [ ] **Step 4: Verify:** the atlas log lists every `en_falz3_*` name; pack sizes are reported (input for Task 13's memory check).

### Task 11: Dark Falz phase 5

**Files:**
- Modify: `src/game.c` (enum `FZ_P1..FZ_WON` ~285 → add `FZ_P5` before `FZ_WON`; phase switch ~4188; form 2 death ~4280-4305; draw ~4325; HP bar), `src/config.h` (`CFG_FZ5_*`), `src/data.c` (form 3 HP entry if the bosses' HP live there)

**Interfaces:**
- Consumes: Task 10 sprites, `is_ult()`, `hz_add`, existing player Megid-curse visuals, existing Grants pillar visuals.
- Produces: `CFG_FZ5_HP`, `CFG_FZ5_GRANTS_CD 3.0f`, `CFG_FZ5_MEGID_CD 3.0f`, `CFG_FZ5_SLASH_EVERY 3` (a slash every 3rd attack), `CFG_FZ5_TELL 0.8f`, `CFG_FZ5_UP_SECS 1.5f`; `RS_FZPHASE=5` skip hook; log `FALZ phase 5` via the existing phase printf.

- [ ] **Step 1: Baseline:** `RS_DIFF=3 RS_AREA=3 RS_ARENA=1 RS_FZPHASE=4 RS_HP=99999 RS_BOSSHP=0.05 --auto 120` → ends at `FZ_WON` without phase 5.
- [ ] **Step 2: Implement:**
  - **Transition:** on Ultimate, form 2's death goes to a scripted transition (no attacks, player can move): the `falz3op` frames, then the arena crossfades to the glyph circle.
  - **Form 3 setup:** stands at the arena centre, faces the player, has its own HP bar.
  - **Attacks**, each starting with a `CFG_FZ5_TELL` pointing pose toward the player:
    - Grants: pillar marker under the player → pillar.
    - Megid: dark bolts at the player.
    - Arm slash every `CFG_FZ5_SLASH_EVERY`th attack: marked line toward the player → cut.
  - **Between rounds:** rise (cannot be hit, `CFG_FZ5_UP_SECS`) and sink.
  - **Death** → `FZ_WON`.
  - **Music:** keeps playing `falz2.adx` (no change).
  - **Other difficulties:** unchanged.
- [ ] **Step 3: Verify:**
  - Diff 3 logs `FALZ phase 5` then `FZ_WON`.
  - Diff 2 logs `FZ_WON` straight after phase 4.
  - `RS_FZPHASE=5` jumps there with no form-2 attacks or sprite left over and one HP bar (screenshot `ult_falz_p5`).
  - A 120 s `RS_HP=99999` run logs Grants, Megid and slash attacks each at least once.

### Task 12: Ultimate reward MAG colour, Records badge, save version

**Files:**
- Modify: `src/common.h` (`SaveData`: new field after the RSGE layout), `src/main.c` (save version RSGF + `_Static_assert` chain ~27-36, load of older versions), `src/menus.c` (MAG colour menu, Records), `src/game.c` (grant on an Ultimate clear), `tools/rssave.js` (knows RSGF)

**Interfaces:**
- Produces: `u8 ult_reward` in SaveData (bit 0 = Ultimate MAG colour unlocked); Records shows a "U" badge per class / stage from the existing `cleared` / `cleared_more` bit 3.

- [ ] **Step 1: Propose the colour** (name + RGB + where it sits in the colour list) to the user; **wait for approval**.
- [ ] **Step 2: Baseline:** `node tools/rssave.js show <a copy of an RSGE save>` works today; keep the copy for Step 4.
- [ ] **Step 3: Implement** the field, version, grant, menu entry (locked text: "Clear any stage on Ultimate"), Records badge.
- [ ] **Step 4: Verify:**
  - The old RSGE save loads with progress intact and the colour locked.
  - An autoplay Ultimate clear (`RS_DIFF=3 RS_ARENA=1 RS_BOSSHP=0.05 --save <tmp>`) unlocks it; `rssave.js show` prints the new field.
  - The Records screenshot shows the badge.
  - `RS_DIFF=2` clear does not unlock it.

### Task 13: Xbox memory, vertex budget, full build, patch notes

**Files:**
- Modify: `patchnotes.txt`; config / loader tweaks only if a check fails

- [ ] **Step 1: Run `tools/vstress.sh`** with Ultimate late waves + phase 5 → PASS.
- [ ] **Step 2: Build a test ISO** with `CFG_TEST_FZPHASE=5` + diff 3 (`tools/testiso.sh`); in xemu read the lowest free memory in the Falz room (the existing `g_rg_debug` memory check). If below 0.85 MB, apply the cut order from Global Constraints one step at a time and re-measure.
- [ ] **Step 3: Ask the user for the version number**, write the `patchnotes.txt` entry (player-facing list of all changes above).
- [ ] **Step 4: `./build.sh all`** + portable folder (`tools/portable.sh`); report what was tested (PC) and what is untested (xemu / hardware).
