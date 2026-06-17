#!/usr/bin/env bash
# run-all-ml-flucoma-rt.sh — re-judge EVERY ml-flucoma rt-* render through the asserting harness
# (run-ml-flucoma-rt-proof.sh, which now exits non-zero on a bad oracle / ISW!=0 / underruns!=0).
# Copies each PASSing run's result.txt + evl-ps.txt into a LOCAL proof snapshot (gitignored; regenerable by re-running this)
# verification/artifacts/proof/<algo>/ (artifacts are gitignored; durability = this script + the harness + judge regenerate the evidence on demand). Prints a summary.
# env: BELA_BOARD. Serialized (one board run at a time) by construction.
set -uo pipefail
BASE="$(cd "$(dirname "$0")/.." && pwd)"
PROOF="$BASE/artifacts/proof"; mkdir -p "$PROOF"
H="$BASE/harness/run-ml-flucoma-rt-proof.sh"
PASS=(); FAIL=()
for d in "$BASE"/projects/rt-*/; do
  n="$(basename "$d")"
  out="$(BELA_BOARD="${BELA_BOARD:-root@bela.local}" "$H" "$n" 2>&1)"; rc=$?
  od="$(echo "$out" | grep -oE '/.*/artifacts/[^ ]+' | tail -1)"
  if [ $rc -eq 0 ]; then PASS+=("$n");
    mkdir -p "$PROOF/$n"; [ -n "$od" ] && { cp "$od/result.txt" "$PROOF/$n/" 2>/dev/null; cp "$od/evl-ps.txt" "$PROOF/$n/" 2>/dev/null; }
    echo "PASS $n"
  else FAIL+=("$n"); echo "FAIL $n :: $(echo "$out" | grep -E 'FAIL' | head -1)"; fi
done
echo "==== SUMMARY ===="; echo "PASS ${#PASS[@]}: ${PASS[*]}"; echo "FAIL ${#FAIL[@]}: ${FAIL[*]}"
printf "machine-judged green: %d / %d\n" "${#PASS[@]}" "$(( ${#PASS[@]} + ${#FAIL[@]} ))" | tee "$PROOF/SUMMARY.txt"
