#!/usr/bin/env bash
# run-flucoma-headroom-proof.sh — M2 board proof (owed-measurements rung, tinycl
# progress-log.md): FluCoMa heavy-stage dual-run headroom for a declicked swap. Deploys one
# flucoma-headroom-<stage> project (te|ts|at), builds it on the flucoma-bela distcc/-O2 lane
# (headers staged at /root/flucoma-build by ../../bela-rt/harness/stage-flucoma-headers.sh; host
# distccd on the board's subnet .1 with llvm@15 wrappers), runs it at -p 128 (~16 s: phase A
# one instance, phase B two), samples evl ps DURING PHASE B, and judges with
# flucoma-headroom-check.py (validity: phase A clean vs cpu-perf.md; verdict HEADROOM/REFUTED
# banked either way). assert-oracle.sh is deliberately NOT used here: phase-B underruns are the
# experiment's subject, not a run failure — the checker owns the oracle.
#
# ATTENDED. Wedge -> stop and report, no retry.
# usage: run-flucoma-headroom-proof.sh <te|ts|at>
# env:   BELA_BOARD (default root@192.168.7.2 — bela-gem-1, the .7 distcc subnet)
#        BELA_UMBRELLA_ROOT (default <repo>/../.. — where artifacts/ and the shared kit live)
# board-side paths live under $BB; a paths check drives this with
#   HARNESS_PATH_SKIP="OUT DST PROJ CDST BB"
set -euo pipefail

STAGE="${1:?need stage: te|ts|at}"
case "$STAGE" in te|ts|at) ;; *) echo "unknown stage '$STAGE' (te|ts|at)"; exit 2 ;; esac

# Graduated lane (2026-07-26): the headroom subjects and flucoma-headroom-check.py moved here from
# the metabela umbrella, so HARNESS stays local. The shared proving kit and verification/artifacts/
# stay in the umbrella and are reached back for, never copied — two oracles that drift apart while
# both report PASS is what the shared kit exists to prevent.
FBREPO="$(cd "$(dirname "$0")/../.." && pwd)"
UMBRELLA="${BELA_UMBRELLA_ROOT:-$(cd "$FBREPO/../.." && pwd)}"
KIT=""
for d in harnesses harness; do
  if [ -d "$UMBRELLA/verification/$d" ]; then KIT="$UMBRELLA/verification/$d"; break; fi
done
[ -f "$KIT/harness-common.sh" ] || { echo "FAIL: shared proving kit absent under $UMBRELLA/verification (set BELA_UMBRELLA_ROOT)"; exit 1; }
source "$KIT/harness-common.sh"
# harness-common.sh derives HARNESS and REPO from the sourcing script's own directory. HARNESS is
# right — the checker came with this lane. REPO is not: artifacts/ lives in the umbrella, so point
# REPO there and address this repo's own subjects and bela-rt lane through FBREPO.
REPO="$UMBRELLA"

NAME="flucoma-headroom-$STAGE"
SRC="$FBREPO/verification/subjects/$NAME"
FBRT="$FBREPO/bela-rt"
BOARD="${BELA_BOARD:-root@192.168.7.2}"
RUN_ID="$(harness_run_id "$NAME")"
OUT="$REPO/verification/artifacts/$RUN_ID"
BB=/root/flucoma-build
mkdir -p "$OUT"
echo "run-id: $RUN_ID  board: $BOARD  project: $NAME"

harness_preflight "$BOARD"

# flucoma include + link flags (the flucoma-bela lane, verbatim: -O2 required for RT; codegen
# offloads via distcc to the version-matched host llvm@15 — see the umbrella's distcc-setup.sh
# gotcha header)
INC="-I$BB/inc -I$BB/inc/hisstools -I$BB/memory/include/foonathan -I$BB/memory/build-distcc/src"
CPP="-std=c++17 -O2 -DEIGEN_DONT_VECTORIZE $INC"
HOSTIP_D="${BOARD#*@}"; HOSTIP_D="${HOSTIP_D%.*}.1"

# 0. stage the flucoma headers if the board lacks them (idempotent; this repo's own bela-rt script)
if ! ssh "$BOARD" "ls $BB/inc/flucoma/algorithms/public/TransientExtraction.hpp" >/dev/null 2>&1; then
  echo "== staging flucoma headers to $BOARD:$BB (bela-rt/harness/stage-flucoma-headers.sh) =="
  BELA_BOARD="$BOARD" "$FBRT/harness/stage-flucoma-headers.sh" | tee "$OUT/stage.log"
fi

