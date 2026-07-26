# /// script
# requires-python = ">=3.10"
# ///
"""flucoma-headroom-check.py — M2 judge: FluCoMa heavy-stage CPU headroom for a declicked swap
(owed-measurements rung, tinycl progress-log.md). A declicked swap dual-runs two instances
across the crossfade; each flucoma-headroom-* render runs phase A (one instance, ~8 s) then
phase B (two instances, ~8 s) and reports cpu/underruns/liveness per phase.

Design iteration (banked 2026-07-09, before any verdict was trusted): `context->underrunCount`
is BLIND to render-side overruns on the Gem context-FIFO path — an over-budget render drops
blocks ("Underrun detected: N blocks dropped at <frame> <t>s" in the run log) while
underrunCount stays 0 and the smoothed cpu_percent saturates below 100. The discovery runs
(2026-07-09T18-56-41Z / T19-02-48Z flucoma-headroom-te: 2369/2383 drop lines across 16 s,
per-hop cntvct mean 48.7 ms vs the 5.8 ms hop budget) would have judged HEADROOM on the blind
field. The drop lines are therefore a REQUIRED input: the run log is parsed and drops are
attributed to phases by their timestamp.

Validity gate (make-or-break, exit 1): phase A must be CLEAN — zero phase-A drop lines AND
under_a == 0 AND cpu_a within +/-15 points of the cpu-perf.md single-instance reference (else
the rebuilt lane is not the June lane) AND the liveness stat alive. Verdict (exit 0 either way —
banked): **HEADROOM** iff phase-B drop lines == 0 AND underrun delta == 0 AND bela-audio
ISW == 0 (evl sampled during phase B) AND cpu_b < 100; else **REFUTED** — the per-target limit
the v3-ml row asks for.

usage: flucoma-headroom-check.py <result.txt> <evl-ps.txt> <run.log>   exit 0 = VALID (verdict banked), 1 = INVALID
       flucoma-headroom-check.py --selftest                            negative controls (no board)
"""
import re
import sys

PHASE_A_SECONDS = 8.0

REF = {"te": ("TransientExtraction", 94.0), "ts": ("TransientSlice", 77.0),
       "at": ("AudioTransport", 28.0)}
CPU_TOL = 15.0


def parse_result(text):
    line = None
    for ln in text.splitlines():
        if "FLUCOMA_HEADROOM_RESULT" in ln:
            line = ln
    if line is None:
        return None
    d = dict(re.findall(r"(\w+)=([^\s]+)", line))
    try:
        return {"stage": d["stage"], "cpu_a": float(d["cpu_a"]), "stat_a": float(d["stat_a"]),
                "under_a": int(d["under_a"]), "cpu_b": float(d["cpu_b"]),
                "stat_b": float(d["stat_b"]), "under_b": int(d["under_b"])}
    except (KeyError, ValueError):
        return None


def parse_drops(text):
    """Per-phase counts of the context-FIFO drop lines ('... N blocks dropped at <frame> <t>s')."""
    a = b = 0
    for m in re.finditer(r"Underrun detected: \d+ blocks dropped at \d+ ([0-9.]+)s", text):
        if float(m.group(1)) < PHASE_A_SECONDS:
            a += 1
        else:
            b += 1
    return a, b


def parse_isw(text):
    """Worst ISW across the bela-audio* EVL threads; None if no row present.

    On the context-FIFO path the render runs on `bela-audio-fifo` (fifo 95) fed by the I/O
    thread `bela-audio` (fifo 96) — a dirty render switches modes on the -fifo row while the
    I/O row stays 0, so gating on `bela-audio` alone is a blind field (observed 2026-07-11:
    ISW 182 on -fifo, 0 on bela-audio, same run)."""
    worst = None
    for ln in text.splitlines():
        f = ln.split()
        if f and f[-1].startswith("bela-audio"):
            isw = int(f[4])
            worst = isw if worst is None else max(worst, isw)
    return worst


def judge(result_text, evl_text, log_text):
    lines = []
    r = parse_result(result_text)
    if r is None:
        return None, ["INVALID: no parseable FLUCOMA_HEADROOM_RESULT line (crash / setup failed)"]
    name, ref_cpu = REF.get(r["stage"], (None, None))
    if name is None:
        return None, [f"INVALID: unknown stage '{r['stage']}'"]
    drops_a, drops_b = parse_drops(log_text)
    if r["under_a"] != 0 or drops_a != 0:
        lines.append(f"INVALID {name}: phase A dirty (under_a={r['under_a']}, "
                     f"drop lines {drops_a}) — single instance not clean; the lane does not "
                     "reproduce the cpu-perf.md claim")
        return None, lines
    if abs(r["cpu_a"] - ref_cpu) > CPU_TOL:
        lines.append(f"INVALID {name}: cpu_a={r['cpu_a']:.1f} not within +/-{CPU_TOL:.0f} of the "
                     f"cpu-perf.md reference {ref_cpu:.0f} — the rebuilt lane is not the June lane")
        return None, lines
    if r["stat_a"] <= 0.0 and r["stage"] != "te":
        lines.append(f"INVALID {name}: phase-A liveness stat {r['stat_a']} — stage never computed")
        return None, lines
    isw = parse_isw(evl_text)
    if isw is None:
        lines.append(f"INVALID {name}: bela-audio row absent from the phase-B evl capture")
        return None, lines
    delta = r["under_b"] - r["under_a"]
    headroom = (drops_b == 0) and (delta == 0) and (isw == 0) and (r["cpu_b"] < 100.0)
    verdict = "HEADROOM" if headroom else "REFUTED"
    lines.append(f"ok   {name}: phase A clean (cpu {r['cpu_a']:.1f}% vs ref {ref_cpu:.0f}, "
                 f"underruns 0, drop lines 0, stat {r['stat_a']:g})")
    lines.append(f"{verdict} {name}: dual-run cpu {r['cpu_b']:.1f}%, phase-B drop lines "
                 f"{drops_b}, underrun delta {delta}, ISW {isw}, stat {r['stat_b']:g} — "
                 + ("two instances fit: a declicked swap has room"
                    if headroom else
                    "no room to dual-run: a declicked swap of this stage is refuted at -p 128 "
                    "(a shorter fade might still squeak through; banked as the per-target limit)"))
    return verdict, lines


