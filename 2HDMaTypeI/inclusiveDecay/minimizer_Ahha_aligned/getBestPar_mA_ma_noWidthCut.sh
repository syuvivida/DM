#!/bin/bash
# Best parameters over the (mA, ma) plane -> bestPar_aligned_Ahha_noWidthCut.dat. Extra options are passed to the minimizer.
cd "$(dirname "$0")"
out=bestPar_aligned_Ahha_noWidthCut.dat
echo "# mA ma mH mHc sinp tanb lam3 laP1 laP2 xsec[pb] sigma_hha[pb] BR_Aha BR_achichi GA/mA GH/mH drho maxLambda GammaA3body allowed unit/8pi bounded_margin" > $out
for mA in ${MA_LIST:-250 300 350 400 450 500 600 700 800}; do
  for ma in ${Ma_LIST:-50 100 140 200}; do
    ./minimize_Ahha_aligned_noWidthCut $mA $ma "$@" 2>/dev/null | grep '^RESULT' | cut -d' ' -f2- >> $out
    tail -1 $out
  done
done
