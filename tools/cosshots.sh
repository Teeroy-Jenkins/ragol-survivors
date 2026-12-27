#!/bin/bash
# dev: cosmetics screenshots (color window, MAG menu / pickers, class select) into shots/cos_*.png
export MSYSTEM=MINGW64 PATH="/mingw64/bin:/usr/bin:/c/Program Files/nodejs:$PATH" SDL_VIDEODRIVER=dummy
. "$(dirname "$0")/env.sh"; cd "$PROJ"
shot() { local name=$1; shift; env "$@" ./ragol_pc.exe --save /tmp/rs_no_save.dat $RUNARGS >/dev/null; node tools/bmp2png.js shots/final.bmp shots/cos_$name.png; }
RUNARGS="--auto 0.6 --fast --shots 9 --seed 7"
shot class RS_MENU=2 RS_MENU_HOLD=1 RS_COSTIME=4000
RUNARGS="--auto 0.6 --fast --shots 9 --seed 7 --class 4"; shot color_e RS_MENU=12 RS_MENU_HOLD=1 RS_COSTIME=700 RS_PICK=1
shot color_locked RS_MENU=12 RS_MENU_HOLD=1 RS_COSTIME=700 RS_PICK=9
RUNARGS="--auto 0.6 --fast --shots 9 --seed 7 --class 0"; shot color_hair RS_MENU=12 RS_MENU_HOLD=1 RS_COSTIME=4000 RS_PICK=3 RS_HAIR=3
RUNARGS="--auto 0.6 --fast --shots 9 --seed 7"
shot magsub RS_MAGSUB=1 RS_MENU_HOLD=1 RS_COSTIME=4000 RS_CELLS=0x3F RS_MAGMENU=12,40,1,100,200,9
shot maglook RS_MENU=13 RS_MENU_HOLD=1 RS_CELLS=0x3F RS_PICK=6
shot maglook_locked RS_MENU=13 RS_MENU_HOLD=1 RS_CELLS=0x3F RS_PICK=20
shot magcol RS_MENU=14 RS_MENU_HOLD=1 RS_COSTIME=4000 RS_PICK=4
