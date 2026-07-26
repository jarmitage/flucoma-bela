# flucoma-core descriptor suite (native aarch64 on the Bela Gem)

One C++ program per Fluid algorithm, each exercising the COMPLETE flucoma-core C++ API for that
algorithm (construct, set all params, process, read all outputs) and VERIFIED on the Gem by a
meta-verify oracle (capture + independent host-judge). Built on the proven native-on-board lane
(no container) — see `bela-ml-flucoma`. Roadmap = `submodules/flucoma-bela/scd/FlucomaBelaTests`
(SC names are the inventory only; these examples are C++).

Build + verify all: `BELA_BOARD=root@<ip> verification/harnesses/run-flucoma-suite-proof.sh`
(judge: `verification/harnesses/flucoma-suite-check.py`).

## Status (mirrors FlucomaBelaTests checklist; [x]=proven on Gem, [/]=started-upstream, [ ]=todo)

Real-time descriptors:
- [x] FluidSpectralShape  — `spectralshape.cpp`  STFT->magnitude->SpectralShape; 7 stats; centroid 440.15 Hz on a 440 sine (oracle: centroid~=440)
- [x] FluidPitch          — `pitch.cpp`          STFT->magnitude->YINFFT; pitch 442.1 Hz, confidence 0.94 on a 440 sine (oracle: pitch~=440)
- [x] FluidAmpFeature     — `ampfeature.cpp`     Envelope per-sample (fast-slow dB = transient detector); silence->sine onset 131 vs steady 7 (19x) (oracle: onset>>steady)
- [x] FluidOnsetFeature   — `onsetfeature.cpp`   OnsetDetectionFunctions per-frame ODF; silence->tone onset 47.9 vs steady 0 (oracle: onset>>steady)
- [x] FluidLoudness       — `loudness.cpp`       audio frame -> [loudness,truePeak]; 0.5 sine -> -9.74 LUFS / -6.01 dB (exact)
- [x] FluidChroma         — `chroma.cpp`         STFT->mag->12 chroma; A4 bin0 vs C5 bin3 (distinct pitch classes, 3-semitone=3-bin)
- [x] FluidMelBands       — `melbands.cpp`       STFT->mag->40 mel bands; 440Hz band4 < 4kHz band21 (rises with freq)
- [x] FluidMFCC           — `mfcc.cpp` (MelBands->DCT): 13 cepstral coeffs; gain shifts c0 (d=38) but c1..12 gain-INVARIANT (max_d=0.0000) = textbook cepstral property. Built via distcc (host cc1plus; OOMs on-board).
- [ ] the rest of the RT inventory (AmpGate, AmpSlice, HPSS, NMFFilter/Match/Morph,
      NoveltyFeature/Slice, OnsetSlice, Sines, Stats, Transient(s)/Slice, and the DataSet/ML
      tools KDTree/KMeans/KNN/MLP/PCA/...)

Data / ML objects (operate on RealMatrix datasets — light TUs, no FFT; crisp deterministic oracles):
- [x] FluidNormalize     — `normalization.cpp`  fit dataset -> map to [0,1]; min->0, mid->0.5, max->1 exact (err 0)
- [x] FluidStandardize   — `standardization.cpp`  fit dataset -> zero-mean/unit-var; output col mean 0 std 1 exact (err 0)
- [x] FluidKMeans       — `kmeans.cpp`  FluidDataSet -> train(k=2)/vq()/getMeans(); 2 separated groups -> exact split + centroids (0.33,0.33)&(10.33,10.33). Built via distcc.
- [x] FluidRobustScale   — `robustscaling.cpp`  fit -> (in-median)/IQR; median->0 exact, monotonic out=[-1,-0.5,0,0.5,1]
- [x] FluidKDTree       — `kdtree.cpp`  KDTree(dataset) + kNearest; q near (0,0)->p0 d0.141, near (10,10)->p3 (exact NN). distcc.
- [ ] KNNClassifier/Regressor, PCA, MLP, MDS, UMAP (B4 ongoing)

Buffer-based descriptors (FluidBuf*): [ ] todo.

13 descriptors are PROVEN ([x] = a committed RESULT in a GREEN consolidated run): the 7 spectral
(SpectralShape, Pitch, AmpFeature, OnsetFeature, Loudness, Chroma, MelBands) + Normalize + Standardize + RobustScale + KMeans + KDTree + MFCC.
They cover every input-prep shape: FFT-magnitude, per-sample, per-frame-internal-FFT, audio-frame
direct, and RealMatrix/dataset. All 11 RESULTs are committed in one green consolidated run
(artifact 2026-06-17T18-32-49Z-flucoma-suite (13 green)); KMeans + MFCC compiled via distcc (host codegen).

Build note: MFCC (and the heavy ML/decomposition TUs) OOM-kill cc1plus on the 512MB board, so
they compile via distcc (codegen offloaded to the host; the host distcc compiler must be
VERSION-MATCHED to the board's clang-15.0.6 — `brew install llvm@15` — see distcc-setup.sh, else
arm_neon builtins fail); the light TUs compile board-locally with clang-15 (matching
libfoonathan_memory.a — distcc's host-clang .o hit a link-ABI mismatch with the board-built lib).
Extending = add `<name>.cpp` exercising its full API + a host-judge clause. Not faking the
unchecked rows — roadmap, proven-as-feasible, [x] only on a committed green run.

## The shared build (per bela-ml-flucoma)

clang-15 native on the board: `-std=c++17 -mcpu=cortex-a53 -mtune=cortex-a53 -DEIGEN_DONT_VECTORIZE
-I inc -I inc/hisstools -I memory/include/foonathan -I memory/build/src <name>.cpp -o <name>
$(ls memory/build/src/libfoonathan_memory-*.a)`. Deps: flucoma-core + Eigen + HISSTools(@f3292ad,
the pinned tag with include/fft/) + foonathan/memory(built on-board) + spectra. ~30 MB on board.
