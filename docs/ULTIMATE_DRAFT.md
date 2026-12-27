# Ultimate mode overhaul — design (approved 2026-12-20)

## Intent

Ultimate is already the 4th difficulty (unlocked per class and per stage by clearing Very Hard). Today it only scales
enemy HP / damage / rewards (`CFG_DIFF_HP/DMG/REWARD` index 3) and shows the enemies' Ultimate names (`ult_name`).
The goal: players who beat Very Hard get a run that *feels like PSO's Ultimate* — the stages and bosses look like PSO
Ultimate, bosses fight differently, the run is longer, and Dark Falz has a final 5th phase in his 3rd form.

## Goals

1. **Longer run.** On Ultimate the boss portal opens at **18:00** (Forest, Cave, Mine) and **20:00** (Ruins), instead of
   15:00 (`CFG_RUN_TIME 900`). Other difficulties unchanged.
2. **PSO Ultimate look** for all four stages, the three boss arenas, the enemies and the bosses, taken from PSO's own
   Ultimate files (not recolours).
3. **Ultimate boss mechanics** for all four bosses (below).
4. **Dark Falz phase 5**: his 3rd form, in a transformed arena.
5. **Endgame extras** (approved): elites in the regular run, an Ultimate-only reward, an Ultimate clear badge in Records.

## Non-goals

- No retune of the existing difficulty numbers (difficulty was locked 2026-12-05 / 2026-12-09; ask before retuning).
  The clock's HP / damage growth per minute keeps running over the extra 3-5 minutes; that extra pressure is intended.
- No change to Normal / Hard / Very Hard, apart from code shared with Ultimate staying behaviour-identical there.
- No separate "Ultimate mode" switch: Ultimate stays difficulty index 3.

## Anti-goals

- Ultimate art must not cost memory on non-Ultimate runs (Xbox: 64 MB, past OOM issues — see the Xbox compat and
  vertex-overflow notes). Ultimate assets are loaded only for an Ultimate run.
- No new sprites or backgrounds baked into the game without the user's approval of previews first (standing rule).
- Phase 5 must not turn into a damage sponge or a screen of unreadable effects: every attack has a visible tell.

## Approaches considered

| Approach | Trade-off | Verdict |
|---|---|---|
| **Ultimate = difficulty 3, branches on `s_cfg.diff == 3`; Ultimate art from PSO's Ultimate files through the existing bake tools, as a separate asset set loaded only on Ultimate** | Reuses every pipeline; more bake work, extra asset files on the ISO | **Chosen** |
| A separate "Ultimate mode" toggle next to the difficulty list | Duplicates the existing Ultimate difficulty and its unlocks / records | Rejected |
| Recolour the current art at run time (palette / tint) | Cheap, no rebakes | Rejected: the user asked for PSO's look, and PSO ships the real Ultimate files |

## PSO source material (found 2026-12-20)

All under `dvd/` (`gslFile` / `bmlRead` in `tools/sprites.js` read them):

- **Ultimate stage maps**: `scene/map_aforest01/02*`, `map_acave01-03_*`, `map_amachine01-02_*`, `map_aancient01-03_*`
  (same layout as the normal `map_forest01…` files the bakers already read).
- **Ultimate boss arenas**: `scene/map_aboss01*` (Dragon), `map_aboss02*` (De Rol Le), `map_aboss03*` (Vol Opt).
  Dark Falz has no Ultimate arena file (phase 5 makes its own, below).
- **Ultimate enemy model packs** (`_a` / `_ap` bmls) in `gsl_aforest01/02`, `gsl_acave01-03`, `gsl_amachine01-02`,
  `gsl_aancient01-03`, e.g. `bm_ene_re8_b_beast_a.bml`, `bm_ene_lappy_ap.bml`, `bm_ene_bm5_wolf_a.bml`,
  `bm_ene_grass_a.bml`, `bm_ene_re2_flower_a.bml`, `bm_ene_bm1_shark_a.bml`, `bm_ene_dubchik_a.bml`,
  `bm_ene_gyaranzo_a.bml`, `bm_ene_me3_shinowa_a.bml`, `bm_ene_me1_mb_a.bml`, `bm_ene_re4_sorcerer_a.bml`,
  `bm_ene_re7_berura_a.bml`, `bm_ene_df3_dimedian_a.bml`. Enemies with no `_a` pack keep their normal sprite.
