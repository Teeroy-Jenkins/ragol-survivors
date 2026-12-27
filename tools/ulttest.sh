#!/bin/bash
# Ultimate overhaul tests (ULTIMATE_PLAN.md): log-based PC runs. tools/ulttest.sh [test ...]  (no args = all)
# Each test prints PASS/FAIL lines; exit status = number of failures.
cd "$(dirname "$0")/.."
fails=0
run() { env SDL_VIDEODRIVER=dummy "$@" 2>/dev/null; }   # run ENV=.. ./ragol_pc.exe args
expect() {   # expect <name> <log> <grep -E pattern>
  if grep -qE "$3" "$2"; then echo "PASS $1"; else echo "FAIL $1 (no /$3/ in $2)"; fails=$((fails+1)); fi; }
expect_not() {
  if grep -qE "$3" "$2"; then echo "FAIL $1 (found /$3/ in $2)"; fails=$((fails+1)); else echo "PASS $1"; fi; }
L=ult_logs; mkdir -p $L

t_clock() {   # Task 1: boss portal time per difficulty / stage, ENDLESS+ start
  run RS_GOD=1 RS_DIFF=3 RS_T0=1070 ./ragol_pc.exe --save /tmp/rs_no_save.dat --auto 30 --fast --seed 1 --class 0 > $L/clock_u0.log
  expect "clock ult forest 1080" $L/clock_u0.log "BOSS EVENT at 108[0-9]\.[0-9] s \(diff 3\)"
  run RS_GOD=1 RS_DIFF=3 RS_T0=890 ./ragol_pc.exe --save /tmp/rs_no_save.dat --auto 30 --fast --seed 1 --class 0 > $L/clock_u0b.log
  expect_not "clock ult forest not 900" $L/clock_u0b.log "BOSS EVENT at 90[0-9]\."
  run RS_GOD=1 RS_DIFF=3 RS_AREA=3 RS_T0=1190 ./ragol_pc.exe --save /tmp/rs_no_save.dat --auto 30 --fast --seed 1 --class 0 > $L/clock_u3.log
  expect "clock ult ruins 1200" $L/clock_u3.log "BOSS EVENT at 120[0-9]\.[0-9] s \(diff 3\)"
  run RS_GOD=1 RS_DIFF=2 RS_T0=890 ./ragol_pc.exe --save /tmp/rs_no_save.dat --auto 30 --fast --seed 1 --class 0 > $L/clock_d2.log
  expect "clock very hard 900" $L/clock_d2.log "BOSS EVENT at 90[0-9]\.[0-9] s \(diff 2\)"
  run RS_DIFF=3 RS_ENDLESS=1 RS_ENDLESS_NOW=1 RS_GOD=1 ./ragol_pc.exe --save /tmp/rs_no_save.dat --auto 330 --fast --seed 1 --class 0 > $L/end_u0.log
  expect "endless+ ult forest 21:00" $L/end_u0.log "ENDLESS +12[6-9][0-9] s: ENDLESS\+ on"
  run RS_DIFF=3 RS_AREA=3 RS_ENDLESS=1 RS_ENDLESS_NOW=1 RS_GOD=1 ./ragol_pc.exe --save /tmp/rs_no_save.dat --auto 450 --fast --seed 1 --class 0 > $L/end_u3.log
  expect "endless+ ult ruins 23:00" $L/end_u3.log "ENDLESS +13[89][0-9] s: ENDLESS\+ on"
  expect_not "endless+ ult ruins not 21:00" $L/end_u3.log "ENDLESS +12[6-9][0-9] s: ENDLESS\+ on"
}

t_elite() {   # Task 3: elites from 12:00 in a regular Ultimate run, never on Very Hard
  run RS_GOD=1 RS_DIFF=3 RS_T0=700 ./ragol_pc.exe --save /tmp/rs_no_save.dat --auto 90 --fast --seed 1 --class 0 > $L/elite_u.log
  expect "elite ult from 12:00" $L/elite_u.log "ELITE [0-9]+ at 7[2-5][0-9]\."
  expect_not "elite ult not before 12:00" $L/elite_u.log "ELITE [0-9]+ at 7[01][0-9]\."
  run RS_GOD=1 RS_DIFF=2 RS_T0=700 ./ragol_pc.exe --save /tmp/rs_no_save.dat --auto 90 --fast --seed 1 --class 0 > $L/elite_d2.log
  expect_not "no elite very hard" $L/elite_d2.log "ELITE [0-9]+ at"
}

t_dragon() {   # Task 6: Sil Dragon ice fan + frost patches on Ultimate, fire on Very Hard
  run RS_GOD=1 RS_DIFF=3 RS_AREA=0 RS_ARENA=1 ./ragol_pc.exe --save /tmp/rs_no_save.dat --auto 50 --fast --seed 1 --class 0 > $L/dragon_u.log
  expect "dragon ult ice fan" $L/dragon_u.log "DRAGON FAN ice"
  expect_not "dragon ult no fire fan" $L/dragon_u.log "DRAGON FAN fire"
  expect "dragon ult frost patch" $L/dragon_u.log "FROST PATCH at"
  expect "dragon ult frost patch ends" $L/dragon_u.log "FROST PATCH over after 2\.[0-2]"
  run RS_GOD=1 RS_DIFF=2 RS_AREA=0 RS_ARENA=1 ./ragol_pc.exe --save /tmp/rs_no_save.dat --auto 50 --fast --seed 1 --class 0 > $L/dragon_d2.log
  expect "dragon very hard fire fan" $L/dragon_d2.log "DRAGON FAN fire"
  expect_not "dragon very hard no frost" $L/dragon_d2.log "FROST PATCH"
}

