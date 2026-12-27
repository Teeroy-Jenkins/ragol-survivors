#!/bin/bash
# Quick tuning sweep (2026-12-12): one reference class per role (HUmar, RAmar, FOmar, HUcast for traps), a neutral
# Section ID, every item it can use at Lv1 / Lv8 / evolved / Evolution II + combos, into the RS_CROWD crowd; plus a
# stage-matched foe HP (Lv1 45 = ~1:00, Lv8 280 = ~6:00, evolved / Evo II / combos 750 = ~11:00 Forest Normal) and a single-target "boss" run (the Dragon with endless HP, 60 px away) per item. Output: CSV on stdout.
# Usage: tools/crowdquick.sh [exe] [secs] > out.csv
cd "$(dirname "$0")/.."
exe=${1:-./rs_crowd.exe}; secs=${2:-30}
base="0 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 19 20 21 40 41 42 43 63"; evo2="0 10 16 40 42 63"
combos="30 31 32 33 34 35 36 37 38 39 50 51 52 53 54"; techs=" 9 10 11 12 13 14 15 16 17 43 35 36 37 38 52 53 "; traps=" 19 20 21 39 54 "
for c in 0 4 8 2; do
  ok() { if [ $c = 2 ]; then [[ "$techs" != *" $1 "* ]]; else [[ "$traps" != *" $1 "* ]]; fi; }
  for i in $base; do ok $i || continue; echo "$c L1 $i:0:1"; echo "$c L8 $i:0"; echo "$c E1 $i:1"; echo "$c B1 $i:1"; done
  for i in $evo2; do ok $i && { echo "$c E2 $i:2"; echo "$c B2 $i:2"; }; done
  for i in $combos; do ok $i && { echo "$c CB $i:0"; echo "$c BC $i:0"; }; done
done | xargs -P "$(nproc)" -L 1 bash -c '
  c=$0; cfg=$1; solo=$2; s=1; [ $c = 4 ] && s=0
  if [[ $cfg == B* ]]; then env="RS_CROWD=1 RS_CROWD_TYPE=11 RS_CROWD_HP=1e9 RS_CROWD_R0=60 RS_CROWD_R1=61"; else hp=750; [ $cfg = L1 ] && hp=45; [ $cfg = L8 ] && hp=280; env="RS_CROWD=80 RS_CROWD_R0=40 RS_CROWD_R1=280 RS_CROWD_HP=$hp"; fi
  env $env RS_SECID=$s RS_STILL=1 RS_SOLO="$solo" SDL_VIDEODRIVER=dummy '"$exe"' --save /tmp/rs_no_save.dat --auto '"$secs"' --fast --seed 11 --class $c 2>/dev/null |
    awk -v c=$c -v cfg=$cfg -v t='"$secs"' "/^CROWD slot 0 / {printf \"%s,%s,%s,%s,%.0f\n\", c, cfg, \$4, \$5, \$6/(t-1.5)}"'