- **Ultimate bosses**: `gsl_aboss01.gsl/bm_boss1_dragon_a.bml` (Sil Dragon), `gsl_aboss02.gsl/bm_boss2_de_rol_le_a.bml`
  (Dal Ra Lie), `gsl_aboss03.gsl/bm_boss3_volopt_ap.bml` (Vol Opt ver.2).
- **Dark Falz 3rd form**: `gsl_boss04.gsl/darkfalz_dat.bml` (same list in `gsl_aboss04`): models `df3_s_body.nj`,
  `df3_s_wing.nj` (+ `df3_sl_*` variants); motions `wait_`, `df3_op_` (transformation, also drives df2 body/base),
  `yubi_` (finger point), `uptec_` / `dwntec_` (cast up / down), `lkiri_` / `rkiri_` (left / right slash), `laser_`,
  `jyousyou_` (rise), `kakou_` (sink), `damage_`, `dead_` / `df3dead_`.
- **PSO behaviour reference** (`_decomp/src/pso/boss/`): `darkfalz/TBoss4Type3.cpp` (form 3: cut, go up / down, homing,
  light magic = Grants, dark magic = Megid); Ultimate-only Falz tweaks: `TBoss4Zanzo.cpp` (afterimages while turning),
  `TObjDFJisin.cpp` (quake rings ×1.25 radius), `TObjDFHorming.cpp` (homing orb lifetime 150 → 300 frames);
  `dragon/TBoss1Dragon.cpp` (`start_freeze` on breath hits). De Rol Le / Vol Opt have no Ultimate-specific code in PSO.

## Design

### 1. Run length and endless

- New config: `CFG_RUN_TIME_ULT 1080.0f` (18:00) and `CFG_RUN_TIME_ULT_RUINS 1200.0f` (20:00). `RUN_TIME` becomes a
  function of difficulty + stage.
- ENDLESS+ (`CFG_ENDLESS2_START 1260`) on Ultimate starts **3 minutes after that run's portal time** (21:00 / 23:00),
  so Ruins keeps the same gap as today. Other difficulties keep 21:00.
- **Late waves (user 2026-12-20: "new late waves")**: today every stage's wave table (`s_<stage>_waves`, `data.c`)
  ends at 900 and the boss event sits at 900 (`{ 900, E_DRAGON, 1, EV_BOSS }`); past the last row `spawn_director`
  repeats the 720-900 wave. On Ultimate, each stage gets **Ultimate-only rows from 900 to its portal time**
  (900-1080, or 900-1200 on Ruins, e.g. two rows of 90 / 150 s) with a higher spawn rate than the 720-900 row and
  the stage's toughest enemy mixes, plus **one or two set-piece events per stage** in that window (existing kinds:
  `EV_RING`, `EV_WALL`, `EV_CROSS`, `EV_GARDEN`, `EV_PACK`, `EV_LINE`, `EV_SINGLE`), and the `EV_BOSS` event moves to
  the portal time. The existing rows (0-900) and every existing difficulty value stay untouched. The spawn cap stays
  at 300 unless `tools/vstress.sh` shows headroom (vertex budget). **The builder proposes the numbers and the user
  approves them before they are built** (difficulty is locked).
- Anything else keyed to 15:00 (e.g. the "clock after 15:00" behaviour from 0.9.2, enrage timers, unlock / records
  logic that assumes 900 s) follows the run's portal time instead. Builder: audit every use of `RUN_TIME` / 900.

### 2. Ultimate look

- **Stages**: each stage baker (`forestmap2.js`/`forestmap.js`, `cavemap.js`, `minemap.js`, `ruinsmap.js`, plus props
  in `sprites.js`) gets an Ultimate pass reading the `map_a…` textures / models, keeping the **same layout, walls and
  collision** as the normal stage (only the look changes). Output: separate files (e.g. `forest_map_u.dat`), loaded
  instead of the normal one on Ultimate (`gfx.c` map loader, ~line 1386).