t_drl() {   # Task 7: Dal Ra Lie leaps over the raft + drifting mines burst (Ultimate only)
  run RS_GOD=1 RS_DIFF=3 RS_AREA=1 RS_ARENA=1 ./ragol_pc.exe --save /tmp/rs_no_save.dat --auto 90 --fast --seed 1 --class 0 > $L/drl_u.log
  expect "drl ult leap" $L/drl_u.log "DRL LEAP"
  expect "drl ult mine burst" $L/drl_u.log "DRL MINE BURST"
  run RS_GOD=1 RS_DIFF=2 RS_AREA=1 RS_ARENA=1 ./ragol_pc.exe --save /tmp/rs_no_save.dat --auto 90 --fast --seed 1 --class 0 > $L/drl_d2.log
  expect_not "drl very hard no leap" $L/drl_d2.log "DRL LEAP"
  expect_not "drl very hard no burst" $L/drl_d2.log "DRL MINE BURST"
  expect "drl very hard dives" $L/drl_d2.log "DRL DIVE"
}

t_vo() {   # Task 8: Vol Opt ver.2 electric prison (face round) + twin lasers (phase 2), Ultimate only
  run RS_GOD=1 RS_STILL=1 RS_DIFF=3 RS_AREA=2 RS_ARENA=1 ./ragol_pc.exe --save /tmp/rs_no_save.dat --auto 60 --fast --seed 1 --class 0 > $L/vo_still.log
  expect "vo ult prison catches a still player" $L/vo_still.log "VO PRISON caught"
  expect "vo ult prison releases after 2 s" $L/vo_still.log "VO PRISON released after 2\.[0-1]"
  run RS_GOD=1 RS_DIFF=3 RS_AREA=2 RS_ARENA=1 RS_BOSSHP=0.25 RS_MAXED=1 RS_ALLUNITS=1 ./ragol_pc.exe --save /tmp/rs_no_save.dat --auto 150 --fast --seed 1 --class 4 > $L/vo_u.log
  expect "vo ult prison" $L/vo_u.log "VO PRISON (caught|escaped)"
  run RS_GOD=1 RS_DIFF=3 RS_AREA=2 RS_ARENA=1 RS_BOSSHP=0.02 RS_MAXED=1 RS_ALLUNITS=1 ./ragol_pc.exe --save /tmp/rs_no_save.dat --auto 150 --fast --seed 1 --class 4 > $L/vo_u2.log
  expect "vo ult twin lasers" $L/vo_u2.log "VO TWIN LASERS"
  run RS_GOD=1 RS_DIFF=2 RS_AREA=2 RS_ARENA=1 RS_BOSSHP=0.02 RS_MAXED=1 RS_ALLUNITS=1 ./ragol_pc.exe --save /tmp/rs_no_save.dat --auto 150 --fast --seed 1 --class 4 > $L/vo_d2.log
  expect_not "vo very hard no prison" $L/vo_d2.log "VO PRISON"
  expect_not "vo very hard no twin lasers" $L/vo_d2.log "VO TWIN LASERS"
}

t_falz14() {   # Task 9: Ultimate Falz phases 3-4: rings x1.25, orbs live x2 (afterimages: screenshot)
  run RS_GOD=1 RS_DIFF=3 RS_AREA=3 RS_ARENA=1 RS_FZPHASE=3 ./ragol_pc.exe --save /tmp/rs_no_save.dat --auto 60 --fast --seed 1 --class 0 > $L/fz_u.log
  expect "falz ult rings 80" $L/fz_u.log "FZ RING r 80"
  expect "falz ult orbs 8 s" $L/fz_u.log "FZ ORB life 8\.0"
  run RS_GOD=1 RS_DIFF=2 RS_AREA=3 RS_ARENA=1 RS_FZPHASE=3 ./ragol_pc.exe --save /tmp/rs_no_save.dat --auto 60 --fast --seed 1 --class 0 > $L/fz_d2.log
  expect "falz very hard rings 64" $L/fz_d2.log "FZ RING r 64"
  expect "falz very hard orbs 4 s" $L/fz_d2.log "FZ ORB life 4\.0"
}

