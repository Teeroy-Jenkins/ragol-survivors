#!/bin/bash
# Builds both targets: build.sh [xbox|pc|all]. From Windows: double-click build.bat. Where nxdk is looked for: tools/env.sh
set -e
. "$(dirname "$0")/tools/env.sh"
in_msys2 build.sh "$@"
cd "$PROJ"
what=${1:-all}
bash tools/version.sh > /dev/null   # src/version.h for the title screen
# a file another program holds open (xemu keeps the ISO it booted, a running game keeps its exe/DLLs) can't be rewritten
locked() { [ -f "$1" ] && ! { : >> "$1"; } 2>/dev/null; }
if [ "$what" = pc ] || [ "$what" = all ]; then
  if locked ragol_pc.exe; then echo "ragol_pc.exe is in use (game still running?) - close it and build again"; exit 1; fi
  make -f Makefile.pc
  # runtime DLLs for the PC exe
  # (SDL2.dll is sdl2-compat: it loads SDL3.dll at run time, which needs libiconv - copy those too)
  for d in $(ldd ragol_pc.exe /mingw64/bin/SDL3.dll | grep -i mingw64 | awk '{print $3}' | sort -u); do cp -u "$d" . ; done
  cp -u /mingw64/bin/SDL3.dll .
fi
if [ "$what" = xbox ] || [ "$what" = all ]; then
  iso=RagolSurvivors.iso
  if locked "$iso"; then
    iso=RagolSurvivors_new.iso
    echo "RagolSurvivors.iso is in use (open in xemu?) - writing $iso instead"
    if locked "$iso"; then echo "$iso is in use too - close xemu and build again"; exit 1; fi
  fi
  PATH="$NXDK_DIR/bin:$PATH" make -j8 GEN_XISO=$iso CXBE="$PROJ/tools/cxbe.sh"
  echo "Xbox ISO: $iso"
fi
