#!/bin/bash
# dev: screenshots of the in-run UI (pause, pause Options, auto cast message) into shots/*.bmp
export MSYSTEM=MINGW64 PATH=/mingw64/bin:/usr/bin:$PATH
. "$(dirname "$0")/env.sh"; cd "$PROJ"
export SDL_VIDEODRIVER=dummy
RS_PAUSE=10 ./ragol_pc.exe --save /tmp/rs_no_save.dat --auto 20.5 --fast --shots 20.3 --seed 7 >/dev/null; mv -f shots/shot_000.bmp shots/pause.bmp
RS_PAUSE=10 RS_PAUSE_OPTS=1 ./ragol_pc.exe --save /tmp/rs_no_save.dat --auto 20.5 --fast --shots 20.3 --seed 7 >/dev/null; mv -f shots/shot_000.bmp shots/pauseopt.bmp
RS_TOAST=18.2 ./ragol_pc.exe --save /tmp/rs_no_save.dat --auto 20.5 --fast --shots 20.4 --seed 7 --class 8 >/dev/null; mv -f shots/shot_000.bmp shots/toast.bmp
