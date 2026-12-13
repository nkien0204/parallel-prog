#!/usr/bin/env python3
# Overlay speedup and parallel efficiency for TWO benchmark runs (e.g. v1 vs v2)
# on the same axes, from two results CSVs produced by benchmark-compare.sh.
#
# Each CSV has the benchmark.sh format, with one "avg" row per thread count:
#   thread_count,trial,seconds
#   1,avg,41.94
#
# Definitions (each curve is normalized to ITS OWN 1-thread time):
#   Speedup    S(p) = T(1) / T(p)
#   Efficiency E(p) = S(p) / p
#
# The single-thread TIME ratio T1_v1 / T1_v2 is printed separately — that is the
# raw throughput gain from the optimizations, independent of parallel scaling.
#
# Usage:
#   python3 plot-compare.py results-v1.csv results-v2.csv [out_prefix]
# Produces: <out_prefix>-efficiency.png and <out_prefix>-speedup.png
# (default prefix: "compare")

import csv
import sys

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

if len(sys.argv) < 3:
    sys.exit("Usage: python3 plot-compare.py <csv_v1> <csv_v2> [out_prefix]")

csv_a, csv_b = sys.argv[1], sys.argv[2]
out_prefix = sys.argv[3] if len(sys.argv) > 3 else "compare"


def read_avgs(path):
    avg = {}
    with open(path, newline="") as f:
        for row in csv.DictReader(f):
            if row["trial"].strip() == "avg":
                avg[int(row["thread_count"])] = float(row["seconds"])
    if not avg:
        sys.exit(f"No 'avg' rows found in {path}.")
    return avg


def curves(avg):
    threads = sorted(avg)
    t1 = avg[threads[0]]
    speedup = [t1 / avg[p] for p in threads]
    eff = [100 * t1 / (p * avg[p]) for p in threads]
    return threads, speedup, eff, t1


labels = ["v1 (original)", "v2 (optimized)"]
colors = ["#f47230", "#00b894"]
data = [read_avgs(csv_a), read_avgs(csv_b)]

for lab, avg in zip(labels, data):
    th, sp, ef, _ = curves(avg)
    print(f"\n{lab}")
    for p in th:
        print(f"  p={p:>3}  T={avg[p]:8.3f}s")

# Single-thread throughput gain (if both have a 1-thread row).
try:
    t1_a = data[0][min(data[0])]
    t1_b = data[1][min(data[1])]
    print(f"\nSingle-thread time: v1={t1_a:.3f}s  v2={t1_b:.3f}s  "
          f"-> optimization speedup = {t1_a / t1_b:.2f}x")
except Exception:
    pass

all_threads = sorted(set(data[0]) | set(data[1]))

# --- Efficiency overlay ---
plt.figure(figsize=(7, 4.5))
for lab, avg, col in zip(labels, data, colors):
    th, sp, ef, _ = curves(avg)
    plt.plot(th, ef, "o-", color=col, label=lab)
plt.axhline(100, ls="--", color="#888780", lw=1.5, label="ideal (100%)")
plt.xlabel("Number of CPUs (threads)")
plt.ylabel("Parallel efficiency (%)")
plt.title("Parallel efficiency vs number of CPUs: v1 vs v2")
plt.xticks(all_threads)
plt.ylim(0, 110)
plt.grid(True, alpha=0.3)
plt.legend()
plt.tight_layout()
plt.savefig(f"{out_prefix}-efficiency.png", dpi=150)

# --- Speedup overlay ---
plt.figure(figsize=(7, 4.5))
for lab, avg, col in zip(labels, data, colors):
    th, sp, ef, _ = curves(avg)
    plt.plot(th, sp, "o-", color=col, label=lab)
plt.plot(all_threads, all_threads, "--", color="#888780", lw=1.5, label="ideal (linear)")
plt.xlabel("Number of CPUs (threads)")
plt.ylabel("Speedup  S(p) = T(1) / T(p)")
plt.title("Speedup vs number of CPUs: v1 vs v2")
plt.xticks(all_threads)
plt.grid(True, alpha=0.3)
plt.legend()
plt.tight_layout()
plt.savefig(f"{out_prefix}-speedup.png", dpi=150)

print(f"\nWrote {out_prefix}-efficiency.png and {out_prefix}-speedup.png")
