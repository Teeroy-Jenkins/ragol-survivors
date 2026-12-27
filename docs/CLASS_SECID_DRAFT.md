> **APPROVED + BUILT 2026-12-10c** with user changes; the final numbers are in DESIGN.md (Classes, Section IDs). This file is the original proposal.

# Classes + Section IDs rework — draft 1 (2026-12-10, for approval)

Goal: every class plays differently (a signature mechanic, not just a % bonus), and Section IDs pick a play style
inside the role, built around the current weapons (Katana, Double Saber, Bazooka, Launcher, Gibarta included).
Difficulty is locked: each change trades power around, it is not a buff. Base stats (HP/ATP/MST/Speed) unchanged.

Genre references: Vampire Survivors (passives that grow with level), Brotato (real trade-offs: a strength paid for
with a weakness), Halls of Torment (one signature mechanic per class). Open-source survivor-likes
(SurvivorsStarterKit, Creature Survivors, pflanzmann/survival_game) only do flat "start weapon + passive", which is
what we have now and what feels stale.

## Classes (role bonus +15% stays on top of all of these)

| Class | Now | Proposed signature | Trade-off |
|---|---|---|---|
| HUmar | +10% weapon dmg | **Combo finisher**: every 3rd swing of each melee weapon hits x1.8 (PSO's 3-hit combo) | none beyond losing the flat +10% |
| HUnewearl | Techs +15% | **Spellblade**: each melee hit cuts technique cooldowns by 0.05 s | Techs +15% removed |
| HUcast | Armor +50% | **Heavy frame**: armor +50%, and under 35% HP melee +35% (red glow) | -8% move speed |
| HUcaseal | +10% crit | **Assassin**: +10% crit, crits deal x2.5 (not x2) | -10 max HP |
| RAmar | +1 gun projectile | **Gunslinger**: +1 projectile on guns (kept: already a signature) | none |
| RAmarl | Starts with Resta | **Field medic**: starts with Resta, Resta casts also give 3 s of guns +5% (0.7.91: monomate +50% heal removed) | none |
| RAcast | Guns pierce +1 | **Sniper**: guns pierce +1, gun damage +2% per 50 px to the target (max +20%) | close targets get no bonus |
| RAcaseal | +10% luck | **Gambler**: +10% luck, +1 Reroll and +1 Banish per run | none |
| FOmar | Techs +10% area | **Overload**: every 5th technique cast fires twice | none |
| FOmarl | Resta +50% | **Shifta/Deband**: Resta heals +50% and grants 5 s of +15% damage, -15% damage taken | none |
| FOnewm | Techs -10% cooldown | **Elemental flow**: a technique of a different element than the last one cast hits +20% | same element twice = no bonus |
| FOnewearl | Techs +20% | **Glass cannon**: techniques +30% | max HP -15% |

Each class-select screen line becomes the signature name and a one-line description.

## Section IDs

Perk = small always-on bonus. Leans = extra offer weight on those items (+15 now). For androids (no techniques),
the Force IDs lean toward traps instead, so the ID still means something on them.

| ID | Focus | Perk | Leans toward |
|---|---|---|---|
| **Yellowboze** | Jack of all trades | +25% meseta, and **one item from each other role is unlocked** for the run (no Material Lv10 needed) | one weapon, one gun, one tech, picked at random |
| Viridia | Hunter: reach | melee area +10% | Partisan, Katana, Sword |
| Skyly | Hunter: precision | melee crit +8% | Saber, Sword, Katana |
| Oran | Hunter: speed | move speed +5%, melee cooldown -5% | Dagger, Double Saber, Slicer |
| Greenill | Ranger: piercing | guns pierce +1 | Rifle, Launcher, Handgun |
| Purplenum | Ranger: fire rate | gun cooldown -8% | Mechgun, Handgun, Shot |
| Redria | Ranger: heavy | gun blast/area +15%, +10 max HP | Bazooka, Shot, Launcher |
| Bluefull | Force: ice + lightning | freeze chance +10%, tech dmg +5% | Barta, Gibarta, Zonde / Gizonde (androids: Freeze Trap) |
| Pinkal | Force: support | Resta +25%, Grants +10% | Resta, Rabarta, Grants (androids: Confuse Trap) |
| Whitill | Force: fire + dark | tech area +8% | Foie, Gifoie, Rafoie, Megid (androids: Damage Trap) |

(Pickup radius +10%, the old Whitill perk, goes away; Telepipe colours per ID stay.)

## Open questions

1. Yellowboze's "one item from each other role unlocked": too strong? Alternative: +3% to every damage kind and +25% meseta.
2. Trade-offs (HUcast -8% speed, HUcaseal -10 HP, FOnewearl -15% HP): OK, or no downsides at all?
3. Android classes on Force IDs leaning toward traps: OK?