EVL_OK = ("CPU PID SCHED PRIO ISW CTXSW SYS RWA STAT TIMEOUT %CPU CPUTIME WCHAN NAME\n"
          "  3 1831 fifo 95 0 9941 12844 0 D 035 16.8 0:179 - bela-audio\n")
EVL_ISW = EVL_OK.replace(" 95 0 ", " 95 3 ")
# context-FIFO pair: I/O thread (bela-audio) clean, render thread (bela-audio-fifo) dirty —
# the blind field if only the bela-audio row is read
EVL_FIFO_DIRTY = ("CPU PID SCHED PRIO ISW CTXSW SYS RWA STAT TIMEOUT %CPU CPUTIME WCHAN NAME\n"
                  "  2 5031 fifo 95 182 433 685 246 - - 91.8 9:164 - bela-audio-fifo\n"
                  "  3 5032 fifo 96 0 4226 4652 0 D 002.581 2.9 0:242 - bela-audio\n")


LOG_CLEAN = "Running project\nsome unrelated line\n"
LOG_DROPS_A = LOG_CLEAN + "Underrun detected: 38 blocks dropped at 4160 0.009s\n"
LOG_DROPS_B = LOG_CLEAN + "Underrun detected: 38 blocks dropped at 401234 9.102s\n"


def selftest():
    fails = 0

    def res(stage, cpu_a, under_a, cpu_b, under_b, stat_a=0.1, stat_b=0.1):
        return (f"FLUCOMA_HEADROOM_RESULT stage={stage} sr=44100 cpu_a={cpu_a} stat_a={stat_a} "
                f"under_a={under_a} cpu_b={cpu_b} stat_b={stat_b} under_b={under_b}")

    v, _ = judge(res("at", 28.5, 0, 57.0, 0), EVL_OK, LOG_CLEAN)
    if v != "HEADROOM":
        print(f"SELFTEST FAIL: clean dual-run judged {v}, want HEADROOM")
        fails = 1
    v, _ = judge(res("te", 93.0, 0, 100.0, 412), EVL_OK, LOG_CLEAN)
    if v != "REFUTED":
        print(f"SELFTEST FAIL: phase-B underruns judged {v}, want REFUTED")
        fails = 1
    v, _ = judge(res("at", 28.5, 0, 57.0, 0), EVL_ISW, LOG_CLEAN)
    if v != "REFUTED":
        print(f"SELFTEST FAIL: phase-B ISW>0 judged {v}, want REFUTED")
        fails = 1
    v, _ = judge(res("at", 28.5, 0, 57.0, 0), EVL_OK, LOG_DROPS_B)
    if v != "REFUTED":
        print(f"SELFTEST FAIL: phase-B drop lines judged {v}, want REFUTED (the blind-field case)")
        fails = 1
    v, _ = judge(res("at", 28.5, 0, 57.0, 0), EVL_FIFO_DIRTY, LOG_CLEAN)
    if v != "REFUTED":
        print(f"SELFTEST FAIL: dirty bela-audio-fifo row judged {v}, want REFUTED (the "
              "context-FIFO ISW blind field)")
        fails = 1
    v, _ = judge(res("te", 93.0, 7, 100.0, 400), EVL_OK, LOG_CLEAN)
    if v is not None:
        print(f"SELFTEST FAIL: dirty phase A judged {v}, want INVALID")
        fails = 1
    v, _ = judge(res("te", 93.0, 0, 95.0, 0), EVL_OK, LOG_DROPS_A)
    if v is not None:
        print(f"SELFTEST FAIL: phase-A drop lines judged {v}, want INVALID (the blind-field case)")
        fails = 1
    v, _ = judge(res("te", 40.0, 0, 80.0, 0), EVL_OK, LOG_CLEAN)
    if v is not None:
        print(f"SELFTEST FAIL: off-reference cpu_a judged {v}, want INVALID")
        fails = 1
    v, _ = judge("no result line here", EVL_OK, LOG_CLEAN)
    if v is not None:
        print(f"SELFTEST FAIL: absent RESULT judged {v}, want INVALID")
        fails = 1
    if fails == 0:
        print("SELFTEST PASS: HEADROOM on clean dual-run; REFUTED on phase-B drops/underruns/ISW; "
              "INVALID on dirty/off-reference phase A (incl. drop lines) and absent RESULT")
    return fails


def main():
    if len(sys.argv) == 2 and sys.argv[1] == "--selftest":
        sys.exit(selftest())
    if len(sys.argv) != 4:
        print(__doc__)
        sys.exit(2)
    with open(sys.argv[1]) as f:
        result_text = f.read()
    with open(sys.argv[2]) as f:
        evl_text = f.read()
    with open(sys.argv[3], errors="replace") as f:
        log_text = f.read()
    verdict, lines = judge(result_text, evl_text, log_text)
    for ln in lines:
        print(ln)
    print(f"FLUCOMA-HEADROOM: {'INVALID' if verdict is None else verdict}")
    sys.exit(1 if verdict is None else 0)


if __name__ == "__main__":
    main()
