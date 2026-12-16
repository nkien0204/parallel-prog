#!/bin/bash
# Benchmark the MD5 cracker across thread counts and write results.csv.
#
# It uses a hash that can NEVER match (32 zero hex chars), so every run does a
# full, deterministic scan of the whole 36^N space -- no early-exit variance
# from the password being "found" at a random point. That makes the timings
# comparable across thread counts, which is what speedup/efficiency needs.
#
# Usage:
#   ./benchmark-md5.sh [N] [THREAD_LIST] [TRIALS]
#   ./benchmark-md5.sh 5 "1 2 4 8" 3
#
#   N           = password length to scan                (default 5)
#   THREAD_LIST = space-separated thread counts to test  (default "1 2 4 8")
#   TRIALS      = runs per thread count, averaged         (default 3)
#
# Output: results.csv with columns  thread_count,trial,seconds
#         (one "avg" row per thread count -- plot-efficiency.py reads those).
#
# Then plot:
#   python3 plot-efficiency.py results.csv
set -e

# 32 hex zeros = an MD5 digest no [a-z0-9] string produces -> always full scan.
FAKEHASH="00000000000000000000000000000000"
N=${1:-5}
THREADS=${2:-"1 2 4 8"}
TRIALS=${3:-3}

# Build the binary if missing or stale.
if [ ! -x ./crack-md5 ] || [ brute-force-md5-openmp.cpp -nt ./crack-md5 ]; then
    echo "Building ./crack-md5 ..."
    bash build-md5.sh
fi

echo "Benchmarking N=$N (full scan, no match) over threads: $THREADS, $TRIALS trial(s) each"
echo "thread_count,trial,seconds" > results.csv

for t in $THREADS; do
    echo "--- threads=$t ---"
    sum=0
    for i in $(seq 1 "$TRIALS"); do
        # Pin threads to physical cores for a steadier efficiency curve.
        out=$(OMP_PROC_BIND=close OMP_PLACES=cores ./crack-md5 "$FAKEHASH" "$N" "$t" 2>&1 || true)
        secs=$(echo "$out" | grep -oP '(?<=in )[0-9.]+(?=s\))')
        echo "  trial $i: ${secs}s"
        echo "$t,$i,$secs" >> results.csv
        sum=$(echo "$sum + $secs" | bc)
    done
    avg=$(echo "scale=4; $sum / $TRIALS" | bc)
    echo "  avg: ${avg}s"
    echo "$t,avg,$avg" >> results.csv
done

echo
echo "Saved to results.csv"
echo "Plot with:  python3 plot-efficiency.py results.csv"
