#!/usr/bin/env python3
# Plot speedup and parallel efficiency vs number of CPUs (threads) from
# results.csv produced by benchmark-md5.sh.
#
# results.csv format (written by benchmark-md5.sh):
#   thread_count,trial,seconds
#   1,1,98.21
#   1,avg,98.44       <- one "avg" row per thread count; we use these
#
# Definitions:
#   Speedup    S(p) = T(1) / T(p)
#   Efficiency E(p) = S(p) / p = T(1) / (p * T(p))
#
# Requires: matplotlib  (pip install matplotlib)
#
# Usage:
#   python3 plot-efficiency.py [results.csv] [out_prefix]
# Produces: <out_prefix>-efficiency.png and <out_prefix>-speedup.png
# (default prefix: "md5")

import csv
import sys

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

csv_path = sys.argv[1] if len(sys.argv) > 1 else "results.csv"
out_prefix = sys.argv[2] if len(sys.argv) > 2 else "md5"

# Read the averaged time for each thread count.
avg = {}
with open(csv_path, newline="") as f:
    for row in csv.DictReader(f):
        if row["trial"].strip() == "avg":
            avg[int(row["thread_count"])] = float(row["seconds"])

if not avg:
    sys.exit(f"No 'avg' rows found in {csv_path}. Did benchmark-md5.sh finish?")

threads = sorted(avg)
t1 = avg[threads[0]]  # baseline = smallest thread count (ideally 1)
speedup = [t1 / avg[p] for p in threads]
efficiency = [t1 / (p * avg[p]) for p in threads]

print(f"Baseline T(1) = {t1:.3f}s  (from thread_count={threads[0]})")
for p, s, e in zip(threads, speedup, efficiency):
    print(f"p={p:>3}  T={avg[p]:8.3f}s  S={s:5.3f}  E={e*100:5.1f}%")

# --- Efficiency plot ---
plt.figure(figsize=(7, 4.5))
plt.plot(threads, [e * 100 for e in efficiency], "o-", color="#257de0", label="measured")
plt.axhline(100, ls="--", color="#888780", lw=1.5, label="ideal (100%)")
plt.xlabel("Number of CPUs (threads)")
plt.ylabel("Parallel efficiency (%)")
plt.title("MD5 brute-force: parallel efficiency vs number of CPUs")
plt.xticks(threads)
plt.ylim(0, 110)
plt.grid(True, alpha=0.3)
plt.legend()
plt.tight_layout()
plt.savefig(f"{out_prefix}-efficiency.png", dpi=150)

# --- Speedup plot ---
plt.figure(figsize=(7, 4.5))
plt.plot(threads, speedup, "o-", color="#00b894", label="measured")
plt.plot(threads, threads, "--", color="#888780", lw=1.5, label="ideal (linear)")
plt.xlabel("Number of CPUs (threads)")
plt.ylabel("Speedup  S(p) = T(1) / T(p)")
plt.title("MD5 brute-force: speedup vs number of CPUs")
plt.xticks(threads)
plt.grid(True, alpha=0.3)
plt.legend()
plt.tight_layout()
plt.savefig(f"{out_prefix}-speedup.png", dpi=150)

print(f"\nWrote {out_prefix}-efficiency.png and {out_prefix}-speedup.png")
