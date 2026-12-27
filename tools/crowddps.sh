#!/bin/bash
# Dense-crowd damage sweep (2026-12-12): every weapon / tech / trap at Lv1, Lv8, evolved, second evolution, every combo,
# and every Photon Blast, for each class x Section ID. Uses the PC test hook RS_CROWD: the player stands still while
# CROWD foes (Gobooma, HP ~CROWD_HP +-40%) are kept in a 40-280 px ring; killed foes come straight back, so density is constant.
# Only the tested item's own damage is counted (RAmarl / FOmarl also hold Resta Lv8 so their signature runs).
# Output: crowddps.csv (cls,secid,cfg,item,evo,lv,dmg,kills). Usage: tools/crowddps.sh [exe] [secs] [crowd] [hp] [jobs]
cd "$(dirname "$0")/.."
exe=${1:-./rs_crowd.exe}; secs=${2:-60}; crowd=${3:-80}; hp=${4:-stage}; jobs=${5:-$(nproc)}; outf=${6:-crowddps.csv}
# hp "stage" = foe HP matched to when you would have that build (Forest Normal): Lv1 45 (~1:00), Lv8 280 (~6:00), evolved / Evo II / combos / PBs 750 (~11:00)
base="0 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 19 20 21 40 41 42 43 63"
evo2="0 10 16 40 42 63"
combos="30 31 32 33 34 35 36 37 38 39 50 51 52 53 54"
techs=" 9 10 11 12 13 14 15 16 17 43 35 36 37 38 52 53 "; traps=" 19 20 21 39 54 "
android() { case $1 in 2|3|6|7) return 0;; esac; return 1; }
jobsfile=$(mktemp)
# Section IDs that can't touch an item's kind give the exact same run as a neutral ID (same seed, verified 2026-12-12),
# so each item runs only with the IDs that matter (+ one neutral); tools/crowdreport.js fills in the rest.
melee=" 0 1 2 3 4 30 31 32 40 41 50 "; guns=" 5 6 7 8 33 34 42 51 63 "
ids_for() { if [[ "$melee" == *" $1 "* ]]; then echo "1 0 2 7 8 3"; elif [[ "$guns" == *" $1 "* ]]; then echo "0 1 4 6 8 3"; elif [[ "$traps" == *" $1 "* ]]; then echo "0 8"; else echo "0 3 5 9 8"; fi; }
for c in 0 1 2 3 4 5 6 7 8 9 10 11; do
  ok() { if android $c; then [[ "$techs" != *" $1 "* ]]; else [[ "$traps" != *" $1 "* ]]; fi; }
  ids() { for s in $(ids_for $1); do if android $c && { [ $s = 3 ] || [ $s = 5 ] || [ $s = 9 ]; }; then continue; fi; echo $s; done; }
  for i in $base; do ok $i || continue; for s in $(ids $i); do echo "$c $s L1 $i:0:1"; echo "$c $s L8 $i:0"; echo "$c $s E1 $i:1"; done; done
  for i in $evo2; do ok $i || continue; for s in $(ids $i); do echo "$c $s E2 $i:2"; done; done
  for i in $combos; do ok $i || continue; for s in $(ids $i); do echo "$c $s CB $i:0"; done; done
  for p in 0 1 2 3; do for s in 0 3; do android $c && [ $s = 3 ] && continue; echo "$c $s PB$p -"; done; done
done > "$jobsfile"
echo "$(wc -l < "$jobsfile") runs" >&2
run() { c=$1; s=$2; cfg=$3; solo=$4; extra=""; h=$hp
  if [ "$hp" = stage ]; then h=750; [ $cfg = L1 ] && h=45; [ $cfg = L8 ] && h=280; fi
  [ $c = 5 ] || [ $c = 9 ] && extra=",18:0"
  if [ "$solo" = - ]; then pb=${cfg#PB}; out=$(RS_SECID=$s RS_CROWD=$crowd RS_CROWD_R0=40 RS_CROWD_R1=280 RS_CROWD_HP=$h RS_STILL=1 RS_SOLO="" RS_CROWD_PB=$pb RS_CROWD_PB_EVERY=5 SDL_VIDEODRIVER=dummy $exe --save /tmp/rs_no_save.dat --auto $secs --fast --seed 11 --class $c 2>/dev/null)
    echo "$out" | awk -v c=$c -v s=$s -v cfg=$cfg '/^CROWD pb/ {d=$5; n=$4} /^CROWD kills/ {k=$3} END {printf "%s,%s,%s,-1,0,0,%.0f,%d,%d\n", c, s, cfg, d, k, n}'
  else out=$(RS_SECID=$s RS_CROWD=$crowd RS_CROWD_R0=40 RS_CROWD_R1=280 RS_CROWD_HP=$h RS_STILL=1 RS_SOLO="$solo$extra" SDL_VIDEODRIVER=dummy $exe --save /tmp/rs_no_save.dat --auto $secs --fast --seed 11 --class $c 2>/dev/null)
    lv=8; [ $cfg = L1 ] && lv=1
    echo "$out" | awk -v c=$c -v s=$s -v cfg=$cfg -v lv=$lv '/^CROWD slot 0 / {it=$4; ev=$5; d=$6} /^CROWD kills/ {k=$3} END {printf "%s,%s,%s,%s,%s,%s,%.0f,%d,0\n", c, s, cfg, it, ev, lv, d, k}'
  fi; }
export -f run; export exe secs crowd hp outf
echo "cls,secid,cfg,item,evo,lv,dmg,kills,pbcasts" > "$outf"
xargs -P "$jobs" -L 1 bash -c 'run $0 $1 $2 $3' < "$jobsfile" >> "$outf"
rm -f "$jobsfile"; echo "done: $(($(wc -l < "$outf") - 1)) rows" >&2
