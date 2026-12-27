#!/bin/bash
# dev: appearance screenshots -> shots/app_*.png (RS_COSTIME unlocks everything; RS_LOOK = style,face,tone for all)
export MSYSTEM=MINGW64 PATH="/mingw64/bin:/usr/bin:/c/Program Files/nodejs:$PATH" SDL_VIDEODRIVER=dummy
. "$(dirname "$0")/env.sh"; cd "$PROJ"
shot() { local name=$1 cls=$2; shift 2; env "$@" ./ragol_pc.exe --save /tmp/rs_no_save.dat --auto 0.6 --fast --shots 9 --seed 7 --class $cls >/dev/null; node tools/bmp2png.js shots/final.bmp shots/app_$name.png; }
shot grid_default 0 RS_MENU=2 RS_CLSSEL=0 RS_MENU_HOLD=1
shot grid_styles 0 RS_MENU=2 RS_CLSSEL=9 RS_MENU_HOLD=1 RS_COSTIME=999999 RS_LOOK=4,2,3
shot win_humar 0 RS_MENU=12 RS_CLSSEL=0 RS_MENU_HOLD=1 RS_COSTIME=999999 RS_APP=0,3,5,2,3,1
shot win_fomarl 0 RS_MENU=12 RS_CLSSEL=9 RS_MENU_HOLD=1 RS_COSTIME=999999 RS_APP=6,0,2,0,1,0
shot win_fonewearl_locked 0 RS_MENU=12 RS_CLSSEL=11 RS_MENU_HOLD=1 RS_COSTIME=600 RS_APP=0,0,7,3,0,1
shot win_racaseal 0 RS_MENU=12 RS_CLSSEL=7 RS_MENU_HOLD=1 RS_COSTIME=999999 RS_APP=4,0,3,0,1,1
