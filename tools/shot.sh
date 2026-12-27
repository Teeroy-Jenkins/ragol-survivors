#!/bin/bash
# dev: one PC screenshot -> shots/scr_<name>.png.  tools/shot.sh <name> "<exe args>" [ENV=val ...]
# runs WITHOUT /mingw64/bin on PATH, so a missing runtime DLL shows up here, not on the user's desktop
. "$(dirname "$0")/env.sh"; cd "$PROJ"
name=$1; args=$2; shift 2
rm -f shots/final.bmp
env SDL_VIDEODRIVER=dummy "$@" ./ragol_pc.exe --save /tmp/rs_no_save.dat $args >/dev/null 2>&1
[ -f shots/final.bmp ] && "/c/Program Files/nodejs/node" tools/bmp2png.js shots/final.bmp shots/scr_$name.png || echo "no screenshot for $name"
