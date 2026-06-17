#!/usr/bin/env bash
# run-flucoma-suite-proof.sh — build + verify the flucoma-core C++ descriptor SUITE NATIVELY on
# the Gem (no container). One program per Fluid algorithm in verification/projects/flucoma-suite/,
# each exercising the COMPLETE C++ API; judged by flucoma-suite-check.py against a known 440 Hz
# sine / silence->tone step. Extends run-flucoma-proof.sh's native lane: deps fetched on the host
# (board offline) incl HISSTools PINNED to flucoma-core's GIT_TAG f3292ad (its include/fft layout),
# foonathan/memory built on-board, then each suite .cpp compiled + run.
#
# Board discipline: serialized ssh/rsync. env: BELA_BOARD (default root@bela.local).
set -euo pipefail
BOARD="${BELA_BOARD:-root@bela.local}"
BASE="$(cd "$(dirname "$0")/.." && pwd)"
SUITE="$BASE/projects"
RUN_ID="$(date -u +%Y-%m-%dT%H-%M-%SZ)-flucoma-suite"
OUT="$BASE/artifacts/$RUN_ID"; mkdir -p "$OUT"
FC=/tmp/fc; BB=/root/flucoma-build
echo "run-id: $RUN_ID  board: $BOARD"

# 1. HOST deps (shallow; HISSTools at the pinned tag for the include/fft/ layout flucoma needs)
mkdir -p "$FC"; cd "$FC"
[ -d flucoma-core ] || git clone --depth 1 https://github.com/flucoma/flucoma-core.git >/dev/null 2>&1
[ -d eigen ]       || git clone --depth 1 --branch 3.4.0 https://gitlab.com/libeigen/eigen.git eigen >/dev/null 2>&1  # flucoma-pinned 3.4.0 (ML uses Eigen::all, broken on HEAD)
[ -d memory ]      || git clone --depth 1 https://github.com/foonathan/memory.git memory >/dev/null 2>&1
if [ ! -e HISSTools_Library/include/fft/fft.hpp ]; then
  rm -rf HISSTools_Library; git clone https://github.com/AlexHarker/HISSTools_Library >/dev/null 2>&1
  ( cd HISSTools_Library && git checkout f3292ad >/dev/null 2>&1 )   # flucoma-core's pinned HISSTools
fi
echo "host deps ready (HISSTools @ f3292ad)"

# 2. BOARD stage headers (serialized; parents first). NOTE: do NOT re-rsync memory/ once foonathan
#    is built — re-touching its sources invalidates the cmake cache and re-runs the slow/OOM-prone
#    "container node sizes" probe. The foonathan build is idempotent (step 3).
ssh "$BOARD" "mkdir -p $BB/inc/Eigen $BB/inc/flucoma $BB/inc/hisstools"
sleep 1; rsync -az "$FC/eigen/Eigen/"                        "$BOARD:$BB/inc/Eigen/"
sleep 1; rsync -az "$FC/flucoma-core/include/flucoma/"       "$BOARD:$BB/inc/flucoma/"
sleep 1; rsync -az "$FC/HISSTools_Library/include/"          "$BOARD:$BB/inc/hisstools/"
sleep 1; rsync -az "$SUITE/"                                 "$BOARD:$BB/suite/"

# 3. BOARD build foonathan/memory lib — ONLY if not already built (the cmake configure runs the
#    node-sizes probe natively; the lib + generated headers persist, so skip when present).
ssh "$BOARD" "cd $BB && if ls memory/build/src/libfoonathan_memory-*.a >/dev/null 2>&1; then \
      echo 'foonathan: already built, skipping'; \
    else \
      cmake -S memory -B memory/build -DCMAKE_BUILD_TYPE=Release \
        -DFOONATHAN_MEMORY_BUILD_EXAMPLES=OFF -DFOONATHAN_MEMORY_BUILD_TESTS=OFF >/dev/null 2>&1; \
      cmake --build memory/build --target foonathan_memory -j2 >/dev/null 2>&1; \
    fi; ls memory/build/src/libfoonathan_memory-*.a" >/dev/null 2>&1 || true

