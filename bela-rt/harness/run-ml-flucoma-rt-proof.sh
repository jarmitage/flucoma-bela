#!/usr/bin/env bash
# run-ml-flucoma-rt-proof.sh — deploy a flucoma RT Bela project (setup()+render() running a Fluid
# algo on the EVL audio thread) to the Gem, build it native against the staged flucoma headers +
# foonathan lib, run it, sample EVL mode-switches mid-run, pull the capture. New-bar oracle:
# RT-safe (bela-audio ISW=0, underruns=0) + correct captured output + per-algo CPU%.
# usage: run-ml-flucoma-rt-proof.sh <project-subdir-name>   (under projects/ml-flucoma/)
# env:   BELA_BOARD (default root@bela.local)
set -euo pipefail
NAME="${1:?need project subdir, e.g. rt-spectralshape}"
BOARD="${BELA_BOARD:-root@bela.local}"
BASE="$(cd "$(dirname "$0")/.." && pwd)"
SRC="$BASE/projects/$NAME"
RUN_ID="$(date -u +%Y-%m-%dT%H-%M-%SZ)-$NAME"
OUT="$BASE/artifacts/$RUN_ID"; mkdir -p "$OUT"
BB=/root/flucoma-build
echo "run-id: $RUN_ID  board: $BOARD  project: $NAME"

# flucoma include + link flags (headers staged by run-flucoma-suite-proof.sh at $BB)
# -O2 is REQUIRED for RT (at -O0 the per-hop FFT misses the deadline -> underruns). -O2 flucoma
# TUs OOM-kill cc1plus on the 512MB board, so codegen offloads via distcc to the host. distcc
# REQUIRES a VERSION-MATCHED compiler: the host distcc-host-bin wrappers MUST point at llvm@15
# (board is clang-15.0.6; a mismatched host LLVM fails on arm_neon builtins). The foonathan lib
# is also built host-clang via distcc (memory/build-distcc) so its ABI matches the -O2 objects.
INC="-I$BB/inc -I$BB/inc/hisstools -I$BB/memory/include/foonathan -I$BB/memory/build-distcc/src"
CPP="-std=c++17 -O2 -DEIGEN_DONT_VECTORIZE $INC"
HOSTIP_D="${BOARD#*@}"; HOSTIP_D="${HOSTIP_D%.*}.1"

# 0. ensure host distccd is up on the board's host-IP (wrappers must be llvm@15)
BINDIR="$BASE/harness/distcc-host-bin"; chmod +x "$BINDIR"/* 2>/dev/null || true
if ! pgrep -f "distccd.*--listen $HOSTIP_D" >/dev/null 2>&1; then
  PATH="$BINDIR:$PATH" nohup /opt/homebrew/bin/distccd --no-detach --daemon \
    --allow "${BOARD#*@}" --enable-tcp-insecure --listen "$HOSTIP_D" --port 3632 \
    --log-file "$OUT/distccd.log" >/dev/null 2>&1 &
  sleep 2
fi

# 0b. ensure the host-clang (distcc) foonathan lib exists (ABI-matched to the -O2 objects)
ssh "$BOARD" "cd $BB && if ! ls memory/build-distcc/src/libfoonathan_memory-*.a >/dev/null 2>&1; then \
   export DISTCC_HOSTS=$HOSTIP_D DISTCC_FALLBACK=0; \
   cmake -S memory -B memory/build-distcc -DCMAKE_BUILD_TYPE=Release \
     -DCMAKE_CXX_COMPILER=distcc-clang++ -DCMAKE_C_COMPILER=distcc-clang \
     -DCMAKE_CXX_FLAGS='-O2 -mcpu=cortex-a53' \
     -DFOONATHAN_MEMORY_BUILD_EXAMPLES=OFF -DFOONATHAN_MEMORY_BUILD_TESTS=OFF >/dev/null 2>&1; \
   cmake --build memory/build-distcc --target foonathan_memory -j3 >/dev/null 2>&1; fi" || true

# 1. DEPLOY
ssh "$BOARD" "mkdir -p ~/Bela/projects/$NAME"
rsync -az --delete --exclude build/ --exclude capture.f32 "$SRC/" "$BOARD:Bela/projects/$NAME/"

# 2. BUILD at -O2 via distcc (CXX override; codegen on the matched host llvm@15)
echo "== build (-O2, distcc -> host llvm@15) =="
ssh "$BOARD" "cd ~/Bela && export DISTCC_HOSTS=$HOSTIP_D DISTCC_FALLBACK=0; \
   LIB=\$(ls $BB/memory/build-distcc/src/libfoonathan_memory-*.a); \
   make PROJECT=$NAME clean >/dev/null 2>&1 || true; \
   make PROJECT=$NAME AT= CXX=distcc-clang++ CC=distcc-clang CPPFLAGS='$CPP' LDLIBS=\"\$LIB\" 2>&1" \
   | tee "$OUT/build.log" | grep -iE "error:|killed|Linking|Building" | head -20 || true

# 3. RUN + EVL SAMPLE
echo "== run + evl sample =="
ssh "$BOARD" "cd ~/Bela && scripts/stop_running.sh >/dev/null 2>&1 || true; rm -f projects/$NAME/capture.f32" || true
ssh "$BOARD" "cd ~/Bela && make PROJECT=$NAME run CL='-p 128' 2>&1" >"$OUT/run.log" 2>&1 &
RUNPID=$!
sleep 4
ssh "$BOARD" "evl ps -l" >"$OUT/evl-ps.txt" 2>&1 || true
wait "$RUNPID" || true

# 4. PULL capture + extract result line
scp -q "$BOARD:Bela/projects/$NAME/capture.f32" "$OUT/capture.f32" 2>/dev/null || echo "WARN: no capture"
grep -h '_RESULT' "$OUT/run.log" 2>/dev/null | tail -1 | tee "$OUT/result.txt"

# 5. JUDGE — programmatic oracle + RT invariants (correctness, ISW==0 on the render thread,
#    underruns==0). Exits non-zero on any failure, so a bad oracle/ISW/underrun FAILS the run
#    (not just prints). This is the real verification; "it ran" is not a pass.
echo "== verdict =="
uv run "$BASE/harness/ml-flucoma-rt-check.py" "$OUT"; JUDGE=$?
echo "$OUT"
exit $JUDGE
