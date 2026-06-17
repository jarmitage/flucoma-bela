#!/usr/bin/env python3
# /// script
# requires-python = ">=3.9"
# ///
# ml-flucoma-rt-check.py — PROGRAMMATIC judge for the ml-flucoma RT renders. Reads an artifact dir
# (run.log + evl-ps.txt) and ASSERTS, with a real per-algo correctness oracle plus the two RT
# invariants, exiting non-zero on any failure (so the harness can fail, not just print):
#   (1) correctness: the RT_*_RESULT value matches the algo's expected oracle (centroid~=440, etc).
#   (2) RT-safe: the RENDER thread `bela-audio` (exact, NOT bela-audio-fifo) shows ISW == 0.
#   (3) deadline: underruns == 0.
# usage: ml-flucoma-rt-check.py <artifact-dir>
import sys, os, re

art = sys.argv[1]
run = open(os.path.join(art, "run.log")).read() if os.path.exists(os.path.join(art,"run.log")) else ""
evl = open(os.path.join(art, "evl-ps.txt")).read() if os.path.exists(os.path.join(art,"evl-ps.txt")) else ""
fails = []
def need(cond, label):
    print(f"  {'ok ' if cond else 'FAIL'} {label}")
    if not cond: fails.append(label)

def g(pat):
    m = re.search(pat, run); return m

# ---- (2) ISW on the RENDER thread: exact 'bela-audio' at end-of-line, NOT 'bela-audio-fifo' ----
# columns: CPU PID SCHED PRIO ISW CTXSW SYS RWA STAT TIMEOUT %CPU CPUTIME WCHAN NAME
isw_rows = [ln for ln in evl.splitlines() if re.search(r'\bbela-audio$', ln.strip())]
if isw_rows:
    cols = isw_rows[-1].split()
    try: need(int(cols[4]) == 0, f"render-thread bela-audio ISW={cols[4]} (must be 0)")
    except Exception: need(False, f"bela-audio row unparseable: {isw_rows[-1][:60]}")
else:
    need(False, "no exact 'bela-audio' render-thread row in evl-ps.txt (ISW unverifiable)")

# ---- (3) underruns from the RESULT line ----
m = re.search(r"underruns=(\d+)", run)
need(m is not None and int(m.group(1)) == 0, f"underruns={m.group(1) if m else '?'} (must be 0)")

# ---- (1) per-algo correctness oracle, keyed by the RT_*_RESULT token present ----
def f1(name):
    m = re.search(name + r"=([-\d.eE+]+)", run); return float(m.group(1)) if m else None

