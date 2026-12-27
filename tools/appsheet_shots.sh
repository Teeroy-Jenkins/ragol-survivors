#!/bin/bash
# dev: one Appearances-window shot per class and look -> shots/app_c<cls>_<tag>.png, then zoomed contact sheets
export MSYSTEM=MINGW64 PATH="/mingw64/bin:/usr/bin:/c/Program Files/nodejs:$PATH" SDL_VIDEODRIVER=dummy
. "$(dirname "$0")/env.sh"; cd "$PROJ"
shot() { env RS_MENU=12 RS_CLSSEL=$1 RS_MENU_HOLD=1 RS_COSTIME=999999 RS_APP=$3 ./ragol_pc.exe --save /tmp/rs_no_save.dat --auto 0.6 --fast --shots 9 --seed 7 >/dev/null; node tools/bmp2png.js shots/final.bmp shots/app_c$1_$2.png; }
for c in 0 1 2 3 4 5 6 7 8 9 10 11; do
  case $c in 2|3|6|7) ns=5 nb=25;; *) ns=10 nb=18;; esac
  shot $c def 0,0,0,0,1,0
  shot $c v1 $(( (c*5+3) % nb )),$(( c % 10 + 1 )),$(( (c*3+2) % ns )),$(( c % 5 )),$(( (c+2) % 4 )),0
  shot $c v2 $(( (c*7+9) % nb )),$(( (c+5) % 11 )),$(( (c*7+5) % ns )),$(( (c+3) % 5 )),$(( c % 4 )),0
done
for t in def v1 v2; do a=(); for c in 0 1 2 3 4 5 6 7 8 9 10 11; do a+=(shots/app_c${c}_$t.png 185 120 170 210); done; node tools/pngcrop.js shots/app_sheet_$t.png 1 "${a[@]}"; done
