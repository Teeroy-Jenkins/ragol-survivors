#!/bin/bash
# dev: materials shop screenshots -> shots/shop_*.png
export MSYSTEM=MINGW64 PATH="/mingw64/bin:/usr/bin:/c/Program Files/nodejs:$PATH" SDL_VIDEODRIVER=dummy
. "$(dirname "$0")/env.sh"; cd "$PROJ"
shot() { local name=$1; shift; env "$@" ./ragol_pc.exe --save /tmp/rs_no_save.dat --auto 0.6 --fast --shots 9 --seed 7 >/dev/null; node tools/bmp2png.js shots/final.bmp shots/shop_$name.png; }
shot a RS_SHOP=0 RS_SHOPSEL=4 RS_MATS=4,2,7,5,3,1,0 RS_MENU_HOLD=1
shot b RS_SHOP=2 RS_SHOPSEL=3 RS_MATS=10,10,10,10,10,10,10 RS_MENU_HOLD=1
shot c RS_SHOP=9 RS_SHOPSEL=1 RS_MATS=0,0,6,0,0,0,2 RS_MENU_HOLD=1
shot d RS_SHOP=4 RS_SHOPSEL=2 RS_MATS=3,2,7,0,0,0,0 RS_MENU_HOLD=1
