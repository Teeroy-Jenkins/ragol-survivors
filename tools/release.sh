#!/bin/bash
# Puts the files for a GitHub release in dist/release/. Run build.sh all and tools/portable.sh first.
#   RagolSurvivors-<version>-PC.zip           the portable Windows version, as tools/portable.sh made it
#   RagolSurvivors-<version>-Xbox.zip         the ISO + a readme
#   RagolSurvivors-<version>-build-files.zip  the source files made from PSO's data, which are not in the repository
# All of them hold PSO art or music: for a private repository only.
set -e
. "$(dirname "$0")/env.sh"
cd "$PROJ"
ver=$(bash tools/version.sh); name=RagolSurvivors-$ver; out=dist/release
for f in "dist/$name.zip" RagolSurvivors.iso; do [ -f "$f" ] || { echo "$f is missing: build first"; exit 1; }; done
grep -aq "Ver. $ver" bin/default.xbe || { echo "bin/default.xbe is not version $ver: run build.sh xbox"; exit 1; }
[ RagolSurvivors.iso -nt bin/default.xbe ] || { echo "RagolSurvivors.iso is older than bin/default.xbe: run build.sh xbox"; exit 1; }
mkdir -p $out
rm -f $out/$name-PC.zip $out/$name-Xbox.zip $out/$name-build-files.zip
zip() { /c/Windows/System32/tar.exe -a -c -f "$@"; }
cp "dist/$name.zip" $out/$name-PC.zip
cp tools/xbox_readme.txt $out/README.txt
zip $out/$name-Xbox.zip RagolSurvivors.iso -C $out README.txt
rm -f $out/README.txt
zip $out/$name-build-files.zip -C src chime_ephinea.h font_pixel.h ragol.ico
ls -la $out
