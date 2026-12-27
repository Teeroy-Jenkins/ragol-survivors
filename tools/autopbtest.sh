#!/bin/bash
# dev: same seeds with manual Photon Blast (bot fires it when full) vs the auto cast option
export MSYSTEM=MINGW64 PATH=/mingw64/bin:/usr/bin:$PATH
. "$(dirname "$0")/env.sh"; cd "$PROJ"
export SDL_VIDEODRIVER=dummy RS_LOADOUT=1
for c in ${CLASSES:-0 4 6 8 10}; do for o in 0 1; do
  ( RS_OPTS=$o ./ragol_pc.exe --save /tmp/rs_no_save.dat --auto 1200 --fast --seed 11 --class $c 2>&1 | grep -i "run over\|photon" | sed "s/^/c$c opt$o: /" ) &
done; done; wait
