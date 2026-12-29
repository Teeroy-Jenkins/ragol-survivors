#!/bin/bash
# Stands in for nxdk's cxbe (Makefile). main.exe holds the full paths of the source files it was built from, in nxdk's checks
# for errors, and so the builder's user name. They are overwritten here with a neutral path of the same length, then the real
# cxbe makes default.xbe. Usage: as cxbe; the last argument is the exe.
set -e
exe=${@: -1}
node=$(command -v node || echo "/c/Program Files/nodejs/node.exe")
"$node" -e '
const fs = require("fs"), [exe, dev] = process.argv.slice(1);
const b = fs.readFileSync(exe); let n = 0;
for (const from of [dev, dev.replace(/\//g, "\\")]) {
  const to = Buffer.from(from.slice(0, 3) + "build".padEnd(from.length - 3, "_").slice(0, from.length - 3)), f = Buffer.from(from);
  for (let i = b.indexOf(f); i >= 0; i = b.indexOf(f, i + 1)) { to.copy(b, i); n++; }
}
if (n) fs.writeFileSync(exe, b);
console.log("[ PATHS    ] " + n + " build paths replaced");
' "$exe" "$(cygpath -m "$DEV")"
[ -x "$NXDK_DIR/tools/cxbe/cxbe" ] || make -C "$NXDK_DIR/tools/cxbe"
"$NXDK_DIR/tools/cxbe/cxbe" "$@"
# the title and image for dashboards (this script runs from nxdk's makefile, so the project is found by its own path)
here=$(cd "$(dirname "$0")/.." && pwd); for a in "$@"; do case $a in -OUT:*) xbe=${a#-OUT:};; esac; done
img=$here/src/titleimage.xbx
[ -f "$img" ] || { echo "src/titleimage.xbx is missing: it is in the release's build-files zip (README.md, \"Building\")" >&2; rm -f "$xbe"; exit 1; }
"$node" "$here/tools/xbetitle.js" "$xbe" "$img" || { rm -f "$xbe"; exit 1; }