# 0-mem. the foonathan/memory SOURCE tree (stage-flucoma-headers.sh clones it host-side to
# /tmp/fc but stages only inc/ — the June lane's memory/ rsync was ad-hoc, so do it here).
# Guarded: never re-rsync once present (re-touching sources invalidates the cmake cache and
# re-runs the slow OOM-prone "container node sizes" probe — the suite proof's warning).
if ! ssh "$BOARD" "test -d $BB/memory/include" >/dev/null 2>&1; then
  echo "== staging foonathan/memory sources to $BOARD:$BB/memory =="
  [ -d /tmp/fc/memory ] || { echo "FATAL: /tmp/fc/memory missing (stage-flucoma-headers.sh not run?)"; exit 1; }
  rsync -az /tmp/fc/memory/ "$BOARD:$BB/memory/"
fi

# 0a. host distccd on this board's subnet .1 (llvm@15 masquerade wrappers — this repo's own
# vendored copy, which the bela-rt lane's -O2 harnesses already use)
BINDIR="$FBRT/harness/distcc-host-bin"; chmod +x "$BINDIR"/* 2>/dev/null || true
if ! pgrep -f "distccd.*--listen $HOSTIP_D" >/dev/null 2>&1; then
  PATH="$BINDIR:$PATH" nohup /opt/homebrew/bin/distccd --no-detach --daemon \
    --allow "${BOARD#*@}" --enable-tcp-insecure --listen "$HOSTIP_D" --port 3632 \
    --log-file "$OUT/distccd.log" >/dev/null 2>&1 &
  sleep 2
fi

# 0b. the distcc-built foonathan lib (ABI-matched to the -O2 objects)
ssh "$BOARD" "cd $BB && if ! ls memory/build-distcc/src/libfoonathan_memory-*.a >/dev/null 2>&1; then \
   export DISTCC_HOSTS=$HOSTIP_D DISTCC_FALLBACK=0; \
   cmake -S memory -B memory/build-distcc -DCMAKE_BUILD_TYPE=Release \
     -DCMAKE_CXX_COMPILER=distcc-clang++ -DCMAKE_C_COMPILER=distcc-clang \
     -DCMAKE_CXX_FLAGS='-O2 -mcpu=cortex-a53 -Wno-gnu-line-marker' \
     -DFOONATHAN_MEMORY_BUILD_EXAMPLES=OFF -DFOONATHAN_MEMORY_BUILD_TESTS=OFF >/dev/null 2>&1; \
   cmake --build memory/build-distcc --target foonathan_memory -j3 >/dev/null 2>&1; fi"
ssh "$BOARD" "ls $BB/memory/build-distcc/src/libfoonathan_memory-*.a" >/dev/null 2>&1 \
    || { echo "FATAL: foonathan lib did not build (check distccd + $OUT/distccd.log)"; exit 1; }

# 1. DEPLOY
ssh "$BOARD" "mkdir -p ~/Bela/projects/$NAME"
rsync -az --delete --exclude build/ "$SRC/" "$BOARD:Bela/projects/$NAME/"

# 2. BUILD at -O2 via distcc
echo "== build (-O2, distcc -> host llvm@15) =="
ssh "$BOARD" "cd ~/Bela && export DISTCC_HOSTS=$HOSTIP_D DISTCC_FALLBACK=0; \
   LIB=\$(ls $BB/memory/build-distcc/src/libfoonathan_memory-*.a); \
   make PROJECT=$NAME clean >/dev/null 2>&1 || true; \
   make PROJECT=$NAME AT= CXX=distcc-clang++ CC=distcc-clang CPPFLAGS='$CPP' LDLIBS=\"\$LIB\" 2>&1" \
   | tee "$OUT/build.log" | grep -iE "error:|killed|Linking|Building" | head -20 || true

# 3. RUN (~16 s self-stop) + evl sample DURING PHASE B (phase A is the first ~8 s)
echo "== run (phase A ~8 s single, phase B ~8 s dual) + phase-B evl sample =="
ssh "$BOARD" "cd ~/Bela && scripts/stop_running.sh >/dev/null 2>&1 || true" || true
ssh "$BOARD" "cd ~/Bela && make PROJECT=$NAME run CL='-p 128' 2>&1" >"$OUT/run.log" 2>&1 &
RUNPID=$!
sleep 12
ssh "$BOARD" "evl ps -l" >"$OUT/evl-ps-phaseb.txt" 2>&1 || true   # sanctioned mid-run 2nd session
wait "$RUNPID" || true

# 4. RESULT + JUDGE (the checker owns validity AND the HEADROOM/REFUTED verdict)
grep -h 'FLUCOMA_HEADROOM_RESULT' "$OUT/run.log" 2>/dev/null | tail -1 | tee "$OUT/result.txt"
echo "== verdict =="
uv run "$HARNESS/flucoma-headroom-check.py" "$OUT/result.txt" "$OUT/evl-ps-phaseb.txt" "$OUT/run.log" \
    | tee "$OUT/verdict.txt"
echo "$OUT"