- **Boss arenas**: `arenabake.js` (Dragon) → `map_aboss01`; `raftbake.js` (De Rol Le raft / water) → `map_aboss02`;
  `volbake.js` (Vol Opt room) → `map_aboss03`. Same geometry, Ultimate textures.
- **Enemies**: `sprites.js` ENEMIES rows get an optional Ultimate source (gsl + `_a` bml). Ultimate sprites go into a
  separate pack (the existing split-pack mechanism, `tools/spritesplit.js` / `gfx.c` sprite packs) loaded only on
  Ultimate; the game picks the Ultimate sprite when `diff == 3` and one exists, else the normal one.
- **Bosses**: Sil Dragon, Dal Ra Lie, Vol Opt ver.2 sprites from the Ultimate packs, same framing / sizes as today.
- **Pixel density rule** (1 texel ≤ 1 px, see the pixel-density note) and the PSO texture rules already used by the
  bakers apply unchanged.
- **Preview gate**: before installing any rebaked asset, show the user before / after previews per stage, arena,
  enemy sheet and boss, and wait for approval.

### 3. Boss mechanics on Ultimate

**Sil Dragon (Forest)**
- The fire fan becomes **ice**: icy blue shards and trail instead of fire (`HZ_FIRE` gets an ice variant).
- A shard hit **chills** you (existing chill: `CFG_CHILL_SECS` / `CFG_CHILL_MOVE`, with the existing freeze / chill DR).
- Each landing leaves a short **frost patch** (≈2 s) that slows you while you stand in it.
- Dive / timing / damage unchanged.

**Dal Ra Lie (Cave, raft)** — `derolle_update`
- **Leap over the raft** replaces the dive under it (state 3): a long shadow lane across the deck marks where his body
  lands; ≈1 s tell, then a crash along the lane (`HZ_JUNK`-style damage, lane shaped), then he is on the other side.
  He arcs over the deck visually (sprite lifted + shadow).
- **Drifting mines**: his mines drift slowly toward you; when one times out it bursts into a small ring of photon
  bullets (`derolle_shot`) instead of fizzling.

**Vol Opt ver.2 (Mine)** — `vo_update`
- **Electric prison** (phase 1, face round): a glowing square outline appears around you; after a tell (~1 s) it
  becomes a cage. Inside when it closes = trapped and shocked for ≈2 s (movement blocked by the cage walls). Leave the
  square before it closes to avoid it. Not more often than once per face round.
- **Twin lasers** (phase 2): two floor lasers sweep in opposite directions and cross (instead of one), leaving a gap
  to find. Escalation (`CFG_VO_ESCALATE_SECS`) still applies.

