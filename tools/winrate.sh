#!/bin/bash
# Bot clear rate per class: tools/winrate.sh [runs per class] [first seed] [parallel jobs]
# (needs build_crowd.sh; MSYS2 MINGW64 shell). Seeds are odd (the game ORs the seed with 1): first, first+2, ...
cd "$(dirname "$0")/.."
n=${1:-10}; s0=${2:-101}; jobs=${3:-$(nproc)}
for c in 0 1 2 3 4 5 6 7 8 9 10 11; do for k in $(seq 0 $((n - 1))); do echo "$c $((s0 + 2 * k))"; done; done |
  xargs -P "$jobs" -n 2 sh -c 'SDL_VIDEODRIVER=dummy RS_BAL=1 RS_BOTPICK=1 RS_NODRAW=1 ./rs_crowd.exe --save /tmp/rs_no_save.dat --auto 2400 --fast --seed "$1" --class "$0" 2>/dev/null | grep "run over" | head -1 | sed "s/^/$0 $1 /"' > winrate.log
awk '{c=$1; n[c]++; if ($0 ~ /CLEARED/) w[c]++; else { split($0, a, "killed by "); k[c] = k[c] " " a[2] } }
     END { tot=0; tw=0; for (c = 0; c < 12; c++) { printf "class %2d: %2d/%2d  %s\n", c, w[c], n[c], k[c]; tot += n[c]; tw += w[c] } printf "total %d/%d\n", tw, tot }' winrate.log
