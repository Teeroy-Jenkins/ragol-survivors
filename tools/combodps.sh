#!/bin/bash
# Combo balance check: each combo vs its two parts held together (both Lv8 at the evolution the recipe needs).
# RS_SOLO = only those items, no level-up picks, no damage taken, no fusing; RS_ENHP = foe HP x (so kills don't cap
# the damage). Prints pair damage, combo damage and combo / pair. Target (user 2026-12-12): combo ~1.1x the pair.
# Usage (MSYS2 or Git Bash): tools/combodps.sh [exe] [seconds] [enemy hp x] [seeds]
cd "$(dirname "$0")/.."
exe=${1:-./rs_dpstest.exe}; secs=${2:-240}; hp=${3:-10}; seeds=${4:-"11 23 37"}
# name class partA partB combo   (item enum numbers from src/common.h; :2 = second evolution)
list="Lavis 0 0:2 6:1 30
BladeDance 0 2:1 4:1 31
Vjaya 0 1:1 3:1 32
Justice 4 5:1 7:1 33
Baranz 4 8:1 42:2 34
PsychoWand 8 9:1 11:1 35
Dagon 8 12:1 43:1 36
Indra 8 14:1 15:1 37
SoulBanish 8 16:2 17:1 38
FrostChaos 2 20:1 21:1 39
Sange 0 40:2 41:1 50
FinalImpact 4 6:1 63:2 51
MagicalPiece 8 10:2 15:1 52
SnowQueen 8 13:1 18:1 53
MeteorSmash 2 19:1 42:2 54"
run() { RS_ENHP=$hp RS_LOADOUT=1 RS_SOLO="$2" RS_T0=300 SDL_VIDEODRIVER=dummy $exe --save /tmp/rs_no_save.dat --auto $secs --fast --seed $3 --class $1 2>/dev/null |
  awk '/^loadout at/ {on=1; next} on && /^  / {s += $(NF-1)} END {print s+0}'; }
export -f run; export exe secs hp
echo "$list" | while read n c a b k; do for s in $seeds; do echo "$n pair $c $a,$b $s"; echo "$n combo $c $k:0 $s"; done; done |
  xargs -P "$(nproc)" -L 1 bash -c 'echo "$0 $1 $(run $2 $3 $4)"' > combodps.log
awk '{ t[$1" "$2] += $3; if (!seen[$1]++) order[++n] = $1 }
     END { printf "%-13s %10s %10s %6s\n", "combo", "pair", "combo", "ratio";
           for (i = 1; i <= n; i++) { k = order[i]; printf "%-13s %10.0f %10.0f %6.2f\n", k, t[k" pair"], t[k" combo"], t[k" combo"] / t[k" pair"] } }' combodps.log
