# Signal samples g g > h1 h1 xd xd~ (aligned 2HDM+a) with the minimizer's best parameters

Process directory `../gg_hhxx_2HDMI` (`g g > h1 h1 xd xd~ [noborn=QCD]`, Pseudoscalar_2HDMI-aligned), Pythia8 with
h1 -> b b~, Delphes. Its run, Pythia8 and Delphes cards are those of `workdir_AHhhaa_4b`. No MadSpin.

```bash
cd /Users/yush/2HDMa/withPythia8D/MG5_aMC_v3_5_7/minimizer_mc_aligned
python3 make_cards_aligned.py              # all 36 points; or --top 10, --points "400:100,350:50", --nevents N
bash cards/run_all.sh                      # restartable; or: bash cards/run_all.sh mA400_ma100_aligned
python3 collect_xsec.py                    # MadGraph cross sections vs minimizer -> mg_xsec.csv
```

- `bestPar_aligned_Ahha.dat` here is a copy of the minimizer's table (8 Dec 2026). Copy it again after a new scan.
- Run names: `mA<mA>_ma<ma>_aligned`; output in `../gg_hhxx_2HDMI/Events/<name>/`, Delphes file `*delphes_events.root`.
- Normalise the 4b + MET sample to `xsec_4b_SMhbb_fb` of `mg_xsec.csv` (MadGraph sigma x 0.5824^2).
- The run card uses PDF 303600 (NNPDF31), the minimizer's production table nn23lo1: expect MadGraph and the minimizer
  to differ in normalisation. Use the MadGraph value.
- Disk: about 1 GB of Delphes output per 10000 events.
- `analysis_hhMET/hhmet_sensitivity.py` does not find these samples yet (it looks for `workdir_AHhhaa_4b/Events/mA*_mH*_decayed_1`).