# 3b. HOST distccd — heavy Eigen/flucoma TUs OOM-kill cc1plus on the 512MB board, so cpp runs on
#     the board (light, resolves includes) and cc1plus runs on the host via distcc (16GB, no OOM).
#     The board's distcc-clang++ bakes DISTCC_HOSTS=<host .X.1>; ensure a host distccd answers it.
IP="${BOARD#*@}"; HOSTIP="${IP%.*}.1"
BINDIR="$BASE/harness/distcc-host-bin"; chmod +x "$BINDIR"/* 2>/dev/null || true
if ! pgrep -f "distccd.*--listen $HOSTIP" >/dev/null 2>&1; then
  PATH="$BINDIR:$PATH" nohup /opt/homebrew/bin/distccd --no-detach --daemon \
    --allow "$IP" --enable-tcp-insecure --listen "$HOSTIP" --port 3632 \
    --log-file "$OUT/distccd.log" --log-level info >/dev/null 2>&1 &
  sleep 2
fi
echo "distccd on $HOSTIP: $(pgrep -f "distccd.*--listen $HOSTIP" >/dev/null && echo up || echo DOWN)"

# 4. compile + run each TU. COMPILER CHOICE matters: foonathan_memory.a was built on-board with
#    clang-15, so board-clang .o link cleanly against it. distcc offloads codegen to the HOST
#    clang (llvm@15, version-MATCHED to the board's clang-15.0.6 — mandatory, else arm_neon
#    builtins fail; see distcc-setup.sh). ABI rule: don't mix object kinds against one lib — to
#    distcc-build a TU at -O2 you'd link a HOST-clang foonathan (memory/build-distcc, see the
#    ml-flucoma RT harness); here every TU is -O0 against the on-board (board-clang) foonathan,
#    so LIGHT TUs compile locally (board clang-15, matches the lib) and only the HEAVY TUs that
#    OOM-kill cc1plus on the 512MB board (Eigen-heavy) go via distcc.
F="-std=c++17 -O0 -DEIGEN_DONT_VECTORIZE -I inc -I inc/hisstools -I memory/include/foonathan -I memory/build/src"
FLOC="-mcpu=cortex-a53 -mtune=cortex-a53"     # board-local clang needs the codegen flags explicitly
HEAVY=" kdtree kmeans mfcc "                          # known to OOM cc1plus on-board -> distcc (host codegen)
: > "$OUT/run.log"
for ex in spectralshape pitch ampfeature onsetfeature loudness chroma melbands normalization standardization robustscaling kdtree kmeans mfcc; do
  if [[ "$HEAVY" == *" $ex "* ]]; then CC="distcc-clang++ $F"; else CC="clang++ $F $FLOC"; fi
  ssh "$BOARD" "cd $BB && LIB=\$(ls memory/build/src/libfoonathan_memory-*.a); \
     $CC suite/$ex.cpp -o suite/$ex \$LIB 2>/tmp/$ex.err; \
     grep -iE 'error:|killed' /tmp/$ex.err | head -4; \
     [ -f suite/$ex ] && { echo ${ex}_COMPILE=ok; ./suite/$ex; } || echo ${ex}_COMPILE=FAIL" >> "$OUT/run.log" 2>&1 || true
done
grep -E "SS_RESULT|PITCH_RESULT|AMP_RESULT|ONSET_RESULT|LOUDNESS_RESULT|CHROMA_RESULT|MEL_RESULT|NORM_RESULT|STD_RESULT|ROBUST_RESULT|KDTREE_RESULT|KMEANS_RESULT|MFCC_RESULT|_COMPILE=FAIL" "$OUT/run.log" | tee "$OUT/result.txt"

# 5. JUDGE on the host
echo "== verdict =="
uv run "$BASE/harness/flucoma-suite-check.py" "$OUT/run.log"
echo "$OUT"
