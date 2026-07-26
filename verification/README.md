# verification/ — the FluCoMa headroom lane

The dual-instance **headroom** experiment: not "does this algo run RT-clean" (that is `bela-rt/`,
one `rt-<algo>` render per algorithm) but "does a heavy stage leave room for a SECOND instance" —
whether a declicked swap, which dual-runs old and new across the crossfade, can afford to run both
sides at once.

Directory names are the ecosystem canon (`/bela-verify`'s `glossary` reference).

```
harnesses/run-flucoma-headroom-proof.sh   deploy -> build(-O2/distcc) -> phase A/B run -> evl -> JUDGE
harnesses/flucoma-headroom-check.py       validity gate + HEADROOM/REFUTED verdict (+ --selftest)
subjects/flucoma-headroom-te/             TransientExtraction  (+ diag-cyc.cpp.txt, the cntvct probe)
subjects/flucoma-headroom-ts/             TransientSlice (TransientSegmentation)
subjects/flucoma-headroom-at/             AudioTransport
```

## Run it

```bash
export BELA_BOARD=root@192.168.7.2                 # gem-1 by default; the .7 distcc subnet
verification/harnesses/run-flucoma-headroom-proof.sh te     # or ts | at
uv run verification/harnesses/flucoma-headroom-check.py --selftest    # board-free negative controls
```

ATTENDED — a wedge means stop and report, never retry. Each subject self-stops after ~16 s: phase A
(~8 s, one instance) then phase B (~8 s, two). `evl ps -l` is sampled mid-run, during phase B, from
one sanctioned second session.

The build environment is `bela-rt`'s, used sideways rather than duplicated:
`bela-rt/harness/stage-flucoma-headers.sh` stages the pinned deps to `/root/flucoma-build` on the
board, and `bela-rt/harness/distcc-host-bin/` supplies the version-matched host llvm@15 wrappers
that -O2 codegen offloads to. Stage the headers before a first run on a fresh board.

## Reach-back

The shared proving kit and the run-output tree live in the metabela umbrella and are reached back
for, never copied — two oracles that drift apart while both report PASS is what the shared kit
exists to prevent.

| reached back for | where | resolved by |
|---|---|---|
| `harness-common.sh` (`harness_preflight`, `harness_run_id`) | `metabela:verification/harnesses/` | `KIT`, probed for `harnesses` then `harness` |
| `verification/artifacts/<run-id>/` — the run's dated output | `metabela:verification/` | `REPO`, re-pointed to the umbrella |

Set `BELA_UMBRELLA_ROOT` if this repo is not checked out at `metabela/submodules/flucoma-bela`;
otherwise the umbrella is `<repo>/../..`. With the umbrella absent the harness fails before
touching a board — check that the guard still bites:

```bash
BELA_UMBRELLA_ROOT=/nonexistent-umbrella HARNESS_PATH_SKIP="OUT DST PROJ CDST BB" \
  bash ../../verification/harnesses/harness-paths-check.sh --args "te" \
       verification/harnesses/run-flucoma-headroom-proof.sh    # must FAIL
```

Drop the `BELA_UMBRELLA_ROOT` override for the positive case. `HARNESS_PATH_SKIP` needs the `BB`
addition either way: `BB` is the board-side build root, not a host path.

`assert-oracle.sh` is deliberately NOT called here. Phase-B underruns are the experiment's subject,
not a run failure, so the checker owns the oracle and banks HEADROOM or REFUTED either way.

## Honest status — the lane does not currently reproduce

**No stage has a standing headroom verdict.** The last judged runs, 2026-07-11 on gem-3, were
**INVALID on all three stages**: single-instance phase A never runs clean at `-p 128`, so no
dual-run question is reachable. Evidence is committed with the track that commissioned the
measurement —
`metabela:submodules/tinycl/verification/proofs/2026-07-11T12-{12-26Z-…-ts,15-03Z-…-at,19-34Z-…-te}-gem3/`,
reasoned out in `submodules/tinycl/docs/progress-log.md` § "Owed-measurements verdicts".

Smoothed CPU reproduces the June figures almost exactly (TS 77.3 vs ref ~77, AT 28.2 vs ~28, TE
91.2 vs ~94) — but every stage drops blocks in phase A on the context-FIFO path: TS 1377/1378 hops
at 14.13 ms against a 5.8 ms hop budget, TE 1168 drop lines at ~44.9 ms/hop, AT 270. Meanwhile
`underrunCount` reads 0 throughout.

Two fields on this path are blind, so the checker rests on neither, and its selftest carries a
fixture for each:

1. **`underrunCount`**. An over-budget render drops blocks — `Underrun detected: N blocks dropped
   at <frame> <t>s` in the run log — while `underrunCount` stays 0 and smoothed cpu% saturates
   below 100. Drop lines are a required input, attributed to phases by timestamp.
2. **The `bela-audio` ISW row alone**. The context-FIFO path runs two EVL threads —
   `bela-audio-fifo` (render, fifo 95) and `bela-audio` (I/O, fifo 96) — and a dirty render
   switches modes on the `-fifo` row while the I/O row stays 0 (observed 2026-07-11: ISW 182 vs 0,
   same run). ISW is read from the worst `bela-audio*` row.

The **HEADROOM** take for TransientExtraction still cited elsewhere (gem-1, 2026-07-09, phase-A cpu
90.9% / dual-run 95.4%, underrun delta 0, ISW 0; run copied into
`metabela:submodules/bela-live-bench/mined/2026-07-09T19-02-48Z-flucoma-headroom-te/` as that
bench's B7 row) is **superseded**: it was judged before the drop-line field was closed, and its own
run log carries 2369/2383 drop lines across the 16 s. Under today's checker it judges INVALID.

A future headroom claim owes a clean single-instance lane at `-p 128` first. Candidate variables:
flucoma-core pin drift — now recorded at `0626d7a3438060965231f034eca07b981ec36fc4`, where June's
pin was not — and hop-burst scheduling against the `-p 128` block.

## Scheduled debt — two proving trees in one repo

This tree sits beside `bela-rt/harness/` and `bela-rt/projects/`, which are pre-canon: that lane
graduated 2026-06-17 (`42aa3da`), before the naming canon, and its own scripts use those paths. The
collision is recorded, not resolved — converging the receiving repo's existing tree inside a
migration buys an unverifiable change on the back of a verified one. Rows are scored in
`metabela:docs/2026-07-26_verification-glossary-audit.md`; converging them is this repo's own
campaign.

Do not "fix" `bela-rt/`'s names in passing.
