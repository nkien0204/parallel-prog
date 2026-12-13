#!/bin/bash
# Benchmarks ./crack across thread counts using a hash that can never match,
# so every run does a full, deterministic scan of the whole search space
# (no early-exit variance from "found" happening at a random point).
#
# Usage:
#   ./benchmark.sh [N] [THREAD_LIST] [TRIALS]
#   ./benchmark.sh 4 "1 2 4 8" 3
#
# N           = password length to scan (default 4)
# THREAD_LIST = space-separated thread counts to test (default "1 2 4 8")
# TRIALS      = runs per thread count, averaged (default 3)

FAKEHASH="0000000000000000000000000000000000000000000000000000000000000000"
N=${1:-4}
THREADS=${2:-"1 2 4 8"}
TRIALS=${3:-3}

echo "Benchmarking N=$N (full scan, no match) over threads: $THREADS, $TRIALS trial(s) each"
echo "thread_count,trial,seconds" > results.csv

for t in $THREADS; do
    echo "--- threads=$t ---"
    sum=0
    for i in $(seq 1 "$TRIALS"); do
        out=$(./crack-openmp "$FAKEHASH" "$N" "$t" 2>&1 || true)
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
