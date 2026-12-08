#!/usr/bin/env python3
"""MadGraph cross section of every finished point -> mg_xsec.csv, compared with the minimizer.
The Pythia8 card forces h -> b b~, so the 4b + MET sample has sigma x BR(h->bb)^2 (SM value 0.5824)."""
import csv, glob, os, re

HERE = os.path.dirname(os.path.abspath(__file__))
PROC = os.path.join(HERE, "..", "gg_hhxx_2HDMI")
BR_HBB = 0.5824
out = []
for r in csv.DictReader(open(os.path.join(HERE, "cards", "summary.csv"))):
    banners = sorted(glob.glob(os.path.join(PROC, "Events", r["tag"], "*banner.txt")), key=os.path.getmtime)
    m = banners and re.search(r"Integrated weight \(pb\)\s*:\s*([0-9.eE+-]+)", open(banners[-1]).read())
    if not m:
        continue
    mg = float(m.group(1)) * 1e3
    delphes = bool(glob.glob(os.path.join(PROC, "Events", r["tag"], "*delphes_events.root")))
    out.append([r["tag"], r["mA"], r["ma"], "%.5g" % mg, r["minimizer_xsec_fb"],
                "%.3f" % (mg / float(r["minimizer_xsec_fb"])), "%.5g" % (mg * BR_HBB ** 2), int(delphes)])
head = ["tag", "mA", "ma", "mg_xsec_fb", "minimizer_xsec_fb", "mg_over_minimizer", "xsec_4b_SMhbb_fb", "has_delphes"]
with open(os.path.join(HERE, "mg_xsec.csv"), "w", newline="") as f:
    csv.writer(f).writerows([head] + out)
for row in [head] + out:
    print(("%-22s" + "%-8s" * 2 + "%-18s" * 5) % tuple(row[:8]))