**Dark Falz (Ruins) — phases 1-4 on Ultimate** (from PSO's Ultimate code)
- Afterimages trail him when he turns (forms that move).
- His shockwave / dark rings are **×1.25** wider.
- Homing orbs live **twice** as long.
- Darvants already show as "Ultimate Darvants".

### 4. Dark Falz phase 5 (Ultimate only)

- New phase `FZ_P5` between `FZ_P4` and `FZ_WON`, only when `diff == 3`. On other difficulties form 2's death still
  wins the fight.
- **Transition** (scripted, like the existing 2-4 s transitions: you can move, nothing attacks): form 2 plays
  `df3_op_` (transformation into the 3rd form); the arena transforms: the ground fades into a **see-through rainbow glyph
  circle** (concentric glyph rings, slowly rotating, rainbow tint, see-through to a dark void with faint rain), as in
  the user's reference images (Falz floating over a glowing glyph ring). The arena's size and walls stay the same.
- **Dark Falz form 3** floats in the **middle** of the circle, facing the player (needs facings — the existing Falz
  forms have one facing only; form 3 points at the player, so it needs at least 8 facings or a left / right pair, to be
  settled at preview time). Own HP bar like form 2.
- **Attacks** (each with a tell):
  - **Grants**: points at you (`yubi_` / `uptec_`) → a holy pillar marker under you → light pillar lands (≈0.8 s tell).
  - **Megid**: points at you (`dwntec_`) → dark bolts fly at you (Megid-style, may curse like the player's Megid
    curse visuals; damage only, no stat curse unless the builder finds an existing player debuff that fits).
  - **Arm slash** (less often): `lkiri_` / `rkiri_` → a marked slash line / arc from him toward you, then the cut.
  - **Rise / sink** (`jyousyou_` / `kakou_`) between attack rounds: while up he cannot be hit (brief), signalled.
- Death: `dead_` / `df3dead_`, then the normal win flow (`FZ_WON`).
- New config block `CFG_FZ5_*` (HP, cooldowns, damage multipliers, tells), initial values set by the builder in line
  with form 2's; tuning is a user playtest step.
- New music optional: reuse `falz2.adx` unless the user picks otherwise.

### 5. Endgame extras (approved)

- **Elites in the regular run**: on Ultimate, elites (`CFG_ELITE_*`, today endless-only) start spawning from **12:00**
  in the regular run, at the endless rate `CFG_ELITE_SECS`. Own knob `CFG_ULT_ELITE_START 720`.
- **Ultimate-only reward**: a MAG colour only obtainable by clearing Ultimate (any stage). Which colour / where it
  shows in the MAG colour menu: builder proposes, user approves. Needs a save field (new save version after RSGE,
  following the existing `_Static_assert` layout chain in `main.c`).
- **Ultimate clear badge in Records**: per class / stage, a visible Ultimate-cleared mark. Uses the existing
  per-difficulty cleared bits (`cleared` / `cleared_more`, bit 3); check what Records shows today first.

## Constraints

- Xbox memory: Ultimate packs loaded only on Ultimate runs; check the lowest-free-memory figure in the Falz fight
  (was 0.85 MB at room load) with phase 5 + the glyph arena; run `tools/vstress.sh` (vertex budget gate).
- PC and Xbox builds both (`build.sh all`), GPU renderer default + CPU fallback.
- Save compatibility: older saves load (new version appended, as with RSG5 … RSGE).
- Patch notes entry + version bump per build (`patchnotes.txt`; next would be 0.9.8 / 1.0 — user's call).

## Decided by the user

- Portal 18:00, 20:00 on Ruins, Ultimate only.
- PSO's real Ultimate look for stages and bosses.
- New Ultimate attacks for **both** De Rol Le and Vol Opt (beyond PSO, which only changes their look) — the ones above.
- Dark Falz phase 5 = 3rd form, rainbow glyph arena, Falz in the middle, points his arm to cast Grants and Megid,
  sometimes slashes.
- Previews must be approved before any sprite / background rebake is installed.
- New Ultimate-only late waves + events from 15:00 to the portal (numbers approved by the user before building).
- Endgame extras: elites from 12:00, Ultimate-only reward, Ultimate clear badge.

## My calls (correctable)

- ENDLESS+ 3 min after the portal on Ultimate; clock growth left running.
- Ice frost patch ≈2 s; prison trap ≈2 s; tells ≈0.8-1 s.
- MAG colour as the Ultimate reward.
- Phase 5 reuses `falz2.adx`.
- **If the Xbox Falz fight runs out of memory, cut in this order** (not yet confirmed by the user):
  1. unload the Ultimate enemy sprite pack on entering the Falz room (nothing visible is lost);
  2. draw the glyph circle as rings in code instead of a baked image;
  3. fewer facings for form 3 (a left / right pair instead of 8);
  4. last resort: lower-resolution form 3 frames (breaks the pixel-density rule; ask first).

## Left to the builder

- Exact bake parameters, file names, pack split, sprite sizes (match today's).
- Phase 5 HP / cooldown first values (tuned later by playtest).
- Facing count for form 3 (show options at preview time).
- How the glyph circle is drawn (baked image vs drawn rings) within the memory / vertex budget.
