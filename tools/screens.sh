#!/bin/bash
# dev: screenshots of every front-end screen and the main in-run screens into shots/scr_*.png (layout checks)
export MSYSTEM=MINGW64 PATH="/mingw64/bin:/usr/bin:/c/Program Files/nodejs:$PATH" SDL_VIDEODRIVER=dummy
. "$(dirname "$0")/env.sh"; cd "$PROJ"
shot() { local name=$1; shift; env "$@" ./ragol_pc.exe --save /tmp/rs_no_save.dat $RUNARGS >/dev/null; node tools/bmp2png.js shots/final.bmp shots/scr_$name.png; }
RUNARGS="--auto 0.6 --fast --shots 9 --seed 7"
for m in 0 1 2 3 4 7 8 9 10; do shot m$m RS_MENU=$m RS_MENU_HOLD=1; done
shot mag RS_MAGMENU=12,40,1,100,200,9 RS_MENU_HOLD=1
shot shop RS_SHOP=3 RS_MENU_HOLD=1
RUNARGS="--auto 30 --fast --shots 99 --seed 7 --class 8"; shot run RS_MAG=0:20
RUNARGS="--auto 895 --fast --shots 999 --seed 7"; shot levelup RS_T0=893
RUNARGS="--auto 20.5 --fast --shots 99 --seed 7"; shot pause RS_PAUSE=10; shot pauseopt RS_PAUSE=10 RS_PAUSE_OPTS=1; shot recipes RS_PAUSE=10 RS_PAUSE_RECIPES=1
RUNARGS="--auto 12 --fast --shots 99 --seed 7"; shot redbox RS_REDBOXES=1 RS_GIVE=0:8,40:3
RUNARGS="--auto 330 --fast --shots 999 --seed 7 --class 10"; shot results RS_HOLD_RESULTS=1
RUNARGS="--auto 896 --fast --shots 999 --seed 7"; shot levelup RS_T0=893 RS_HOLD_PICK=1
RUNARGS="--auto 14 --fast --shots 99 --seed 7"; shot redbox RS_REDBOXES=1 RS_GIVE=0:8,40:3 RS_HOLD_PICK=1
