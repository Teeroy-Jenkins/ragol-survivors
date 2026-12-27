#!/bin/bash
# dev: every combo rare and every armor / barrier evolution in its own short bot run (parts at Lv8 + red boxes at
# the start via RS_GIVE / RS_REDBOXES), printing what each ended up holding and the damage per item. Checks that
# each one fires without crashing. Run from MSYS2 MINGW64: tools/evotest.sh [seconds]
cd "$(dirname "$0")/.."
secs=${1:-90}
t() { name=$1; cls=$2; give=$3; boxes=${4:-1}
  out=$(RS_LOADOUT=1 RS_GIVE="$give" RS_REDBOXES=$boxes SDL_VIDEODRIVER=dummy ./ragol_pc.exe --save /tmp/rs_no_save.dat --auto "$secs" --fast --seed 7 --class "$cls" 2>&1; echo "exit $?")
  echo "== $name"; echo "$out" | grep -E "^  |exit|run over|loadout"; }
# item numbers = enum order in src/common.h; units = 40 + unit
t Lavis 0 0:8,6:8 &
t BladeDance 0 2:8,4:8 &
t Vjaya 0 1:8,3:8 &
t Justice 4 5:8,7:8 &
t Crush 2 8:8,19:8 &
t Agni 8 9:8,11:8 &
t Dagon 8 12:8,13:8 &
t Indra 8 14:8,15:8 &
t SoulBanish 8 16:8,17:8 &
t FrostChaos 2 20:8,21:8 &
t Electro+RedRing 0 22:8,40:1,27:8,44:1 2 &
t SensePlate+Standstill 0 24:8,43:1,28:8,45:1 2 &
t SpiritGarment+RegenGear 0 23:8,47:1,29:8,44:1 2 &
t DBArmor+InvisibleGuard 0 25:8,46:1,26:8,42:1 2 &
wait
