# Per-algo render CPU cost on the Bela Gem (@ -p 128, -O2)

audio-thread CPU% from Bela_cpuMonitoring, fixed 440 Hz workload. verdict = RT headroom.

| algorithm | render CPU% | verdict |
|---|---|---|
| SpectralShape, Pitch, Loudness, Chroma, MelBands, MFCC | 10.8–12.3 | RT-affordable, ample headroom |
| AmpFeature (per-sample), OnsetFeature | ~11 | RT-affordable |
| RunningStats, HPS, SineFeature, NoveltyFeature, MultiStats | 10.8–10.9 | RT-affordable |
| AmpGate, AmpSlice, OnsetSlice, NoveltySlice | 10.8–10.9 | RT-affordable |
| Normalize, Standardize, RobustScale, KMeans, KDTree, KNNClassifier, KNNRegressor, PCA, SKMeans, MLP | 10.8–11.1 | RT-affordable (fit-in-setup / predict-per-block) |
| NMF (fixed-dict activations), SineExtraction | 10.8–10.9 | RT-affordable |
| AudioTransport | ~28 | RT-affordable but ~3x the descriptors (optimal-transport morph) |
| TransientSlice (TransientSegmentation) | ~77 | RT-feasible but LITTLE headroom (LPC) |
| TransientExtraction | ~94 | RT-feasible BARELY — near the deadline ceiling, no headroom |

Findings: per-hop FFT-class algos need a realistic block (-p 128); the LPC transient family is the
heaviest by far (77–94%); Loudness true-peak (4x oversample) underran every hop -> use sample-peak.

## Flagged (honest)
- HPSS [~]: RT-clean (ISW=0, ~11% CPU) but recon_err≈1.0 (complex 3-mask readback unresolved).
- batch objects (MDS/UMAP/GriffinLim/NMFCross/NMFMorph/Grid/DataSetQuery): off-RT, run in setup();
  rt-batchspectral (GriffinLim/NMFCross/NMFMorph) has an unresolved Bela_initAudio crash in the dedicated run.
