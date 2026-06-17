#!/usr/bin/env python3
# /// script
# requires-python = ">=3.9"
# ///
# flucoma-suite-check.py — judge the flucoma-core descriptor suite (native-aarch64 on the Gem).
# Independent host oracle per descriptor, against a known 440 Hz sine / silence->tone step:
#   SpectralShape : spectral centroid ~= 440 Hz (a pure tone's centroid sits at the tone)
#   Pitch         : detected pitch ~= 440 Hz
#   AmpFeature    : (fast-slow) envelope onset spike >> steady tail  (transient detector)
#   OnsetFeature  : ODF at the silence->tone onset >> steady-tone frames
# usage: flucoma-suite-check.py <combined-output.txt>
import sys, re
txt = open(sys.argv[1]).read()
ok_all, results = True, []
def need(cond, label):
    global ok_all; ok_all = ok_all and cond; results.append(f"  {'ok ' if cond else 'MISS'} {label}")

m = re.search(r"SS_RESULT .* centroid=([-\d.]+)", txt)
if m: c=float(m.group(1)); need(abs(c-440)<=15, f"SpectralShape centroid={c:.2f} (~440, tol 15)")
else: need(False, "SpectralShape: no SS_RESULT")

m = re.search(r"PITCH_RESULT .* pitch=([-\d.]+) confidence=([-\d.]+)", txt)
if m: p,conf=float(m.group(1)),float(m.group(2)); need(abs(p-440)<=10 and conf>0.5, f"Pitch pitch={p:.2f} conf={conf:.2f} (~440 tol10, conf>0.5)")
else: need(False, "Pitch: no PITCH_RESULT")

m = re.search(r"AMP_RESULT onset_peak=([-\d.]+) steady_peak=([-\d.]+)", txt)
if m: on,st=float(m.group(1)),float(m.group(2)); need(on>3*max(st,1e-6) and on>10, f"AmpFeature onset={on:.1f} >> steady={st:.1f} (>3x, >10)")
else: need(False, "AmpFeature: no AMP_RESULT")

m = re.search(r"ONSET_RESULT onset_odf=([-\d.]+) steady_odf=([-\d.]+)", txt)
if m: on,st=float(m.group(1)),float(m.group(2)); need(on>10*max(st,1e-9) and on>1, f"OnsetFeature onset={on:.2f} >> steady={st:.2f} (>10x, >1)")
else: need(False, "OnsetFeature: no ONSET_RESULT")

m = re.search(r"LOUDNESS_RESULT .* loudness=([-\d.]+) peak=([-\d.]+)", txt)
if m: l,pk=float(m.group(1)),float(m.group(2)); need(abs(l+9.72)<=1.0 and abs(pk+6.02)<=1.0, f"Loudness loudness={l:.2f}(~-9.72) peak={pk:.2f}(~-6.02)")
else: need(False, "Loudness: no LOUDNESS_RESULT")

ch={}
for mm in re.finditer(r"CHROMA_RESULT tag=(\w+) .* peak_bin=(\d+) peak_frac=([-\d.]+)", txt):
    ch[mm.group(1)]=(int(mm.group(2)), float(mm.group(3)))
if "A4" in ch and "C5" in ch:
    a,c=ch["A4"],ch["C5"]; need(a[0]!=c[0] and a[1]>0.15 and c[1]>0.15, f"Chroma A4 bin={a[0]} frac={a[1]:.2f} != C5 bin={c[0]} frac={c[1]:.2f} (distinct, dominant)")
else: need(False, "Chroma: missing A4/C5")

ml={}
for mm in re.finditer(r"MEL_RESULT tag=(\w+) .* peak_band=(\d+)", txt):
    ml[mm.group(1)]=int(mm.group(2))
if "low" in ml and "high" in ml:
    need(ml["high"]>ml["low"], f"MelBands low band={ml['low']} < high band={ml['high']} (rises with freq)")
else: need(False, "MelBands: missing low/high")

m = re.search(r"NORM_RESULT max_abs_err=([-\d.eE+]+)", txt)
if m: e=float(m.group(1)); need(e<1e-6, f"Normalize max_abs_err={e:.1e} (~0: min->0/mid->0.5/max->1)")
else: need(False, "Normalize: no NORM_RESULT")

m = re.search(r"STD_RESULT .* max_\|col_mean\|=([-\d.eE+]+) max_\|col_std-1\|=([-\d.eE+]+)", txt)
if m: mm,ss=float(m.group(1)),float(m.group(2)); need(mm<1e-6 and ss<1e-6, f"Standardize col_mean~{mm:.1e} col_std-1~{ss:.1e} (zero-mean/unit-var)")
else: need(False, "Standardize: no STD_RESULT")

m = re.search(r"KMEANS_RESULT .* lowSame=(\d) hiSame=(\d) sep=(\d) lowC=\(([-\d.]+),([-\d.]+)\) hiC=\(([-\d.]+),([-\d.]+)\)", txt)
if m:
    ls,hs,sp=int(m.group(1)),int(m.group(2)),int(m.group(3))
    lc=(float(m.group(4)),float(m.group(5))); hc=(float(m.group(6)),float(m.group(7)))
    cok = abs(lc[0]-0.333)<0.05 and abs(lc[1]-0.333)<0.05 and abs(hc[0]-10.333)<0.05 and abs(hc[1]-10.333)<0.05
    need(ls and hs and sp and cok, f"KMeans split groups (low/hi same, separated) + centroids {lc} {hc} (~0.33/10.33)")
else: need(False, "KMeans: no KMEANS_RESULT")

m = re.search(r"MFCC_RESULT .* d_c0=([-\d.]+) max_d_c1to12=([-\d.]+)", txt)
if m: dc0,dmx=float(m.group(1)),float(m.group(2)); need(dc0>10 and dmx<0.01, f"MFCC d_c0={dc0:.1f}(energy>10) c1..12 gain-invariant d={dmx:.4f}(<0.01)")
else: need(False, "MFCC: no MFCC_RESULT")

m = re.search(r"ROBUST_RESULT median_out=([-\d.eE+]+) .* monotonic=(\d)", txt)
if m: mo,mn=float(m.group(1)),int(m.group(2)); need(abs(mo)<1e-6 and mn==1, f"RobustScale median->{mo:.1e}(~0) monotonic={mn}")
else: need(False, "RobustScale: no ROBUST_RESULT")

m = re.search(r"KDTREE_RESULT .* loOK=(\d) hiOK=(\d)", txt)
if m: need(int(m.group(1))==1 and int(m.group(2))==1, "KDTree NN: low-query->low-group point, high-query->high-group point (exact)")
else: need(False, "KDTree: no KDTREE_RESULT")

print("\n".join(results))
print("PASS — flucoma-core descriptor suite correct on the Gem" if ok_all else "FAIL")
sys.exit(0 if ok_all else 1)
