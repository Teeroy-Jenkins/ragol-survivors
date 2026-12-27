#!/bin/bash
# Damage share per item: tools/itemdmg.sh [runs per class] [first seed] [jobs] (MSYS2 MINGW64 shell)
# Runs the bot with RS_LOADOUT=1 and sums each item's damage over all runs; "avg" = per run that ended holding it.
cd "$(dirname "$0")/.."
n=${1:-4}; s0=${2:-501}; jobs=${3:-$(nproc)}
for c in 0 1 2 3 4 5 6 7 8 9 10 11; do for k in $(seq 0 $((n - 1))); do echo "$c $((s0 + 2 * k))"; done; done |
  xargs -P "$jobs" -n 2 sh -c 'RS_LOADOUT=1 SDL_VIDEODRIVER=dummy ./ragol_pc.exe --save /tmp/rs_no_save.dat --auto 1300 --fast --seed "$1" --class "$0" 2>/dev/null | sed -n "/run over/,\$p" | sed "s/^/$0 $1 /" | awk "/run over/ { if (n++) exit } { print }"' > itemdmg.log
grep "run over" itemdmg.log | awk '{n++; if ($0 ~ /CLEARED/) w++} END {printf "clears %d/%d\n", w, n}'
awk '$3 != "run" && $4 ~ /^Lv/ { nm=$3; lv=$4; if ($5=="EVO") { d=$6 } else { d=$5 } s[nm]+=d; c[nm]++ }
     $3 != "run" && $5 ~ /^Lv/ { nm=$3" "$4; if ($6=="EVO") { d=$7 } else { d=$6 } s[nm]+=d; c[nm]++ }
     END { for (k in s) printf "%-14s runs %3d  avg %9.0f\n", k, c[k], s[k]/c[k] }' itemdmg.log | sort -k5 -n -r
