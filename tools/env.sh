# Sourced by the build scripts and the test scripts. Sets, and exports:
#   DEV       the folder that holds nxdk (default: %USERPROFILE%\dev; set RAGOL_DEV for another place)
#   NXDK_DIR  nxdk (default: $DEV/nxdk)
#   PROJ      this project by a path without spaces, because nxdk's makefiles break on spaces. When the folder's own path has
#             some, that is the junction $DEV/ragol-survivors (README.md, "Building")
_here=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
DEV=${RAGOL_DEV:-$(cygpath -u -F 40)/dev}   # 40 = the user folder ($USERPROFILE is empty in an MSYS2 shell started from Git Bash)
export NXDK_DIR=${NXDK_DIR:-$DEV/nxdk}
case $_here in
  *" "*) PROJ=$DEV/ragol-survivors
    if [ ! -f "$PROJ/tools/env.sh" ]; then
      echo "This folder's path has spaces, which nxdk can't handle. Make a junction to it once, in a command prompt:" >&2
      echo "  mklink /J \"$(cygpath -w "$PROJ")\" \"$(cygpath -w "$_here")\"" >&2
      exit 1
    fi;;
  *) PROJ=$_here;;
esac
export DEV PROJ
mkdir -p "$PROJ/shots"   # the game writes its test screenshots there

# in_msys2 <script> [args]: started from Git Bash or a double-click (no MSYS2 MinGW64 toolchain here) -> run it again inside MSYS2
in_msys2() {
  if [ -x /mingw64/bin/gcc.exe ] && [ -x /usr/bin/make ]; then export MSYSTEM=MINGW64 PATH="/mingw64/bin:/usr/bin:$PATH"; return; fi
  if [ -x /c/msys64/usr/bin/bash.exe ]; then
    MSYS_NO_PATHCONV=1 exec /c/msys64/usr/bin/bash.exe -lc 'exec "$0" "$@"' "$PROJ/$1" "${@:2}"
  fi
  echo 'MSYS2 not found at C:\msys64 (needs MinGW64 gcc + make + SDL2)' >&2; exit 1
}
