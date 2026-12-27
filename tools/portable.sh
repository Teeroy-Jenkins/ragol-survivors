#!/bin/bash
# Builds the portable Windows version: dist/RagolSurvivors-<version>/ (exe + SDL DLLs + assets + readme + patch notes) and
# dist/RagolSurvivors-<version>.zip. The version is the newest "Version x.y.z" line in patchnotes.txt (user 2026-12-11: add
# an entry at the top of patchnotes.txt for every build, then run this).
# Run: build_portable.bat, or tools/portable.sh in any bash
set -e
. "$(dirname "$0")/env.sh"
in_msys2 tools/portable.sh "$@"
cd "$PROJ"
ver=$(bash tools/version.sh)   # also writes src/version.h (title screen); stops here when there is no version line
make -f Makefile.pc RagolSurvivors.exe
name=RagolSurvivors-$ver
out=dist/.new/$name   # made here, then swapped in: someone may be playing from dist/$name
rm -rf dist/.new
mkdir -p $out/assets
cp -f RagolSurvivors.exe $out/
# runtime DLLs: SDL2.dll (sdl2-compat) + SDL3.dll, which it loads at run time, plus everything they import from mingw64
# (SDL3.dll needs libiconv-2.dll); collected recursively, so the folder runs on a PC without MSYS2
cp -f SDL2.dll SDL3.dll $out/
todo="RagolSurvivors.exe SDL2.dll SDL3.dll"
while [ -n "$todo" ]; do
  next=""
  for f in $todo; do
    src=$out/$f; [ -f "$src" ] || src=$f
    for d in $(objdump -p "$src" | awk '/DLL Name/ {print $3}'); do
      if [ -f "/mingw64/bin/$d" ] && [ ! -f "$out/$d" ]; then cp -f "/mingw64/bin/$d" $out/; next="$next $d"; fi
    done
  done
  todo=$next
done
# every asset the Xbox ISO gets (Makefile ASSET_FILES: *.dat, ground_*.bmp, arena_*.bmp, *.adx), so a new stage is never left out (0.8.0 missed the Mine)
for f in $(cd assets && ls *.dat ground_*.bmp arena_*.bmp *.adx 2>/dev/null); do cp -f assets/$f $out/assets/; done
cp -f tools/portable_readme.txt $out/README.txt
cp -f patchnotes.txt $out/patchnotes.txt
rm -f dist/$name.zip
/c/Windows/System32/tar.exe -a -c -f dist/$name.zip -C dist/.new $name
# is a game running from that folder (any path to it, this one or the junction)? Then it stays as it is and only the zip is new
running=$(powershell.exe -NoProfile -Command "@(Get-Process | Where-Object { \$_.Path -like '*\\dist\\$name\\*' }).Count" | tr -d '\r')
if [ "$running" != 0 ]; then
  echo "dist/$name is in use (game running?): left as it is, only the zip is new. Close the game and run this again for the folder."
else
  rm -rf dist/$name; mv $out dist/$name; ls -la dist/$name
fi
rm -rf dist/.new
ls -la dist/$name.zip
echo "portable $ver: dist/$name.zip"
