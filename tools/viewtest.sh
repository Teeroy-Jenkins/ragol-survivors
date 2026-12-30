#!/bin/bash
# Screen shapes on PC (0.9.9.4, ASPECT_DRAFT.md): tools/viewtest.sh [exe]   (default ragol_pc.exe; under a minute, 10 at a time)
#   fit    window -> picture and frame size, for common monitors and odd windows
#   click  a click on a pause row / beside the picture lands on the right button (the real SDL events and mapping)
#   cycle  the view changes size every 7 frames in runs, boss rooms and menus: no crash, nothing written outside it
#   portal the boss portal opens outside the view
# Exit 1 if anything fails. Pictures of a shape: RS_VIEW=3440x1440 ragol_pc.exe --auto .. --shots .. ; RS_HOTS=1 outlines the buttons.
export PATH=/mingw64/bin:/usr/bin:$PATH SDL_VIDEODRIVER=dummy
cd "$(dirname "$0")/.."; root=$(pwd -W 2>/dev/null || pwd)
X=${1:-ragol_pc.exe}; case "$X" in /*|?:*) ;; *) X="$root/$X";; esac
export X AS="$root/assets" D=$(mktemp -d)
game() { n=$1; shift; mkdir -p "$D/$n/shots"; cd "$D/$n"; }   # its own folder: no save of anyone's is touched
fit() { game fit; got=$(RS_VIEWTEST="$1" "$X" --save none.dat --auto 1 2>/dev/null | tr -d '\r'); want="VIEW $1 picture $2 frame $3"
  [ "$got" = "$want" ] && echo "PASS fit $1" || echo "FAIL fit: got '$got', want '$want'"; }
click() { game click_$1_${2//,/_}; got=$(RS_WINLOG=1 RS_VIEW=$1 RS_CLICK=$2,700 RS_PAUSE=10 timeout 50 "$X" --assets "$AS" --save none.dat --fast --seed 7 --auto 12 2>&1 | sed -n 's/^click .*button \(-\{0,1\}[0-9]*\).*/\1/p')
  [ "$got" = "$3" ] && echo "PASS click $1 at $2" || echo "FAIL click $1 at $2: button '$got', want $3"; }
cycle() { n=$1; args=$2; shift 2; game $n; env RS_VIEWCYCLE=7 "$@" timeout 58 "$X" --assets "$AS" --save none.dat --fast --seed 7 $args >log.txt 2>&1; r=$?
  [ $r = 0 ] && ! grep -q GUARD log.txt && echo "PASS cycle $n" || echo "FAIL cycle $n: exit $r, $(grep -m1 GUARD log.txt)"; }
portal() { game portal_$1_$2; l=$(RS_AREA=$1 RS_VIEW=$2 RS_PORTALTEST=1 timeout 50 "$X" --assets "$AS" --save none.dat --fast --seed 5 --auto 3 2>/dev/null | grep -m1 PORTALTEST | tr -d '\r')
  case "$l" in *", 0 on bad floor, 0 in view") echo "PASS portal area $1 $2";; *) echo "FAIL portal area $1 $2: $l";; esac; }
export -f game fit click cycle portal
{
  while read -r w p f; do echo "fit $w $p $f"; done <<< "854x480 854x480+0+0 854x480
1280x720 1280x720+0+0 854x480
1366x768 1366x768+0+0 854x480
1920x1080 1920x1080+0+0 854x480
2560x1440 2560x1440+0+0 854x480
3840x2160 3840x2160+0+0 854x480
1280x800 1280x800+0+0 854x534
1920x1200 1920x1200+0+0 854x534
2560x1600 2560x1600+0+0 854x534
2256x1504 2256x1504+0+0 854x570
2560x1080 2560x1080+0+0 1138x480
3440x1440 3440x1440+0+0 1146x480
3840x1600 3840x1600+0+0 1152x480
5120x1440 3456x1440+832+0 1152x480
1600x1200 1600x1066+0+67 854x568
1080x1920 1080x720+0+600 854x570
0x0 0x0+0+0 854x480"
  # the pause page's rows, top to bottom: 0 Resume, 1 Recipes, 2 Options, 3 Quit run
  for c in "1920x1080 960,316 1" "1920x1080 760,316 -1" "1920x1200 900,378 1" "1920x1200 900,560 3" "3440x1440 1600,426 1" "3440x1440 1600,546 2" "5120x1440 2450,426 1" "5120x1440 600,426 -1" "1600x1200 800,410 1"; do echo "click $c"; done
  for a in 0 1 2 3; do
    echo "cycle field$a '--auto 15 --class $a' RS_GPU=0 RS_AREA=$a RS_MAG=0:20 RS_T0=500 RS_HP=99999"
    echo "cycle boss$a '--auto 15 --class 8' RS_GPU=0 RS_AREA=$a RS_ARENA=1 RS_HP=99999"
    echo "cycle ult$a '--auto 12 --class 4' RS_GPU=0 RS_DIFF=3 RS_AREA=$a RS_ARENA=1 RS_HP=99999"
    echo "cycle gpu$a '--auto 5 --class 8' RS_GPU=1 RS_AREA=$a RS_ARENA=1 RS_HP=99999"
    for v in 3840x1600 1500x1000; do echo "portal $a $v"; done
  done
  for m in 0 1 2 3 4 6 7 8 9 10; do echo "cycle menu$m '--auto 1' RS_GPU=0 RS_MENU=$m RS_MENU_HOLD=1"; done
  echo "cycle levelup '--auto 40 --class 8' RS_GPU=0 RS_HOLD_PICK=1"
  echo "cycle pause '--auto 12' RS_GPU=0 RS_PAUSE=10"
  echo "cycle pauserec '--auto 12' RS_GPU=0 RS_PAUSE=10 RS_PAUSE_RECIPES=1"
  echo "cycle redbox '--auto 14' RS_GPU=0 RS_REDBOXES=1 RS_GIVE=0:8,40:3 RS_HOLD_PICK=1"
} | tr '\n' '\0' | xargs -0 -P 10 -I{} bash -c '{}' | sort > "$D/res.txt"
grep -v '^PASS' "$D/res.txt"; p=$(grep -c '^PASS' "$D/res.txt"); t=$(wc -l < "$D/res.txt")
echo "viewtest: $p of $t pass"; cd "$root"; rm -rf "$D"; [ "$p" = "$t" ]
