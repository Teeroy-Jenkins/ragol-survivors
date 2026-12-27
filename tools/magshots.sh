#!/bin/bash
# dev: MAG window screenshots (grid, picker, main menu card) in several facings -> shots/mag_*.png (2026-12-09 fit check)
export MSYSTEM=MINGW64 PATH="/mingw64/bin:/usr/bin:/c/Program Files/nodejs:$PATH" SDL_VIDEODRIVER=dummy
. "$(dirname "$0")/env.sh"; cd "$PROJ"
shot() { local name=$1; shift; rm -f shots/final.bmp; env "$@" ./ragol_pc.exe --save /tmp/rs_no_save.dat --auto 0.6 --fast --shots 9 --seed 7 >/dev/null; node tools/bmp2png.js shots/final.bmp shots/mag_$name.png; }
# looks + 1: Kalki-like pairs via the evolution forms, cosmetic pairs Elenor 13, Tellusis 31, Rati 21, consoles 16 / 18
LOOKS=13,31,21,16,18,30
for d in ${DIRS:-0 2 6}; do
  shot grid_$d RS_MAGMENU=200,200,200,200,200,200 RS_MAGLOOKS=$LOOKS RS_CELLS=0x3FFFFFFF RS_COSTIME=99999 RS_MENU_HOLD=1 RS_PREVDIR=$d
  shot gridevo_$d RS_MAGMENU=40,40,40,200,200,200 RS_COSTIME=99999 RS_MENU_HOLD=1 RS_PREVDIR=$d
  # the color window as the game opens it: Rati itself (look 0), and Tellusis (keeps its colors: title + look check)
  shot pick_$d RS_MAGMENU=200,1,1,1,1,1 RS_MAGLOOKS=0 RS_MENU=14 RS_CELLS=0x3FFFFFFF RS_COSTIME=99999 RS_PICK=3 RS_MENU_HOLD=1 RS_PREVDIR=$d
done
shot looks_tellusis RS_MAGMENU=200,1,1,1,1,1 RS_MENU=13 RS_CELLS=0x3FFFFFFF RS_COSTIME=99999 RS_PICK=31 RS_MENU_HOLD=1 RS_PREVDIR=1
shot hub RS_MAGMENU=40,1,1,1,1,1 RS_MENU=1 RS_HUBSEL=1 RS_MENU_HOLD=1