if "RT_SPECTRALSHAPE_RESULT" in run:  need(abs((f1("last_centroid") or 1e9)-440) <= 15, f"SpectralShape centroid={f1('last_centroid')} ~=440")
elif "RT_PITCH_RESULT" in run:        need(abs((f1("last_pitch") or 1e9)-440)<=12 and (f1("last_conf") or 0)>0.5, f"Pitch={f1('last_pitch')} conf={f1('last_conf')}")
elif "RT_LOUDNESS_RESULT" in run:     need(abs((f1("last_loudness") or 1e9)+9.72)<=1.5 and abs((f1("last_peak") or 1e9)+6.02)<=1.5, f"Loudness={f1('last_loudness')} peak={f1('last_peak')}")
elif "RT_CHROMA_RESULT" in run:       need(g(r"dominant_bin=\d") is not None, "Chroma dominant_bin present (stable pitch class)")
elif "RT_MEL_RESULT" in run:          need(g(r"peak_band=\d") is not None, "MelBands peak_band present")
elif "RT_MFCC_RESULT" in run:         need(f1("c0") is not None and abs(f1("c0"))>1e-6, f"MFCC c0={f1('c0')} (nonzero cepstral)")
elif "RT_AMP_RESULT" in run:          need(f1("last_env") is not None, f"AmpFeature env={f1('last_env')} (finite)")
elif "RT_ONSET_RESULT" in run:        need(f1("last_odf") is not None, f"OnsetFeature odf={f1('last_odf')} (finite)")
elif "RT_RUNNINGSTATS_RESULT" in run: need(abs((f1("mean") or 1e9)-0.3536)<=0.02 and (f1("std") or 9)<0.05, f"RunningStats mean={f1('mean')} std={f1('std')} (RMS of 0.5 sine, steady)")
elif "RT_HPS_RESULT" in run:          need(abs((f1("f0") or 1e9)-440)<=30, f"HPS f0={f1('f0')} ~=440 (harmonic signal)")
elif "RT_SINEFEATURE_RESULT" in run:  need(abs((f1("top_peak") or 1e9)-440)<=12, f"SineFeature top_peak={f1('top_peak')} ~=440")
elif "RT_NOVELTY_RESULT" in run:      need(f1("last_novelty") is not None, f"NoveltyFeature novelty={f1('last_novelty')} (finite)")
elif "RT_MULTISTATS_RESULT" in run:   need(abs((f1("mean") or 1e9)-0.3536)<=0.02, f"MultiStats mean={f1('mean')} ~=RMS 0.354")
elif "RT_AMPGATE_RESULT" in run:      need(0.4 < (f1("gate_high_frac") or -1) < 1.0, f"AmpGate high_frac={f1('gate_high_frac')} (gate opened on the tone)")
elif "RT_AMPSLICE_RESULT" in run:     need((f1("triggers") or 0) >= 1, f"AmpSlice triggers={f1('triggers')} (>=1 on the event)")
elif "RT_ONSETSLICE_RESULT" in run:   need((f1("triggers") or 0) >= 1, f"OnsetSlice triggers={f1('triggers')} (>=1)")
elif "RT_NOVELTYSLICE_RESULT" in run: need((f1("triggers") or 0) >= 1, f"NoveltySlice triggers={f1('triggers')} (>=1)")
elif "RT_TRANSIENTSLICE_RESULT" in run: need((f1("trigger_blocks") or 0) >= 1, f"TransientSlice trigger_blocks={f1('trigger_blocks')} (>=1 on clicks)")
elif "RT_HPSS_RESULT" in run:         need((f1("recon_err") if f1("recon_err") is not None else 9) < 0.05, f"HPSS recon_err={f1('recon_err')} (h+p+r partitions input, <0.05)")
elif "RT_NMF_RESULT" in run:          need((f1("act_tone") or 0) > 3*max(f1("act_flat") or 0, 1e-6), f"NMF act_tone={f1('act_tone')} >> act_flat={f1('act_flat')} (matched the tone)")
elif "RT_TRANSIENTEXTRACTION_RESULT" in run: need((f1("recon_err") if f1("recon_err") is not None else 9) < 0.2, f"TransientExtraction recon_err={f1('recon_err')} (transients+residual ~= input)")
elif "RT_AUDIOTRANSPORT_RESULT" in run: need((f1("morph_energy") or 0) > 1e-3, f"AudioTransport morph_energy={f1('morph_energy')} (nonzero morphed output)")
elif "RT_SINEEXTRACTION_RESULT" in run: need(abs((f1("sines_resid_partition") or 9)-1.0) < 0.1, f"SineExtraction partition={f1('sines_resid_partition')} (sines+residual ~= input)")
elif "RT_NORM_RESULT" in run:         need(-0.01 <= (f1("last_norm") if f1("last_norm") is not None else 9) <= 1.01, f"Normalize out={f1('last_norm')} in [0,1]")
elif "RT_STD_RESULT" in run:          need(f1("last_std") is not None, f"Standardize out={f1('last_std')} (finite)")
elif "RT_ROBUST_RESULT" in run:       need(f1("last_rob") is not None, f"RobustScale out={f1('last_rob')} (finite)")
elif "RT_KMEANS_RESULT" in run:       need(g(r"cluster=\d") is not None, "KMeans cluster assigned (stable)")
elif "RT_SKMEANS_RESULT" in run:      need(g(r"cluster=\d") is not None, "SKMeans cluster assigned (stable)")
elif "RT_KDTREE_RESULT" in run:       m=re.search(r"nn_id=(\d+)",run); need(m is not None and 0<=int(m.group(1))<=5, f"KDTree nn_id={m.group(1) if m else '?'} (valid neighbour)")
elif "RT_KNNCLASS_RESULT" in run:     need(re.search(r"class=B", run) is not None, "KNNClassifier class=B (feature near high cluster)")
elif "RT_KNNREG_RESULT" in run:       need(abs((f1("pred") or 1e9)-10) <= 2, f"KNNRegressor pred={f1('pred')} ~=10 (high-cluster target)")
elif "RT_PCA_RESULT" in run:          need(f1("proj") is not None and abs(f1("proj"))>1e-6, f"PCA proj={f1('proj')} (nonzero projection)")
elif "RT_MLP_RESULT" in run:          y,e=f1("y"),f1("expected"); need(y is not None and abs(y)>0.01 and (e is None or abs(y-e)<=0.6), f"MLP y={y} expected~={e} (learned y=x0+x1, nonzero+close)")
elif "RT_BATCHSPECTRAL_RESULT" in run:
    flags = dict(re.findall(r"(\w+)=(\d)\b", run.split("RT_BATCHSPECTRAL_RESULT",1)[1]))
    need(all(flags.get(k)=="1" for k in ["GriffinLim","NMFCross","NMFMorph"]), f"batch spectral objects all ran (off-RT): {flags}")
elif "RT_UMAP_RESULT" in run:         need(re.search(r"UMAP=1", run) is not None, "UMAP trained + transformPoint finite")
elif "RT_BATCHML_RESULT" in run:
    flags = dict(re.findall(r"(\w+)=(\d)\b", run.split("RT_BATCHML_RESULT",1)[1]))
    need(all(flags.get(k)=="1" for k in ["MDS","DataSetQuery","Grid"]), f"batch dataset objects all ran (off-RT): {flags}")
else:
    need(False, "no recognised RT_*_RESULT line in run.log")

print("PASS" if not fails else f"FAIL ({len(fails)} oracle/RT-invariant failures)")
sys.exit(0 if not fails else 1)
