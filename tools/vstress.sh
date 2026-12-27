#!/bin/bash
# Draw-budget stress test (2026-12-19, PERF_GOVERNOR_DRAFT.md): the heaviest known builds, headless with the GPU on and the
# Xbox vertex budget (RS_MAXV=32768). Per scenario: the peak world vertices against the world budget (75% after the UI
# reserve), the most draws dropped in a frame, the share of frames at detail level 3, and the 3 biggest categories.
# PASS = nothing dropped and level 3 held for at most 10% of the frames. Exit 1 if any scenario fails. Run before a release.
# Usage: tools/vstress.sh [exe] [only-this-scenario]
cd "$(dirname "$0")/.."
root=$(pwd -W 2>/dev/null || pwd)
exe=${1:-ragol_pc.exe}; case "$exe" in /*|?:*) ;; *) exe="$root/$exe";; esac
only=$2
maxv=32768; wbud=$((maxv * 75 / 100))
work=$(mktemp -d)
FI="51:0,34:0,39:0,33:0,19:1"   # run #26 (0.9.6, 19:07, 14,314 kills): Final Impact, Baranz, Frost Chaos, Justice, D-trap evolved
# name | class | env | args
scen=(
  "fimpact|6|RS_GIVE=51:8,34:8,39:8,33:8,19:8|--auto 1200 --seed 3"
  "bazooka2|6|RS_SOLO=6:0,42:2,63:0,8:0,21:0,20:0|--auto 1230 --seed 5"
  "crowd|4|RS_CROWD=380 RS_CROWD_HP=20000 RS_GIVE=8:8,11:8,42:8|--auto 90 --seed 9"
  "farlla|8|RS_CROWD=380 RS_CROWD_HP=20000 RS_MAG=0:200 RS_CROWD_PB=0 RS_CROWD_PB_EVERY=1.5 RS_GIVE=9:8,11:8|--auto 60 --seed 9"   # 0.9.8.4: rings of flames, one cast after the other
  "golla|8|RS_CROWD=380 RS_CROWD_HP=20000 RS_MAG=2:200 RS_CROWD_PB=2 RS_CROWD_PB_EVERY=1.5 RS_GIVE=9:8,11:8|--auto 60 --seed 9"
  "pilla|8|RS_CROWD=380 RS_CROWD_HP=20000 RS_MAG=3:200 RS_CROWD_PB=3 RS_CROWD_PB_EVERY=1.5 RS_GIVE=9:8,11:8|--auto 60 --seed 9"
  "endless|0|RS_ENDLESS_NOW=1|--auto 330 --seed 7"
  "falz|6|RS_AREA=3 RS_ARENA=1 RS_SOLO=$FI|--auto 150 --seed 11"
  "ult_late|6|RS_DIFF=3 RS_T0=900 RS_SOLO=$FI|--auto 190 --seed 13"   # Ultimate late waves (2026-12-20)
  "ult_falz5|6|RS_DIFF=3 RS_AREA=3 RS_ARENA=1 RS_FZPHASE=5 RS_BOSSHP=0.02 RS_SOLO=$FI|--auto 120 --seed 11"   # Ultimate Falz phase 5
)
for s in "${scen[@]}"; do
  IFS='|' read -r name cls envs args <<< "$s"
  [ -n "$only" ] && [ "$only" != "$name" ] && continue
  mkdir -p "$work/$name/shots"
  ( cd "$work/$name" && env RS_GPU=1 RS_GOD=1 RS_VSTAT=1 RS_MAXV=$maxv $envs timeout 2400 "$exe" $args --fast --class $cls --save save.dat --assets "$root/assets" > out.log 2> err.log ) &
done
wait
fail=0
for s in "${scen[@]}"; do
  IFS='|' read -r name cls envs args <<< "$s"
  [ -n "$only" ] && [ "$only" != "$name" ] && continue
  log="$work/$name/err.log"
  if ! grep -q "peak frame:" "$log"; then echo "$name  no vstat output  FAIL"; fail=1; continue; fi
  line=$(awk -v wb=$wbud '
    /peak frame:/ {
      for (i = 1; i <= NF; i++) {
        if ($i == "dropped" && $(i+1) == "peak") { d = $(i+2) + 0; if (d > dp) dp = d }
      }
      w = 0; split("", c)
      for (i = 1; i <= NF; i++) if ($i ~ /^(ground|pickups|shadows|enemies|spheres|sorted|shots|parts|fx|nums)$/) { c[$i] = $(i+1) + 0; w += $(i+1) }
      if (w > pw) { pw = w; top = ""; for (k = 0; k < 3; k++) { b = ""; for (n in c) if (!(n in used) && (b == "" || c[n] > c[b])) b = n; used[b] = 1; top = top (k ? "," : "") b " " c[b] }; delete used }
    }
    / detail L0 / { for (i = 1; i <= NF; i++) if ($i ~ /^L[0-3]$/) { lv[substr($i, 2)] += $(i+1) } }
    END {
      tot = lv[0] + lv[1] + lv[2] + lv[3]; l3 = tot > 0 ? lv[3] * 100 / tot : 0
      printf "peak_world=%d/%d (%d%%) dropped_peak=%d L3_time=%.1f%% top=%s|%d|%.1f", pw, wb, pw * 100 / wb, dp, l3, top, dp, l3
    }' "$log")
  IFS='|' read -r text dp l3 <<< "$line"
  if [ "$dp" -eq 0 ] && awk -v x="$l3" 'BEGIN { exit !(x <= 10) }'; then r=PASS; else r=FAIL; fail=1; fi
  echo "$name  $text  $r"
done
rm -rf "$work"
exit $fail
