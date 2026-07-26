# bela-rt — FluCoMa real-time on the Bela Gem (aarch64)

One Bela `render()` project per FluCoMa (Fluid Corpus Manipulation) algorithm, each running the
algorithm in the EVL real-time audio thread and machine-judged: render-thread `bela-audio` ISW==0
(no mode-switch), `underruns`==0, and a per-algo correctness oracle. aarch64 / Cortex-A53 /
EVL-Xenomai, clang-15, built -O2 via distcc (the 512MB board can't compile the heavy Eigen TUs).

This is the aarch64 RT companion to the classic-Bela `scd/` SuperCollider tests in the parent repo.

## Layout (standalone — runs from a fresh clone, no parent/abs paths)
```
projects/rt-<algo>/render.cpp   one RT render per algorithm (36)
projects/<algo>.cpp             standalone correctness-layer programs (host-judged)
harness/run-ml-flucoma-rt-proof.sh   deploy -> build(-O2/distcc) -> run -> sample evl -> JUDGE
harness/ml-flucoma-rt-check.py       per-algo correctness oracle + asserts ISW==0 + underruns==0
harness/run-flucoma-suite-proof.sh + flucoma-suite-check.py   the standalone .cpp suite
harness/run-all-ml-flucoma-rt.sh     re-judge every rt-* (local proof snapshot)
harness/stage-flucoma-headers.sh     fetch+stage the pinned deps to the board (reproducible)
harness/distcc-host-bin/             host llvm@15 wrappers (distcc MUST be version-matched to clang-15.0.6)
RT-CHECKLIST.md  docs/cpu-perf.md     status + per-algo CPU/RT cost
```

The sibling `../verification/` lane asks the next question — does a heavy stage leave room for a
SECOND instance (the shape of a declicked swap) — and reuses this lane's build environment:
`harness/stage-flucoma-headers.sh` and `harness/distcc-host-bin/`. It uses the canon names
(`verification/{harnesses,subjects}/`); the pre-canon `harness/` and `projects/` here are recorded
debt, not something to fix in passing. See `../verification/README.md`.

## Run from a fresh clone
```bash
export BELA_BOARD=root@<gem-ip>
brew install llvm@15                              # distcc host compiler MUST match board clang-15.0.6
harness/stage-flucoma-headers.sh                  # fetch + stage flucoma-core/Eigen-3.4.0/HISSTools@f3292ad/Spectra/foonathan
harness/run-ml-flucoma-rt-proof.sh rt-spectralshape   # one algo
harness/run-all-ml-flucoma-rt.sh                  # all -> machine-judged green count
```

## Honest status (see RT-CHECKLIST.md)
34 machine-judged green (per-block RT: ISW=0 + underruns=0 + correct oracle). 2 open, NOT faked:
- `rt-hpss` [~] — RT-clean but its complex 3-mask output won't reconstruct through the read (recon_err≈1.0).
- `rt-batchspectral` [batch~] — GriffinLim/NMFCross/NMFMorph link + ran in combined form; the dedicated
  run hits an unresolved Bela_initAudio crash. (batch objects are off-RT by nature — run in setup().)
