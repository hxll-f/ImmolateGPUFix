#!/bin/bash
# Chunked, resumable Immolate search.
#
# The searcher does its whole -n range in one kernel launch, and OpenCL printf
# only flushes when that launch finishes - so a single multi-hour run gives you
# nothing until the end and loses everything if interrupted. This splits the
# range into chunks, appending hits after each one and recording progress so it
# can resume.
#
# Verified: chunked output is identical to a single run over the same range.
#
# Usage (from the repo root):
#   tools/search.sh
#   FILTER=joe_run CUTOFF=90 CHUNK=50000000 tools/search.sh
#   nohup tools/search.sh > run.log 2>&1 &      # survives logout
#
# Resume: just re-run it. Delete the state file to start over.
set -u
export LC_ALL=C
FILTER=${FILTER:-joe_run}
PLATFORM=${PLATFORM:-1}
DEVICE=${DEVICE:-0}
CUTOFF=${CUTOFF:-90}
G=${G:-256}
CHUNK=${CHUNK:-50000000}
START=${START:-0}
TOTAL=${TOTAL:-2318107019761}     # whole space: indices 0..2318107019760
OUT=${OUT:-hits.txt}
STATE=${STATE:-.search_state}

[ -x ./tools/seedat ] || gcc -O2 -o tools/seedat tools/seedat.c || exit 1
[ -x ./build/Immolate ] || { echo "build/Immolate not found - run cmake first"; exit 1; }

END=$((START + TOTAL))
if [ -f "$STATE" ]; then
    START=$(cat "$STATE")
    echo "[$(date +%F' '%T)] resuming at index $START"
fi

idx=$START
while [ "$idx" -lt "$END" ]; do
    n=$CHUNK
    [ $((idx + n)) -gt "$END" ] && n=$((END - idx))

    if [ "$idx" -eq 0 ]; then
        seedarg=()
        label='""(empty)'
    else
        s=$(./tools/seedat -i "$idx") || exit 1
        seedarg=(-s "$s")
        label="$s"
    fi

    t0=$(date +%s)
    ./build/Immolate -f "$FILTER" -p "$PLATFORM" -d "$DEVICE" "${seedarg[@]}" \
        -n "$n" -c "$CUTOFF" -g "$G" 2>&1 \
        | grep -E '^[0-9A-Z]* \([0-9]+\)$' >> "$OUT"
    rc=${PIPESTATUS[0]}
    t1=$(date +%s)

    [ "$rc" -ne 0 ] && { echo "[$(date +%F' '%T)] searcher failed (rc=$rc) at index $idx"; exit 1; }

    idx=$((idx + n))
    echo "$idx" > "$STATE"
    el=$((t1 - t0)); [ "$el" -eq 0 ] && el=1
    pct=$(awk -v a="$idx" -v b="$END" 'BEGIN{printf "%.4f", 100*a/b}')
    echo "[$(date +%F' '%T)] +$n done, index $idx (${pct}% of range), $((n/el)) seeds/s, $(wc -l < "$OUT") hits so far"
done
echo "[$(date +%F' '%T)] complete - $(wc -l < "$OUT") hits in $OUT"
