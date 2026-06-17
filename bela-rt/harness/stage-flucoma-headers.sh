#!/usr/bin/env bash
# stage-flucoma-headers.sh — make the flucoma RT build REPRODUCIBLE: fetch the pinned dep headers on
# the host and stage them to the board at /root/flucoma-build/inc (+ build the distcc foonathan lib).
# This is what the rt-* renders compile against; without it the "48 algorithms/public headers"
# denominator and every rt-* build are unreproducible. Idempotent. env: BELA_BOARD.
set -euo pipefail
BOARD="${BELA_BOARD:-root@bela.local}"; FC=/tmp/fc; BB=/root/flucoma-build
mkdir -p "$FC"; cd "$FC"
[ -d flucoma-core ] || git clone --depth 1 https://github.com/flucoma/flucoma-core.git >/dev/null 2>&1
[ -d eigen-340 ]    || git clone --depth 1 --branch 3.4.0 https://gitlab.com/libeigen/eigen.git eigen-340 >/dev/null 2>&1
[ -d memory ]       || git clone --depth 1 https://github.com/foonathan/memory.git memory >/dev/null 2>&1
[ -d spectra ]      || git clone --depth 1 https://github.com/yixuan/spectra.git spectra >/dev/null 2>&1
[ -e HISSTools_Library/include/fft/fft.hpp ] || { rm -rf HISSTools_Library; git clone https://github.com/AlexHarker/HISSTools_Library >/dev/null 2>&1; ( cd HISSTools_Library && git checkout f3292ad >/dev/null 2>&1 ); }
echo "host deps ready: flucoma-core, Eigen 3.4.0, foonathan/memory, Spectra, HISSTools@f3292ad"
ssh "$BOARD" "mkdir -p $BB/inc/Eigen $BB/inc/unsupported $BB/inc/flucoma $BB/inc/hisstools $BB/inc/Spectra"
for pair in "eigen-340/Eigen/:inc/Eigen/" "eigen-340/unsupported/:inc/unsupported/" \
            "flucoma-core/include/flucoma/:inc/flucoma/" "HISSTools_Library/include/:inc/hisstools/" \
            "spectra/include/Spectra/:inc/Spectra/"; do
  sleep 1; rsync -az "$FC/${pair%%:*}" "$BOARD:$BB/${pair##*:}"
done
echo "headers staged to $BB/inc"
echo "flucoma public-header count (the inventory denominator):"
ssh "$BOARD" "ls $BB/inc/flucoma/algorithms/public/*.hpp | wc -l"
