#!/bin/bash
# The version = the newest "Version x.y.z" line in patchnotes.txt. Writes it to src/version.h (the title screen shows it; only
# when it changed, so nothing is rebuilt for no reason) and prints it (portable.sh). build.sh and portable.sh run this first.
cd "$(dirname "$0")/.." || exit 1
ver=$(grep -m1 -oE "^Version [0-9]+([.][0-9]+){2,3}" patchnotes.txt | cut -d" " -f2)   # x.y.z or x.y.z.w (0.9.4.1)
[ -n "$ver" ] || { echo "patchnotes.txt has no Version x.y.z line" >&2; exit 1; }
line="#define RS_VERSION \"$ver\"   // made by tools/version.sh from patchnotes.txt"
[ "$(cat src/version.h 2>/dev/null)" = "$line" ] || echo "$line" > src/version.h
echo "$ver"
