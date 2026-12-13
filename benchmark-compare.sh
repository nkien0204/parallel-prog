#!/bin/bash
# Benchmarks the v1 and v2 OpenMP binaries side by side across thread counts,
# using a hash that can never match so every run does a full deterministic scan.
# Writes one CSV per version (results-v1.csv, results-v2.csv) in the same
# format benchmark.sh uses, so plot-compare.py can overlay them.
#
# Build both first:
#   bash build-code.sh      # -> crack-openmp     (v1)
#   bash build-code-v2.sh   # -> crack-openmp-v2  (v2)
#
# Usage:
#   ./benchmark-compare.sh [N] [THREAD_LIST] [TRIALS]
#   ./benchmark-compare.sh 8 "1 2 4 8" 3
#
# Tip: pin threads for a steadier efficiency curve and test only up to the
# physical core count (see `nproc`):
#   OMP_PROC_BIND=close OMP_PLACES=cores ./benchmark-compare.sh 8 "1 2 4 8" 3

FAKEHASH="0000000000000000000000000000000000000000000000000000000000000000"
N=${1:-8}
THREADS=${2:-"1 2 4 8"}
TRIALS=${3:-3}

# Grab the "...(in <secs>s)" number. Uses GNU grep -P (standard on Linux labs).
extract_secs() { echo "$1" | grep -oP '(?<=in )[0-9.]+(?=s\))'; }

bench_one() {
    local bin="$1" out_csv="$2" label="$3"
    if [ ! -x "$bin" ]; then
        echo "!! $bin not found or not executable — build it first. Skipping $label."
        return 1
    fi
    echo "=== $label ($bin) ==="
    echo "thread_count,trial,seconds" > "$out_csv"
    for t in $THREADS; do
        echo "--- threads=$t ---"
        sum=0
        for i in $(seq 1 "$TRIALS"); do
            res=$(./"$bin" "$FAKEHASH" "$N" "$t" 2>&1 || true)
            secs=$(extract_secs "$res")
            echo "  trial $i: ${secs}s"
            echo "$t,$i,$secs" >> "$out_csv"
            sum=$(echo "$sum + $secs" | bc)
        done
        avg=$(echo "scale=4; $sum / $TRIALS" | bc)
        echo "  avg: ${avg}s"
        echo "$t,avg,$avg" >> "$out_csv"
    done
    echo "Saved $out_csv"
    echo
}

echo "Comparing v1 vs v2 at N=$N (full scan, no match), threads: $THREADS, $TRIALS trial(s) each"
echo

bench_one "crack-openmp"    "results-v1.csv" "v1 (original)"
bench_one "crack-openmp-v2" "results-v2.csv" "v2 (optimized)"

echo "Done. Overlay the curves with:"
echo "  python3 plot-compare.py results-v1.csv results-v2.csv"
