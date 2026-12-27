#!/bin/bash
# Autoplay every class headless (no screenshots) and print how each run ended.
# Run from the MSYS2 MINGW64 shell: tools/balance.sh [seconds per class] [seed]
cd "$(dirname "$0")/.."
secs=${1:-1000}; seed=${2:-7}
for c in 0 1 2 3 4 5 6 7 8 9 10 11; do
  SDL_VIDEODRIVER=dummy ./ragol_pc.exe --save /tmp/rs_no_save.dat --auto "$secs" --fast --seed "$seed" --class "$c" | grep "run over" | head -1 &
done
wait
