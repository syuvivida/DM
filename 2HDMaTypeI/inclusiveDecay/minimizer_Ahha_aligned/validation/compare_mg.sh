#!/bin/bash
# Minimizer model vs the three MadGraph runs in /Users/yush/2HDMa/MG5_aMC_v3_5_7/gg_hhxx_2HDMI (extra options are passed on)
# args per run: mA ma --eval sinp tanb lam3 laP1 laP2 mH+- mH ; MadGraph cross section [pb]
cd "$(dirname "$0")/.."
while IFS=: read -r name args mg; do
  x=$(./minimize_Ahha_aligned $args "$@" 2>/dev/null | grep "^Effective" | awk '{print $NF}')
  echo "$name  minimizer $x pb   MadGraph $mg pb   MG/minimizer $(awk -v a="$mg" -v b="$x" 'BEGIN{printf "%.3f", a/b}')"
done <<RUNS
run_01:230 100 --eval 0.05 2.35 2 0 0 500 500:0.035271
run_02:460 100 --eval 0.05 2.35 2 0 0 460 260:3.7972e-05
run_03:230 100 --eval 0.2 5 2 0 0 700 700:0.086568
RUNS