t_late() {   # Task 2: Ultimate late waves after 15:00 (events: EVENT <t> s: pattern P type T xN); EV_RING 0 EV_SINGLE 2 EV_WALL 5
  run RS_GOD=1 RS_DIFF=3 RS_AREA=0 RS_T0=920 ./ragol_pc.exe --save /tmp/rs_no_save.dat --auto 150 --fast --seed 1 --class 0 > $L/late_u0.log
  expect "late forest 930 Hildebear x2" $L/late_u0.log "EVENT 93[0-9] s: pattern 2 type 9 x2"
  expect "late forest 1000 Gigobooma ring 60" $L/late_u0.log "EVENT 100[0-9] s: pattern 0 type 2 x60"
  expect "late forest 1050 Barbarous Wolf wall 30" $L/late_u0.log "EVENT 105[0-9] s: pattern 5 type 8 x30"
  run RS_GOD=1 RS_DIFF=3 RS_AREA=1 RS_T0=920 ./ragol_pc.exe --save /tmp/rs_no_save.dat --auto 100 --fast --seed 1 --class 0 > $L/late_u1.log
  expect "late cave 930 Grass Assassin x2" $L/late_u1.log "EVENT 93[0-9] s: pattern 2 type 17 x2"
  expect "late cave 1000 Guil Shark ring 50" $L/late_u1.log "EVENT 100[0-9] s: pattern 0 type 14 x50"
  run RS_GOD=1 RS_DIFF=3 RS_AREA=2 RS_T0=920 ./ragol_pc.exe --save /tmp/rs_no_save.dat --auto 100 --fast --seed 1 --class 0 > $L/late_u2.log
  expect "late mine 930 Garanz x2" $L/late_u2.log "EVENT 93[0-9] s: pattern 2 type 30 x2"
  expect "late mine 1000 Sinow Beat wall 40" $L/late_u2.log "EVENT 100[0-9] s: pattern 5 type 29 x40"
  run RS_GOD=1 RS_DIFF=3 RS_AREA=3 RS_T0=920 ./ragol_pc.exe --save /tmp/rs_no_save.dat --auto 210 --fast --seed 1 --class 0 > $L/late_u3.log
  expect "late ruins 930 Dark Belra x2" $L/late_u3.log "EVENT 93[0-9] s: pattern 2 type 41 x2"
  expect "late ruins 1020 So Dimenian ring 50" $L/late_u3.log "EVENT 102[0-9] s: pattern 0 type 37 x50"
  expect "late ruins 1110 Chaos Bringer x2" $L/late_u3.log "EVENT 111[0-9] s: pattern 2 type 42 x2"
  expect "late forest 2nd row from 16:30" $L/late_u0.log "WAVE 990-1080 rate 10.4 at 99[0-9]"
  expect "late forest 1st row x1.15" $L/late_u0.log "WAVE 900-990 rate 9.2 at"
}

t_falz5() {   # Task 11: Ultimate Dark Falz phase 5 (form 3: point + Grants / Megid / arm slash, rises between rounds)
  run RS_GOD=1 RS_DIFF=3 RS_AREA=3 RS_ARENA=1 RS_FZPHASE=5 RS_BOSSHP=0.003 RS_MAXED=1 ./ragol_pc.exe --save /tmp/rs_no_save.dat --auto 150 --fast --seed 1 --class 0 > $L/fz5_u.log
  expect "falz5 phase 5 reached" $L/fz5_u.log "FALZ phase 5 at"
  expect "falz5 grants" $L/fz5_u.log "FZ5 GRANTS"
  expect "falz5 megid" $L/fz5_u.log "FZ5 MEGID"
  expect "falz5 slash" $L/fz5_u.log "FZ5 SLASH"
  expect "falz5 rise" $L/fz5_u.log "FZ5 RISE"
  expect "falz5 form 3 pack" $L/fz5_u.log "FZ5 PACK swap"
  expect "falz5 won after phase 5" $L/fz5_u.log "FALZ phase 6( \(transition\))? at"
  expect "falz5 one boss + no form 2" $L/fz5_u.log "FZ5 START bosses 1 form2 0 shots 0 haz 0"
  run RS_GOD=1 RS_DIFF=2 RS_AREA=3 RS_ARENA=1 RS_FZPHASE=4 RS_BOSSHP=0.003 RS_MAXED=1 ./ragol_pc.exe --save /tmp/rs_no_save.dat --auto 90 --fast --seed 1 --class 0 > $L/fz5_d2.log
  expect_not "falz5 very hard no phase 5" $L/fz5_d2.log "FALZ phase 5 at|FZ5 "
  expect "falz5 very hard still won" $L/fz5_d2.log "BOSSFIGHT area 3"
}

t_stale() {   # review 2026-12-20: dying in a boss room must not leave the room on for the next run
  run RS_DIFF=3 RS_AREA=3 RS_ARENA=1 RS_ARENA_ONCE=1 RS_FZPHASE=5 ./ragol_pc.exe --save /tmp/rs_no_save.dat --auto 200 --fast --seed 1 --class 0 > $L/stale_fz.log
  expect "stale: died in the Falz room" $L/stale_fz.log "FALZ phase 5 at"
  expect "stale: a 2nd run started" $L/stale_fz.log "RUN START .*$"
  expect_not "stale: 2nd run starts with no boss room on" $L/stale_fz.log "RUN START .*fz_room 1"
}

tests=${*:-"clock elite dragon drl vo falz14 late falz5 stale"}
for t in $tests; do t_$t; done
echo "failures: $fails"; exit $fails
