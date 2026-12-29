#!/bin/bash
# Puts the files for a GitHub release in dist/release/. Run build.sh all and tools/portable.sh first.
#   RagolSurvivors-<version>-PC.zip           the portable Windows version, as tools/portable.sh made it
#   RagolSurvivors-<version>-Xbox.zip         the ISO + a readme
#   RagolSurvivors-<version>-XboxHDD.zip      the same game as the folder "Ragol Survivors", for the hard drive of a modded console + a readme
#                                             (also left unpacked in dist/RagolSurvivors-<version>-XboxHDD/)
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
rm -f $out/$name-PC.zip $out/$name-Xbox.zip $out/$name-XboxHDD.zip $out/$name-build-files.zip
zip() { /c/Windows/System32/tar.exe -a -c -f "$@"; }
cp "dist/$name.zip" $out/$name-PC.zip
cp tools/xbox_readme.txt $out/README.txt
zip $out/$name-Xbox.zip RagolSurvivors.iso -C $out README.txt
rm -f $out/README.txt
hdd=dist/$name-XboxHDD; rm -rf $hdd; mkdir -p "$hdd/Ragol Survivors/assets"
cp bin/default.xbe "$hdd/Ragol Survivors/"; cp bin/assets/* "$hdd/Ragol Survivors/assets/"   # (not .stamp, the build's own mark)
cp tools/xboxhdd_readme.txt $hdd/README.txt
zip $out/$name-XboxHDD.zip -C $hdd "Ragol Survivors" README.txt
zip $out/$name-build-files.zip -C src chime_ephinea.h font_pixel.h ragol.ico titleimage.xbx
ls -la $out
