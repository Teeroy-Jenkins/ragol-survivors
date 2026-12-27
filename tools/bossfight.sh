#!/bin/bash
# Boss fight lengths per class (2026-12-14, user: a well-built player should need about a minute per boss; Vol Opt
# ~60 s phase 1 + ~40 s phase 2). Starts in the boss arena (RS_ARENA), the player kept alive (RS_HP), build from env
# (default "well built": every slot + unit maxed, every evolution / combo made, materials 10, MAG Lv100).
#   tools/bossfight.sh [areas "0 1 2"] [seed] [label]      prints BOSSFIGHT lines + a mean per area
cd "$(dirname "$0")/.."
areas=${1:-"0 1 2"}; seed=${2:-1}; label=${3:-well}; jobs=$(nproc)
export RS_QUIT_BOSS=1 RS_MAXED=${RS_MAXED-1} RS_RECIPETEST=${RS_RECIPETEST-1} RS_ALLUNITS=${RS_ALLUNITS-1} RS_MATS=${RS_MATS-10,10,10,10,10,10,10} RS_MAG=${RS_MAG-0:100}
for v in RS_MAXED RS_RECIPETEST RS_ALLUNITS; do [ "${!v}" = 0 ] && unset $v; done   # 0 = off (the game only checks that it is set)
for a in $areas; do for c in 0 1 2 3 4 5 6 7 8 9 10 11; do echo "$a $c"; done; done |
  xargs -P "$jobs" -n 2 sh -c 'SDL_VIDEODRIVER=dummy RS_AREA=$0 RS_ARENA=1 RS_HP=99999 ./ragol_pc.exe --save /tmp/rs_no_save.dat --auto 700 --fast --seed '"$seed"' --class "$1" 2>/dev/null | grep -m1 BOSSFIGHT | sed "s/^/class $1 /"' > "bossfight_$label.log"
sort -k5,5n -k2,2n "bossfight_$label.log"
awk '{a=$5; sub(":","",a); t[a]+=$6; n[a]++; if (match($0, /phase 1 [0-9.]+/)) { p1[a]+=substr($0, RSTART+8, RLENGTH-8); match($0, /phase 2 [0-9.]+/); p2[a]+=substr($0, RSTART+8, RLENGTH-8) } }
     END { for (a in t) printf "area %s: %d fights, mean %.1f s%s\n", a, n[a], t[a]/n[a], p1[a] ? sprintf(" (phase 1 %.1f, phase 2 %.1f)", p1[a]/n[a], p2[a]/n[a]) : "" }' "bossfight_$label.log"
