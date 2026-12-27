#!/bin/bash
# Bot clear rate + death times (2026-12-12 hard pass): tools/hardrate.sh exe runs_per_class first_seed [label]
# Pass RS_MATS / RS_MAG etc. in the environment (e.g. RS_MATS=5,5,5,5,5,5,5 RS_MAG=0:50). Uses the console test exe.
cd "$(dirname "$0")/.."
exe=${1:-./rs_crowd.exe}; n=${2:-8}; s0=${3:-101}; label=${4:-run}; jobs=$(nproc)
export exe
for c in 0 1 2 3 4 5 6 7 8 9 10 11; do for k in $(seq 0 $((n - 1))); do echo "$c $((s0 + 2 * k))"; done; done |
  xargs -P "$jobs" -n 2 sh -c 'SDL_VIDEODRIVER=dummy RS_BAL=1 RS_BOTPICK=1 RS_NODRAW=1 $exe --save /tmp/rs_no_save.dat --auto 2400 --fast --seed "$1" --class "$0" 2>/dev/null | grep "run over" | head -1 | sed "s/^/$0 $1 /"' > "hardrate_$label.log"
awk -v L="$label" '{c=$1; n[c]++; if ($0 ~ /CLEARED/) w[c]++; else if (match($0, /at [0-9]+:[0-9]+/)) { split(substr($0, RSTART + 3, RLENGTH - 3), t, ":"); d[c] += t[1] * 60 + t[2]; nd[c]++ } }
     END { tw = 0; tot = 0; line = ""; for (c = 0; c < 12; c++) { tw += w[c]; tot += n[c]; line = line sprintf(" %d/%d", w[c], n[c]); sd += d[c]; snd += nd[c] }
           printf "%s: clears %d/%d (%.0f%%), mean death %d:%02d | per class%s\n", L, tw, tot, 100 * tw / tot, snd ? sd / snd / 60 : 0, snd ? int(sd / snd) % 60 : 0, line }' "hardrate_$label.log"
