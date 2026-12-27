#!/bin/bash
# Dev helper: builds the Xbox target into whichever of test_a.iso / test_b.iso is NOT open in xemu
# (xemu locks the loaded ISO) and prints its Windows path for Machine > Load Disc.
. "$(dirname "$0")/env.sh"; in_msys2 tools/testiso.sh "$@"; cd "$PROJ"; PATH="$NXDK_DIR/bin:$PATH"
for n in test_a test_b; do
  if [ ! -f $n.iso ] || ( : >> $n.iso ) 2>/dev/null; then
    rm -f $n.iso; make -j8 GEN_XISO=$n.iso CXBE="$PROJ/tools/cxbe.sh" 2>&1 | grep -iE "error|warning: [^.]" ; cygpath -m "$PROJ/$n.iso"; exit 0
  fi
done
echo "both test ISOs locked"; exit 1
