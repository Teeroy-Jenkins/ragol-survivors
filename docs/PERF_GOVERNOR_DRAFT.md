# Draw budget: cheaper shapes, crowd shadows, detail governor, stress test (draft 2026-12-19)

**Status (2026-12-19): BUILT in 0.9.6.1** (PC + ISO + portable; vstress all PASS; xemu / real Xbox untested). Changes from this draft: crowd shadows test 9 shadow points against solid sprite pixels (a box shrunk 25% never fired); level 2 keeps one glow per shot; missed vblanks only count at >= 45%. Ledger: .superpowers/perf_progress.md

## Why
0.9.6 run #26 (Forest Normal, Final Impact + Baranz + Frost Chaos + Justice, 14,314 kills) filled the GPU vertex budget at
19 minutes: the HUD and a red box window were dropped, the run looked frozen. 0.9.6.1 keeps 25% of the budget for the UI,
but the world itself still overflows silently, and the Xbox budget (32,768) is half the PC's old one. Goal: big late-run
fights never run out of budget on either machine, and a new weapon or combo can't quietly bring it back.

## What fills a heavy frame (probe build, the #26 loadout, ~19:40, about 46,000 vertices)
| category | vertices | note |
|---|---|---|
| floor pickups | 12,000-16,000 | each EXP chip = ~25 one-pixel row rects (~100 verts) + a glow |
| projectiles | 9,000-10,500 | |
| UI (level-up window open) | up to 17,000 | protected by the 0.9.6.1 reserve |
| explosion spheres | 3,000-4,300 | row spans -> trapezoids |
| particles + effect list | 3,000-7,000 | |
| enemies | ~500 | |
| enemy shadows | ~300 | 1 quad each; max ~1,600 at the 400-foe cap |

The same frame on Xbox (world share 24,576) already drops about half the world today.

## Goals
- No dropped world draws in the worst known builds, on the Xbox budget, with the governor's help.
- What you see stays the same in normal fights; under heavy load only low-value detail goes, least noticeable first.
- Regressions get caught by a script before a release.

## Non-goals
- No gameplay changes (gem merging, drop rates, caps on enemies or shots).
- No new Options setting: it is automatic.

## Anti-goals (a failure even if the numbers look good)
- Anything that hurts you getting dimmer or harder to read: enemy shots, telegraphs, warning rings, beams, bosses.
- Enemies, the player, MAG, pickups you still need to see (they may get simpler, never invisible), the HUD.
- Visible flicker from the governor switching levels back and forth.

## Approaches considered
1. **Detail governor + cheaper shapes + stress test** (picked by the user 2026-12-19): handles combos nobody thought of yet.
2. Fixed rules for today's big users (gem merging, cheaper projectiles): simpler, but changes gameplay and only covers
   today's offenders.
3. Stress test and overlay only: catches problems, prevents nothing in a run.

## Design

### 1. Same pixels, fewer vertices (always on)
Small filled shapes drawn as stacks of 1-px rows become one cached image quad, the way `gfx_ellipse_blend` already
does (rg_stamp keyed by shape + size, tinted by vertex colour):
- `gfx_circle`, `gfx_ring` (radius up to 64)
- the EXP chip diamond (outline + fill + highlight) as one cached image per size and colour
- other row-rect shapes found in `draw_shot` / `draw_pickup` / fx while doing this (audit with the probe counters)
The CPU renderer keeps its current code. Check: `RS_GPUCMP` screenshots match before/after.

### 2. Crowd shadows (always on; the user's rule)
A foe's ground shadow is skipped when a foe standing in front of it (drawn later) covers the whole shadow ellipse with
its body. The body box is that foe's sprite bounds, shrunk to the opaque middle (25% in from each side to start, tuned
on screenshots). Lookup with a coarse screen grid built during the sort, so the cost stays linear. Bosses, De Rol Le,
the player and pickups are untouched. In a dense crowd only the front edge and the gaps keep shadows: the ones you see.

### 3. Detail governor (automatic)
- **Measure**: world vertices used last frame as a share of the world budget (75% of the total, after the UI reserve),
  plus whether any world draw was dropped. Xbox also counts frames that missed the 60 Hz vblank (GPU fill load).
- **Levels 0-3**, with hysteresis: up one level when the share is over 70% (or anything dropped) on 2 frames in a row;
  down one level after 2 seconds under 45%. One step at a time, so no flicker.
- **What each level removes** (cumulative, least noticeable first):
  - L1: EXP chip glows, meseta / tool box ground shadows; ambient particles spawned at half rate
  - L2: your projectiles' trails and soft glows; small non-crit damage numbers; soft glows in the effect list
  - L3: your particles off (enemy attack particles stay); coarser sphere edges (span tolerance 0.5 -> 2 px); pickups
    farther than ~300 px from you drawn as their bare shape
- Never touched at any level: everything in the anti-goals list.
- If L3 still overflows, draws drop as today (the UI reserve still protects the HUD).

### 4. Measuring + the stress test
- Per-category vertex counters (the probe's categories) built in; RS_VSTAT prints peak per category + governor level.
- F3 overlay: world share, governor level, top 3 categories.
- `tools/vstress.sh`: runs the worst builds with the Xbox budget (`RS_MAXV=32768`), headless with the GPU on:
  #26 Final Impact build to 20:00, #25 Bazooka Evo II build to 20:30, a 380-foe crowd with sphere weapons, Endless at
  21:00. It reports peak per category and the time spent at each governor level, and FAILS if any world draw was
  dropped or L3 was held for more than 10% of the run. Run before each release.

## Release
0.9.7 (patchnotes: "big fights run smoother, the screen can no longer run out of room to draw"). PC + ISO + portable;
xemu / real Xbox check by the user.

## Left to the builder
Exact level thresholds, the shadow body-box shrink, which extra row-rect shapes to convert (by measured gain), and the
overlay layout.
