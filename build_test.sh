#!/bin/bash
# Test exe with the balance hooks (-DRS_BENCH), not shipped: build_test.sh [srcdir] [out.exe]
# defaults: src, rs_test.exe (relative paths start at the project folder)
set -e
. "$(dirname "$0")/tools/env.sh"
in_msys2 build_test.sh "$@"
cd "$PROJ"
src=${1:-src}; out=${2:-rs_test.exe}
bash tools/version.sh > /dev/null
gcc -O2 -g -Wall -Wno-unused-function -DRS_BENCH $(sdl2-config --cflags) -o "$out" "$src"/{main,audio,gfx,data,game,menus,recipes,pssp,pcpaths,rgpu}.c $(sdl2-config --libs | sed s/-mwindows//) -lm -lshell32 -lole32
echo "built $out from $src"
