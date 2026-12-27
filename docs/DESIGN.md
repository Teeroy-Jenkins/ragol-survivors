# Ragol Survivors (homebrew) — design

A survivors-like ("bullet heaven") for the original Xbox, themed on Phantasy Star Online.
You pick a PSO class, walk with one stick, your weapons and techniques fire on their own,
and you survive 15 minutes on Ragol, then beat the area boss.

Everything here is a first pass: change any number or name freely (all tunables live in `src/data.c`).

## Run flow
Title → Pioneer 2 (meta menu) → pick class → pick Section ID → pick area/difficulty → run → results → Pioneer 2.

- A run lasts **15:00**. At 15:00 PSO's **boss warp** (Forest 2's model: a square slab, a frame floating over it, red laser
  rings rising between them) opens just **out of view**, roughly ahead of you (an edge arrow points to it), so it never pops
  in on screen. From then until the boss lands, **the timer stands still and no new enemies spawn** (the ones already out
  stay); the clock resumes when the boss arrives (Dark Falz: when his fight starts), stops once it is beaten and goes on when you leave the arena (0.9.9.2), and spawning resumes when endless begins.
  Stepping in warps you into the **boss arena**: a walled copy of the area's boss room (Forest: PSO's Dragon room),
  a round pit 1080 px across (radius 540, cliff face along the far half like PSO's crater), where the boss lands. Killing it clears the area (the run
  counts as cleared from then on) and opens a second portal in the middle: step in to return to where you left and
  keep going in **endless** mode, or Start > End run to finish. Endless (VS's "after the Reaper"): the waves come
  back harder (+12% spawn rate, +15 cap, enemy HP +15% and damage +6% per minute, Hildebears join after 3 min),
  an event every 45 s, and a tougher Dragon in the field every 5 minutes (its own red box + trimate).
- Each run starts at **Lv1** with only the class's starting weapon.
- **EXP** comes from photon chips dropped by enemies. Each level-up offers **3 choices**
  (4 with high LCK): a new weapon/technique/trap, a level for one you have, or a unit.
  Each choice is tagged **NEW!** or **UPGRADE LvA > B** (yellow MAX at Lv8) and says what the level adds
  ("+1 stab, damage +22%"). Under the cards, the highlighted choice's **recipes** are drawn as icon equations
  (Saber + Power unit = DB's Saber), held parts ticked green, parts never picked up shown as ???. The panel fits its
  rows exactly (3 at most, Left/Right scrolls more) and is hidden when the offer has no recipe. A card whose
  pick pairs with something you hold shows a small badge of the rare it leads to (VS-style).
  Pips show the level you have and the one the choice gives. **Y = Reroll**, **X = Banish** (the highlighted offer never comes back this run;
  new items and units only, not ones you hold; 0.9.9.1),
  **B = Skip** (+18 meseta), VS-style; each is unlocked by the equipped MAG's level (see MAGs) and its prompt is
  hidden until then, and grey while it can do nothing (Banish on a held item, Reroll with nothing else to draw).
- **Tier colors** follow PSO's item colors by power: white (Lv1-4), green (past half way), yellow (max level),
  red (rare evolution / combo). Names, every icon's rim (weapons, techniques, traps, gear, units: `tools/icons.js` bakes
  one icon per tier) and the HUD palette slot borders all use them, on the HUD, level-up, red box, pause, recipes and
  results screens. Recipe parts show in the max tier (they need Lv8), results red.
- Up to **6 weapons/techniques**, **one armor**, **one barrier** and **4 units** per run. Weapons, armor and barrier go to **Lv8**, units to Lv5.
  The HUD palette's second row shows the barrier (first cell), the armor (second cell), then the 4 unit slots.
- **Armor (flat damage reduction) only comes from the armor and barrier you wear** (no unit, material or Section ID gives it).
- **Meseta** drops from enemies. It is kept after the run (even on death) and spent in Pioneer 2.
- Death ends the run; you keep the meseta you picked up.

## Controls (Xbox pad)
| Input | Action |
|---|---|
| Left stick / D-pad | Move |
| A (or R trigger) | Photon Blast (when the mag gauge is full) |
| START | Pause |
| A / B | Menu confirm / back |
| Y (title) | Demo run played by the bot (also after 40 s idle); any button ends it |

On the PC test build: arrows/WASD move, Space = Photon Blast, Enter = confirm, Esc = back/pause.

## Classes (all 12 Xbox Ep I&II classes)
Stats are relative (100 = average), tuned 2026-12-05 so the autoplay bot clears Normal Forest ~50% with every class
(`tools/winrate.sh 24 401 22`: 140/288, each class 42-58%). PSO rules kept: **androids (CAST/CASEAL) can't use
techniques but get traps**; Forces get the strongest techniques; newmans have more TP (= tech power).
**Class roles** (PSO's three classes): Hunters get +15% melee weapon area, Rangers' guns fire 15% faster,
Forces deal +15% with techniques (`role_bonus` / `role_kind` in data.c, area and cooldown in recompute()); level-up offers lean toward the role's own kind.
Every class starts with a different item and holds a different weapon model in its sprite (Forces hold a
wand / rod / cane / Psycho Wand for their starting technique).

Stats live in `g_classes` (data.c). Each class has one signature mechanic (rework 2026-12-10c, user-tuned):

| Class | Start | Signature | Effect |
|---|---|---|---|
| HUmar | Saber | Combo Finisher | every 3rd swing of each melee weapon hits x1.8 |
| HUnewearl | Slicer | Spellblade | each melee hit cuts technique cooldowns by 0.05 s (at most 0.5 s per second) |
| HUcast | Sword | Heavy Frame | armor +50%; under 35% HP melee +35% (red glow) |
| HUcaseal | Dagger | Assassin | +10% crit chance, crits x2.5 instead of x2 |
| RAmar | Handgun | Gunslinger | +1 projectile on guns |
| RAmarl | Shot | Field Medic | starts with Resta, each Resta: guns +5% for 3 s (monomates normal since 0.7.91) |
| RAcast | Rifle | Sniper | guns pierce +1, gun hits +1% per 50 px to the foe (max +10%) |
| RAcaseal | Mechgun | Gambler | +10% luck, +1 Reroll and +1 Banish per run |
| FOmar | Foie | Overload | every 10th technique cast (not Resta) fires twice |
| FOmarl | Barta | Shifta / Deband | Resta heals +20% and gives 3 s of +10% damage dealt, -10% taken |
| FOnewm | Zonde | Elemental Flow | each element (fire / ice / lightning / light / dark) a technique hits with: +2% technique area for 1 s (max +10%) |
| FOnewearl | Gifoie | Glass Cannon | techniques +15%; max HP 72 (lowest of all) |

## Weapons, techniques, traps (each Lv1–8)
Weapons scale with ATP, techniques with MST, traps with ATP.

| Name | Type | Behaviour |
|---|---|---|
| Saber | Weapon | Arc slash at the nearest enemy in reach (else where you face); Lv4+ also slashes behind |
| Sword | Weapon | Slow, huge 180° cleave |
| Dagger | Weapon | Fast twin stabs at the nearest enemies |
| Partisan | Weapon | Long piercing thrust at the nearest enemy in reach (else where you face) |
| Slicer | Weapon | Boomerang disc that pierces and comes back |
| Handgun | Weapon | Bullets at the nearest enemies (+1 shot at Lv4 and Lv8; 13 dmg / 0.62 s since the 2026-12-05 nerf) |
| Rifle | Weapon | Long piercing shot where you face |
| Mechgun | Weapon | 3-round bursts at the nearest enemy |
| Shot | Weapon | Shotgun spread where you face |
| Foie | Technique | Volley of fireballs at the closest enemy, one more per level; Lv.30: a second volley (0.9.8.4) |
| Gifoie | Technique | Fire orbs circling you |
| Rafoie | Technique | Big explosions on random enemies |
| Barta | Technique | Ice line at the nearest enemy in reach (else where you face); can freeze |
| Rabarta | Technique | Ice nova around you; can freeze |
| Zonde | Technique | Lightning on the nearest enemies, a red box runner within 300 px first (`CFG_ZONDE_RUNNER`); strikes of one cast don't overlap |
| Gizonde | Technique | Chain lightning that jumps between enemies |
| Grants | Technique | Holy pillar on the toughest enemy on screen |
| Megid | Technique | Dark bolt; chance to kill non-bosses outright |
| Resta | Technique | Heals you every few seconds; part of the overheal becomes a shield (see "The shield") |
| Damage Trap | Trap (androids) | Floating mine set where you stand, big explosion when an enemy comes close |
| Freeze Trap | Trap (androids) | Freezes everything in its radius for 2 s |
| Confuse Trap | Trap (androids) | Enemies wander and take +50% damage |

Traps stand in for techniques on androids (tuned 2026-12-05 to the ~50% bot clear target): +1 mine at Lv4 and Lv8 (fanned out sideways),
and their rares add Freeze Trap+ = frozen enemies take +30%, Confuse Trap+ = confusion lasts 8 s.
They look like PSO's trap: a diamond floating at head height, spinning, with a glowing core and band in the
trap's color - red Damage, blue Freeze, yellow Confuse (drawn in code, `draw_trap`; PSO's own trap mesh in
bm_o_mine.bml is a flat four-spiked plate that does not read at sprite size).

## Units (passives, Lv1–5)
| Unit | Effect per level |
|---|---|
| Power | +10% weapon/trap damage |
| Mind | +10% technique damage, +5% technique area |
| Arms | -7% cooldowns |
| Legs | +8% move speed |
| HP | +20 max HP |
| Ability | +8% EXP gain |
| Luck | +5% crit, more rare drops (level-ups always offer 3 choices) |
| Mag Booster | +25% pickup radius, +5% Photon Blast charge |

## Armors and barriers (one of each per run, Lv1-8)
Offered on level-ups like weapons until you wear one; after that only yours is offered (to level it). Armor = the
item's base + 0.5 per level (armors) / + 0.25 per level (barriers). Each has its own effect and a rare evolution
(Lv8 + unit + red box, like weapons).
| Item | Slot | Effect | Rare (unit) | Rare adds |
|---|---|---|---|---|
| Shock Frame | Armor | Shock around you when hit (0.8 s cooldown) | Electro Frame (Power) | Also shocks on its own every 3 s |
| Psy Armor | Armor | +12.5% knockback on every hit per level (0.9.2; was PB charge) | Spirit Garment (Mag Booster) | Knockback stays x2 (capped); each PB heals 25% |
| Cross Armor | Armor | +2% dodge per level; a dodge gives a 0.8 s speed burst | Sense Plate (Legs) | +8% dodge; each dodge slashes all around |
| Brave Armor | Armor | +3% damage per level while above 50% HP | DB's Armor (Luck) | Bonus x1.5 at any HP, +10% crit |
| Barrier | Barrier | A bubble blocks one hit (recharge 14 s, -0.9 s per level) | Kasami Bracer (Arms) | Recharges 40% faster; popping it blasts foes back, 1.2 s safe |
| Flame Barrier | Barrier | Bursts when a foe comes close: singes and pushes all in the ring, then recharges (4 s at Lv1, 0.8 s at Lv8) | Red Ring (HP) | Bigger ring, push x1.4 |
| Freeze Barrier | Barrier | Freezes foes near you when hit (2.5 s cooldown) | Standstill Shield (Ability) | Also a freezing pulse every 5 s |
| Regenerate Gear | Barrier | Regenerates 0.12 HP/s per level | Safety Heart (HP) | Regen x2, x3 below 30% HP |
| Sacred Cloth | Armor | A kill gives 1% of max HP as shield, at most once per 0.5 s; levels raise the shield limit | Morning Prayer (Technique) | 2% per kill, limit 50% |

### The shield
Takes hits before your HP. Resta, Snow Queen and Sacred Cloth fill the same one (`shield_add`, `shield_max`): Resta turns
18% (Lv1) .. 50% (Lv.30) of its overheal into it. Limit, share of max HP: 10% at Lv1, 35% at Lv8, 50% at the highest
evolution; the strongest source counts. When it breaks nothing fills it for 3 s (`CFG_SHIELD_BREAK_SECS`), shown by a plate
under the status window. Not to be mixed up with the Barrier item's bubble, which has its own recharge.

## Combo rares (VS unions)
Two items at **Lv8** (evolved or not) + a red box fuse into one combo rare: it takes the first item's slot, the
second slot is freed, and both parts leave the level-up pool. No unit needed. Their shots use the parts' looks.
| Parts | Combo |
|---|---|
| Saber + Rifle | Lavis Cannon (all-round slash + photon cannon both ways) |
| Dagger + Slicer | Blade Dance (5 stabs, discs every other dance, crits) |
| Sword + Partisan | Vjaya (cleave + fan of 5 thrusts) |
| Handgun + Mechgun | H&S25 Justice (bursts of 8 rounds, each at a different foe) |
| Shot + Bazooka | Baranz Launcher (spread of exploding shells) |
| Foie + Rafoie | Psycho Wand (two volleys of bursting fireballs + Rafoie blasts; was Fire Scepter: Agni) |
| Barta + Rabarta | Ice Staff: Dagon (4 turning ice lines + frost nova) |
| Zonde + Gizonde | Storm Wand: Indra (strikes that chain to 4 more foes; picks targets like Zonde) |
| Grants + Megid | Soul Banish (pillars + dark bolts, may kill outright) |
| Freeze Trap + Confuse Trap | Frost Chaos Mine (mines that freeze and confuse) |

## Red boxes
**How many.** Until 15:00 they follow a plan (`redbox_pacer`, `CFG_REDBOX_*`): 12 boxes from 1:00 to 8:00 (Mine and Ruins 14), then
4 / 4 / 5 / 6 by 15:00 (Forest / Cave / Mine / Ruins), a little more with Luck. Every box that drops counts, from any foe. Behind the plan, the
stage's runner (Al Rappy, Pouilly Slime, Sinow Gold, La Dimenian) comes, at most two near you. One that gets away takes its box with it, unless
another one comes for it: 15% of the time if you chased it (2 s, `CFG_REDBOX_CHASE_SECS`), 60% if not (`CFG_REDBOX_AGAIN`, `_AGAIN_IDLE`).
So the plan is the most a run gives. Runners gain HP with the clock like every enemy, and Sinow Gold blinks less and less often. After 15:00 runners are luck again (2%), and elites bring boxes.
`tools/redboxtest.js` measures the boxes per run.

When an evolution or combo is ready, the box asks what to make: **each ready evolution and combo** (shown as its
icon equation) or **1-3 random levels** (last in the list, which scrolls past 4 tall or 5 short cards; rolled after you pick it: 20 / 50 / 30% without Luck, `CFG_REDBOX_LV2` / `_LV3`); **B** skips (+18 meseta, the rare waits for the
next box; only when Skip is unlocked, shown as a prompt under the window). With nothing ready it goes straight to **1-3 levels spread over what you already
hold** (weapons, armor, barrier, units; one item can get several, never past its max, never new items): shown first,
**A** takes them, **Y** re-rolls (rare rerolls, unlocked by the MAG, separate from the level-up rerolls); all maxed =
the maxed reward (meseta + HP, no window).

## Recipe Book
Main menu > **Recipes** and Pause > **Recipes** (Left/Right: "This run" / "All found"). Shared by every character
(save RSG5: `seen_items`, `seen_units`, `made`). A recipe is listed once any of its parts was picked up in some
run; the other parts and the result stay **???** until every part was picked up once. Level-ups use the same rule,
with the offered item counted as seen. Tags: EVOLVE / COMBO, READY (this run's next red
box can make it). "Found n / total" counts fully revealed recipes; the main menu entry shows NEW after a run revealed
one, and the results screen says how many. The list is built from the item tables (`recipes_init` in recipes.c:
`ItemDef.evo_unit` + `g_combos`), so a new item or combo needs only its table entry.

## Split stats (for itemizing)
`Player.dmg_k / cd_k / area_k[kind]` hold the final damage, cooldown and area multipliers per item kind (melee,
gun, technique, trap, armor, barrier), and each Photon Blast has its own base gauge rate (`PBDef.charge`, all 1.0)
plus a per-PB boost (`Player.pb_boost`). Today's values equal the old shared stats; new units / gear can target one kind
or one PB in `recompute()`.

## Rare evolutions (PSO rares)
A **Lv8** weapon + the listed unit, then open a **red box** (bosses and rare enemies drop them; rare-drop
chime): it becomes the rare version, stronger with an extra effect. The red box screen names each rare
("was Saber"), says what it adds, and the shared bonus: x1.5 damage, +20% area, -15% cooldown.

| Base + unit | Rare |
|---|---|
| Saber + Power | DB's Saber (slashes all around) |
| Sword + Ability | Flowen's Sword (shockwaves) |
| Dagger + Legs | Ripper (bleed crits) |
| Partisan + Arms | Gae Bolg (three thrusts) |
| Slicer + Luck | Slicer of Assassin (more discs, crits) |
| Handgun + Arms | Varista (+1 shot, +1 pierce) |
| Rifle + Mag Booster | Frozen Shooter (freezes) |
| Mechgun + Power | Yasminkov 9000M |
| Shot + Luck | Spread Needle (wide, pierce) |
| Techniques + Mind | "Lv.30" versions (bigger, faster) |

## MAGs and the Photon Blast
Main menu > **MAG**: six MAGs shared by every character, one per Photon Blast; one is equipped (A). The
equipped MAG earns 2.9x the EXP you pick up in a run, kept on the MAG when the run ends (also on death or quit; demo
runs never count). Level L to L+1 costs 150 x L EXP (Lv200 = 2,985,000). A full clear earns it ~75k (bot clears: ~26k picked up), so about 40 clears.
Stat points add up to the MAG's level, split by its ratio (data.c `g_mags`); each point = +0.12%:
POW melee damage, DEX gun damage (+0.05% crit), MIND technique damage (androids: trap damage),
DEF less damage taken. The MAG floats behind your right shoulder in a run, pairs over both shoulders, wings and
consoles at your back (src/mag_place.h, generated by tools/sprites.js from PSO's data, mirrored to the right and
lowered: MAG_MIRROR / MAG_DROP).

| PB | DEF / POW / DEX / MIND | Lv1 | Lv10 (learns the PB) | Lv35 | Lv100 (final) |
|---|---|---|---|---|---|
| Farlla | 55 / 5 / 10 / 30 | Mag (green) | Varuna | Ila | Sato |
| Estlla | 10 / 30 / 55 / 5 | Mag (yellow) | Kalki | Yaksa | Soniti |
| Golla | 40 / 40 / 15 / 5 | Mag (orange) | Varuna | Rudra | Bhirava |
| Pilla | 10 / 55 / 30 / 5 | Mag (red) | Kalki | Marutah | Pitri |
| Leilla | 30 / 5 / 10 / 55 | Mag (cyan) | Vritra | Apsaras | Savitri |
| Mylla & Youlla | 10 / 5 / 35 / 50 | Mag (purple) | Vritra | Kama | Rati |

**Run options (0.9.8.4).** The level the equipped MAG has when a run starts gives its level-up rerolls, red box rerolls,
banishes and Skip (`CFG_MAG_UNLOCKS` in config.h, `mag_unlock` in data.c; at most 4 each, RAcaseal's +1 / +1 on top).
Skip comes at Lv10, the first reroll at Lv20 and the 4th banish at Lv180 for every MAG; the order between differs:

| MAG | Reroll | Rare reroll | Banish |
|---|---|---|---|
| Farlla | 20, 50, 95, 155 | 65, 110, 140, 170 | 35, 80, 125, 180 |
| Estlla | 20, 35, 80, 125 | 65, 110, 140, 170 | 50, 95, 155, 180 |
| Golla | 20, 35, 80, 125 | 50, 95, 140, 170 | 65, 110, 155, 180 |
| Pilla | 20, 65, 95, 125 | 50, 110, 140, 170 | 35, 80, 155, 180 |
| Leilla | 20, 50, 95, 140 | 35, 80, 125, 170 | 65, 110, 155, 180 |
| Mylla & Youlla | 20, 65, 95, 155 | 35, 80, 125, 170 | 50, 110, 140, 180 |

The MAG menu's Details page (X, C on PC) shows them with the evolutions and the MAG's records (`MagRec` in the save).

Below Lv10 there is no Photon Blast (HUD shows "MAG Lv10"). Sprites: tools/sprites.js
`MAG_FORMS` (PSO models, ItemModel.afs 199 + PMT type; the plain Mag tinted with PSO's mag colors).

The gauge fills with time (`CFG_PB_FILL_SECS`, faster with your level and Mag Booster) and stands still while the clock does.
Press **A** when full.
| PB | Effect |
|---|---|
| Farlla | Three rings of fire roll out around you (0.9.8.4) |
| Estlla | 24 homing missiles |
| Golla | Shockwave over the whole screen + knockback, then 12 lightning bolts on the toughest foes (0.9.8.4) |
| Pilla | Very strong blast close around you, then pillars of light winding outward (0.9.8.4) |
| Leilla | Full heal |
| Mylla & Youlla | Damage x2.5, defense x1.5 for 4 s |

## Section IDs
Picked before each run. Each gives a small perk, and its level-up offers lean toward its item family
(like PSO's drop tendencies; class locks still apply). Androids on a Force ID play as Yellowboze.
| ID | Focus | Leans toward | Perk |
|---|---|---|---|
| Viridia | Hunter: reach | Partisan, Katana, Sword | melee area +10% |
| Skyly | Hunter: precision | Saber, Sword, Katana | melee crit chance +8% |
| Oran | Hunter: speed | Dagger, Twin Swords, Slicer | move +5%, melee cooldown -5% |
| Greenill | Ranger: piercing | Rifle, Launcher, Handgun | guns pierce +1 |
| Purplenum | Ranger: fire rate | Mechgun, Handgun, Shot | gun cooldown -8% |
| Redria | Ranger: heavy | Bazooka, Shot, Launcher | gun area +15%, +10 max HP |
| Bluefull | Force: ice + lightning | Barta, Gibarta, Gizonde | freeze chance +10%, techniques +5% |
| Pinkal | Force: support | Resta, Rabarta, Grants | Resta +25%, Grants +10% |
| Whitill | Force: fire + dark | Gifoie, Rafoie, Megid | technique area +8% |
| Yellowboze | jack of all trades | one weapon, gun and technique (androids: trap) rolled each run | meseta +25%, all item damage +3% |

## The Forest field
The field is one 2560 px tile repeated forever (`tools/forestmap.js` -> `assets/forest_map.dat`). A winding dirt
path makes a closed loop in each tile; four connector paths leave it and meet the tile edges at their midpoints, so
the tiles join into one path network. A run starts on the loop. PSO Forest scenery stands off the paths (the Forest
tank, the monument, a container, Forest 2's mossy rock pillars, boulders), with clearings left open for fights and
at least 70 px between props. Each prop's footprint ellipse (`src/props.h`) blocks you and the walking enemies,
which slide around it; flyers (Mothmant), bosses and all shots pass over. A prop you stand behind turns
see-through. Crates never spawn on a path or in scenery; the boss warp and telepipe warps keep clear of it.

## Areas and enemies
All four areas are in, each with its own boss arena.
| Area | Enemies | Boss |
|---|---|---|
| Forest | Booma, Gobooma, Gigobooma, Rag Rappy, Al Rappy (rare), Monest + Mothmant, Savage Wolf, Barbarous Wolf, Hildebear, Hildeblue (rare) | Dragon |
| Caves | Evil Shark, Pal Shark, Poison Lily, Nano Dragon, Pan Arms, Grass Assassin | De Rol Le |
| Mines | Gillchic, Dubchic, Canadine, Canane, Sinow Beat, Garanz | Vol Opt |
| Ruins | Dimenian, Claw, Bulclaw, Delsaber, Dark Gunner, Chaos Sorcerer, Dark Belra | Dark Falz |

Rappies are always the plain yellow Rag Rappy (rare: Al Rappy); no holiday skins.

**No one-hit kills:** nothing may kill a character from full HP in one hit. `hurt()` limits every hit, from any enemy or boss and for every
class, to `CFG_HIT_MAX` (90%) of max HP. A boss attack does `CFG_ATK_*` x the boss's base damage x `CFG_DIFF_BOSS_DMG`.

## Sound
- Music is PSO's own, streamed from the disc's CRI ADX files (`assets/*.adx`, looped at the files' loop points):
  title theme, Pioneer 2 (CITY) in the menus, Forest (battle version) during the run, the Dragon theme for the boss.
- Effects are synthesized at start-up (hits, kills, gem chime that rises in pitch on pickup streaks, level-up
  arpeggio, rare-drop bells for red boxes, weapon/technique sounds, Photon Blast, boss warning siren).
- On Xbox the mix plays through an MCPX APU voice, so the console / xemu master volume applies on top of
  the in-game Music and Sound effects levels (AC97 fallback if the APU voice does not run).
- Music is resampled from the ADX rate to 48 kHz with cubic (Catmull-Rom) interpolation.

## Spawning
Each wave has a spawn rate and a cap. After the first minute the director also keeps a **minimum** alive
(30% of the cap, rising to 55% through the wave): below it, spawns come 2.5x faster, so clearing the screen
only buys a few seconds (Vampire Survivors works the same way). Entering the boss portal leaves the small fry behind; every chip and meseta on the floor comes with you.
Wolves crouch and shiver (red "!") for 0.35 s before a straight-line lunge that can be sidestepped.
**Swarms** (EV_LINE, 7:30 / 12:30 / 14:30): a wall of Mothmants enters from one side and flies straight across,
ignoring you, like VS's bat walls - step out of the lane. They leave once past.

Recovery is scarce on purpose: monomates drop from 0.1% of kills (+0.17% per luck) and 2.5% of field boxes;
telepipes from 0.075% of kills and 2.5% of field boxes. Meseta pickups are worth x0.6 (`MESETA_GAIN`), the
level-up / red box Meseta choice gives 30 and Skip 18.

## Difficulty
Normal → Hard → Very Hard → Ultimate; unlocks are per class and per area: clearing an area opens the next difficulty of that area for that class only (`SaveData.cleared[area][class]`).
Enemies get more HP and damage, and Ultimate renames them (Bartle, El Rappy, Mothvert, Gulgus, Hildelt...).

## Pioneer 2 (meta progression)
Meseta buys permanent **materials** (like PSO's stat materials). Materials belong to **one character**
(Left/Right in the shop picks whose); since every class has its own set, each use costs a third of the old shared
price: base x (1 + 0.5 per use so far) x 0.33 (`mat_cost` in data.c). Old saves (RSG1, one shared set) are refunded
what they spent on materials when first loaded.
| Material | Effect per use | Unlocks (per run) | Max |
|---|---|---|---|
| HP Material | +5 max HP | | 10 |
| TP Material | +3% area | | 10 |
| Power Material | +3% damage (base 99 Meseta) | | 10 |
| Mind Material | +3% technique damage | | 10 |
| Defense Material | -1.5% damage taken | | 10 |
| Evade Material | +2% dodge | | 10 |
| Luck Material | +2% crit and rare | | 10 |

Rerolls, banishes and Skip came from materials until 0.9.8.4; the MAG's level gives them now (see MAGs).

The menus list them in this order (`g_mat_order`); the save keeps the old order (`MAT_*`). TP, Power and Mind
Material open another role's class items at Lv10 (shown in the shop).

## Art and assets
- **Icons** (`tools/icons.js` -> `assets/icons.dat`): every weapon, technique, trap and unit has a PSO icon, shown on the
  HUD action palette, level-up cards, red box, class select and results. Techniques use PSO's own action-palette
  hexes (f256_hyouji.prs texture 4 with palette f256_actionpallet_a.pvp); traps PSO's trap hexes (texture 5, last
  column) recolored red / blue / yellow; weapons the tekker's identify picture (ItemKT.afs entry = item ID - 0x94)
  set into a hex with a rim in the weapon color, and each rare evolution its own picture with a red rim; units the
  item-type / symbol-chat pictograms (textures 8/9, palette f256_hyouji_b.pvp) in gold.
- Sprites are rendered from the PSO Xbox disc models by `tools/sprites.js` (player body + head + hair + hat
  with the correct textures from the class texture banks, enemies from the area archives), seen from
  above at an angle in 8 directions. **Personal use only:** these come from your disc, so don't share
  builds that contain them.
- The equipped **barrier is drawn on the player** like PSO's TItemProShield::render_equipped: the shield model
  (ItemModel.afs entry = PMT model + 266, texture + 287) hangs on the left forearm joint 0x24 (Red Ring 0x22).
  PSO only has models for rare shields, so the commons borrow a fitting rare's look: Barrier = Tripolic Shield,
  Kasami Bracer = Custom Barrier ver.OO, Flame Barrier = God's Shield Suzaku, Red Ring = its own (as red light),
  Freeze Barrier = God's Shield Seiryu, Standstill Shield = its own, Regenerate Gear = Black Gear, Regenerate
  Gear = Safety Heart (`BARRIER_LOOKS`). They are overlay sprites `br_<look>_<class>_<dir>[_<frame>]` holding only
  the shield pixels that are in front of the body (depth-tested against body + weapon), anchored like the body frame
  and drawn right after it.
- Field boxes are PSO's green tool box and red boxes are PSO's red rare box (item.bml drop models), both
  turning like PSO drops (one turn in ~2 s). Field boxes break when shot or walked into.
- The **telepipe** is particle light like PSO's (TTelepipeEffect has no model): a cluster of 9 tall, thin needles of
  light (`gfx_spike`, white core + colored sheath) that shoot up at random spots in a small circle and fade, each with
  a flare where it meets the floor, over a faint light pool, plus a few sparkles rising (20/s), in one of PSO's four
  pipe colors (the one nearest the Section ID's color: blue / green / yellow / red).
  It stays where it dropped (no magnet) and arms after 0.8 s; stepping into it warps the player 220-420 px to the spot farthest from enemies and shots, gives 1 s of
  invulnerability and pulls in every EXP chip and meseta (VS vacuum).
- Weapon models keep PSO's blend modes: only additive (photon) materials are translucent and glow, alpha-
  blended metal (Sword, Dagger) is drawn solid. The exception is PSO's photon parts (below).
- **Model data the sprites honour** (audit 2026-12-10, `SPRITE_AUDIT=1 node tools/sprites.js ...` prints what the
  renderer would drop, per call site). Each fix has an env switch that brings back the old look for comparisons:
  - *Vertex colours* (XJ meshes, vertex type 7 / stride 36, ARGB at +24) multiply the texture, as in PSO. Devil's
    Wing is a grey texture made purple only by them; Elenor is pink, the Kasami Bracer's barrier glows teal.
    A MAG's color node (ItemMagEdit) still replaces them, like PSO's constant material. `MAG_VCOL=0`, `ITEM_VCOL=0`,
    `XJ_VCOL=0`.
  - *Photon colour* (ItemPMT weapon record, Xbox 0x28 bytes: +0x17 photon colour index, +0x20 colour node,
    +0x21..0x23 effect nodes; photon table = root[6], 36-byte records: mode, ARGB, ARGB). PSO draws those nodes as
    light in that colour (TItemWeapon apply_weapon_node_material): the blades of Saber / Sword / Dagger / Partisan /
    Rod, the Slicer's see-through blades, the Cane's and Wand's parts, and the guns' untextured bar (Shot node 8,
    Handgun 3, Rifle / Mechgun 2) as an unlit solid. Every starting weapon uses colour 0 (light green). Other
    additive strips glow in their vertex colour, else the hand-picked `PHOTON`. `PHOTON_SRC=table` / `off`.
  - *Ninja chunk texture flags* (tiny chunk 0x08 flags: 0x80 flip U, 0x40 flip V, 0x20 clamp U, 0x10 clamp V) and
    *unlit strips* (strip flag 0x01): player bodies / heads / hair mirror or clamp instead of repeating, and unlit
    parts (FOnewm's collar) are not shaded. `CHUNK_FIX=0`.
  - *Thin weapon parts*: any weapon sample in a 2x2 block wins that pixel when the 2x render is downsampled, so a
    shaft one sample wide (FOmar's Rod) stays a solid line instead of averaging into the robe. `WEAPON_THIN=0`.
  - Not used by PSO's character models (checked): chunk vertex colours, environment-mapped chunk strips. XJ material
    type 3 = texture id, 7 = environment map, 2 = blend, 4 = addressing; type 6 is unknown (1 on lit bodies, 0 on
    light parts). Angel's Wing really is a cream texture (olive comes from our fixed sprite lighting).
- Without the disc assets the game still builds and runs with colored placeholder shapes.
- Walk/run cycles come from `PlyMotionData.rlc` (players) and the enemy motion files, 8 frames each.
- The ground tile is calmed at load (30% toward grey, 25% darker) so the sprites read against it.

## Tech
- C99, SDL2 (nxdk port). Software framebuffer at 640x480; color-keyed RLE sprite blits.
- Same source builds a Windows test exe (MSYS2 MinGW + SDL2) so it can be played and screenshot on PC.
- Pools: 400 enemies, 600 projectiles, 800 pickups; uniform grid for collisions. If the Xbox can't hold
  60 fps with big swarms, the renderer (one file, `gfx.c`) moves to the GPU (pbkit). Measured in xemu (2026-12-04): a steady 60 fps through the first minutes of a demo run.
- Save: `E:\UDATA\52530001\` on Xbox, `save.dat` next to the exe on PC.
- Launch: standalone XBE/ISO, and later bundled into the PSO mod ISOs and launched from a guild quest
  like DOOM / Tales of Algol.
