# Ragol Survivors 0.9.8.3 - fixes and clarity (design, 2026-12-23)

Status: approved and built, released as 0.9.8.3 on 2026-12-23. Decisions made while building: REFINE_0983_NOTES.md.

## Why
Fix what the 0.9.8.2 review found: a save can be lost, two guns waste shots, and some attacks hit outside their warning.
Make boss fights and late crowds easier to read. Every run gets better; no new systems.

## Not part of this
- No achievements, no new stages or items, no stage or enemy balance changes beyond the two marked **[balance]**.
- No sprite baking. If something turns out to need it, you see a preview and decide first.

## Approaches considered
- A. Fixes only: smallest, but leaves the unreadable parts of boss fights and crowds.
- **B. Fixes and clarity: picked by you 2026-12-23.**
- C. B plus achievements: needs a new screen and new save data, better as its own release.

## Fixes

### 1. Saves can't be wiped any more
- A save is written to `save.tmp` first, then the old `save.dat` becomes `save.bak`, then `save.tmp` becomes `save.dat`.
  Losing power at any point leaves at least one whole save.
- On start: `save.dat`, else `save.tmp`, else `save.bak`. A file that can't be read is kept as `save.bad`, never overwritten.
  The same goes for a save made by a newer version.
- The title screen says so once: "Save damaged: backup restored", or "Save could not be read (kept as save.bad)".
- The save format stays the same, so 0.9.8.2 saves load as before.

### 2. Mechgun and H&S25 Justice fire every round [balance]
- Rounds speed up when the next burst would come too early, and no longer depend on the frame rate.
- Damage per round stays as it was. The trims planned here (evolved Mechgun x0.76, Justice x0.89) were measured on RAmar only and would
  have made both guns 11-24% weaker for the other classes; you chose to leave them out.
- Before, attack speed did almost nothing for these guns. Damage on a test crowd, compared with 0.9.8.2:

| Gun (Lv8) | Class | On its own | With 40% shorter cooldown |
|---|---|---|---|
| Mechgun | Hunters, Forces | same | same |
| Mechgun | RAmarl, RAcast, RAcaseal | same | +16% |
| Mechgun | RAmar | same | +40% |
| Evolved Mechgun | Hunters, Forces | same | +75% |
| Evolved Mechgun | RAmarl, RAcast, RAcaseal | +16% | +75% |
| Evolved Mechgun | RAmar | +33% | +100% |
| H&S25 Justice | Hunters, Forces | same | +29% |
| H&S25 Justice | RAmarl, RAcast, RAcaseal | same | +49% |
| H&S25 Justice | RAmar | +9% | +82% |

- So builds with a lot of gun cooldown get clearly stronger. Other guns already gain from cooldown this way.

### 3. Warnings show exactly what hits [balance]
- One rule for every round warning: the ring is drawn at the camera's tilt (height = 0.64 of the width), and only that area
  hits. Dark Falz's later phases already work this way.
- Applies to: Delsaber's landing, Dark Belra's smash, Hildebear's slam, falling debris, dragon fire, Dark Falz's shadow bursts,
  Ultimate Sil Dragon's frost patch. Widths stay the same.
- Outer and closing ring get the same shape, so they no longer cross.
- The drawn rings get taller and the hit area gets flatter: you need about a third less distance to dodge up or down, and the same
  as now to dodge sideways. Damage and timing don't change.
- Alternative: keep the full circle and draw it as one. Same difficulty as now, but it breaks the angled look.

### 4. Smaller fixes
- Unplugging the controller during a run opens the pause menu. On PC only if the controller was the last thing used.
- Damage graph: runs longer than 33:20 use wider time steps instead of piling everything into the last bar.

## Clarity

### 5. Hildebear's landing mark
A ring where it will land, shown for the whole leap (up to 0.8 s), same style as Delsaber's.

### 6. Slimmer boss bar
Name and health on one line: 22 px high instead of 40. It ends above the player's head at the top of De Rol Le's raft.
Same for Vol Opt, Dark Falz and the Darvants.

    now:   | De Rol Le                    |      after:   | De Rol Le  [===============] |
           | [==========================] |

### 7. Damage numbers
- Hits of the same colour on the same enemy within 0.25 s add up into one number. A crit in it keeps the crit ring.
- Megid curses and the damage you take always stay separate.
- If the screen is still full, the oldest number makes room for the new one.
- Late crowds with 4 builds: numbers never shown go from 2-48% to 0-2%, numbers on screen from 54-115 to 31-69 on average.

### 8. Ruins enemies against the dark floor
Three looks were shown: as it was, enemies a little brighter, and a calmer ground. You picked the calmer ground (it calms the walls and
the red growth too). Done while loading, without baking; CFG_RUINS_LOOK in config.h.

### 9. Texts
- Main menu: "Choose a class and descend to Ragol."
- Recipe Book: shorter hints ("Rare melee weapon", "Rare tech or trap") so nothing next to a tag is squeezed.
- Two more small ones I found: the title's "Y: demo" shows the right key on PC, and "Mylla & Youlla" no longer touches its card's edge.

## How it gets checked
- Saves: cut-off file, newer file, missing file, and the game stopped after each writing step.
- Guns: same 3-run crowd test, at 60 and 30 frames per second.
- Warnings: before/after pictures of each attack with the real hit area drawn over it.
- Whole game: text check, drawing-limit test, and the 4-stage bot run compared with 0.9.8.2.
- Not covered by me: a real Xbox. The ISO needs a run in xemu or on your console.

## Order
1. Copy the current source as a backup.
2. Fixes 1-4, then clarity 5-7 and 9, checked in a separate test exe.
3. Pictures of 3, 5, 6, 7 and the Ruins preview (8) for your OK.
4. Only then: patch notes, PC build, ISO and portable build as 0.9.8.3.

## For the builder
- Save: `save_store`, `save_write`, `save_load` (main.c), `pc_save_fopen` (pcpaths.c). Check that renaming works on the Xbox drive.
- Bursts: `use_weapon` cases and `update_weapons` (game.c, `aux_n` / `aux_t`): interval = min(base, cooldown x 0.9 / rounds), time carried over,
  several rounds per frame allowed. No damage trims.
- Warnings: one shared hit test with `VO_CP` (0.643). `ruins_telegraphs`, `hazards_draw`, `FX_RING`, `update_enemies`. The bot's own danger
  checks may stay round.
- Graph: `s_dmg_step` / `DMG_STEP`: when the 200 steps are full, join them in pairs and double the step length.
- Numbers: `num_add_ex` needs the enemy it belongs to; a slot reused by a new enemy must not continue the old number.
- Boss bar: three variants at the end of the HUD drawing. The Mylla & Youlla timer sits right above it, so it can't simply move up.
- The Xbox Makefile has no header dependencies: touch src/*.c after config.h changes.
