# Optimizing the OpenMP SHA-256 brute-force search

Notes for the report: what was changed from `brute-force-openmp.cpp` (v1) to
`brute-force-openmp-v2.cpp` (v2), why each change helps, and how to measure it.

The **parallel strategy is unchanged** between v1 and v2: the length-N search
space of size `BASE^N` is divided into equal contiguous blocks, one per OpenMP
thread (static partitioning). Because the benchmark uses a hash that never
matches, every thread always scans its entire block, so the work is perfectly
balanced. The optimizations therefore do **not** change *how* the work is split
— they reduce the cost of each of the billions of inner-loop iterations. Making
each iteration cheaper raises raw throughput and, because the fixed
parallel overhead (thread spawn, the final reduction, synchronization) becomes
a smaller fraction of a shorter run, tends to improve parallel efficiency too.

## Baseline bottleneck analysis (v1)

Profiling the v1 inner loop by inspection, each candidate paid for:

1. A **heap allocation** — `sha256_hex` returns a fresh `std::string` every call.
2. **Hex formatting** — 32 digest bytes expanded into 64 ASCII characters.
3. A **64-character string comparison** (`== target_hash`).
4. A **linear search of the alphabet** — `next_candidate` calls
   `ALPHABET.find(candidate[pos])` for each position it touches.

Items 1–3 frequently cost *more than the SHA-256 computation itself*. These are
the targets.

## Changes

### Change 1 — Compare raw digest bytes, not a hex string
**What:** The target hash is converted once (in `main`, before the parallel
region) from its 64-char hex form into 32 raw bytes. Inside the loop the
computed digest stays as 32 raw bytes and is compared with `memcmp(digest,
target, 32)`.
**Why it helps:** Eliminates the per-iteration heap allocation, the hex
formatting, and the 64-char string compare. `memcmp` also returns on the first
differing byte, so a non-match is rejected in ~1 byte on average.
**Expected impact:** Largest single win — typically 2–4x throughput.

### Change 2 — Digit-array odometer instead of std::string + find()
**What:** Candidates are enumerated with a small `int digits[N]` array
incremented like an odometer in O(1). The character string is written from the
digits only to feed the hash (`'0' + digits[pos]`).
**Why it helps:** Removes the `ALPHABET.find()` linear scan per position per
iteration. The increment touches only the trailing digits that actually carry.
**Expected impact:** Moderate; compounds with Change 1 once hashing/compare no
longer dominate.

### Change 3 — Reusable per-thread buffers
**What:** Each thread keeps one `EVP_MD_CTX`, one `candidate` string, and one
32-byte `digest` buffer, all allocated once outside the loop. (v1 already reused
the context; v2 also avoids the result-string allocation from Change 1.)
**Why it helps:** Zero heap traffic in the steady state, so no allocator
contention between threads and better cache behaviour.

### Change 4 — Build flags (`build-code-v2.sh`)
**What:** `-O3 -march=native -funroll-loops` instead of `-O2`.
**Why it helps:** `-march=native` lets the compiler target this CPU's
instruction set; OpenSSL already selects SHA-NI at runtime, so the main gain is
in the surrounding loop code. `-O3`/unrolling tighten the odometer and copy.

### Change 5 — Thread affinity and core count (run-time, no code change)
**What:** Run with `OMP_PROC_BIND=close OMP_PLACES=cores`, and benchmark only
up to the number of **physical** cores.
**Why it helps:** Pinning stops the OS migrating threads between cores, which
preserves per-core cache state and steadies the efficiency curve. The v1 result
showed efficiency collapsing from 57% at 4 threads to 21% at 8 — that machine
had ~4 physical cores, so threads 5–8 were hyperthread oversubscription adding
overhead without extra throughput. This is a measurement artifact, not an
algorithm fault; reporting efficiency only up to physical cores is the honest
comparison.

## What was deliberately NOT changed, and why
- **Static partitioning kept.** For the no-match full-scan benchmark the blocks
  are identical in size, so load is already balanced; dynamic scheduling would
  only add overhead. (For *real* cracking with early exit, `schedule(dynamic)`
  or finer tasks would help tail imbalance — a possible further experiment.)
- **The `found` flag / CHECK_INTERVAL mechanism kept.** It already amortizes the
  shared-atomic read over 4096 iterations; it is not a bottleneck.

## How to measure v1 vs v2 (for the report)

Build both:

    bash build-code.sh        # produces crack-openmp     (v1)
    bash build-code-v2.sh     # produces crack-openmp-v2   (v2)

Time a single-thread full scan of each at the same N (use N=8 or 9 so the run
is long enough to time reliably), with the non-matching hash:

    FAKE=0000000000000000000000000000000000000000000000000000000000000000
    ./crack-openmp    $FAKE 8 1
    ./crack-openmp-v2 $FAKE 8 1

The ratio of those two times is the **single-thread speedup from the
optimizations** (throughput improvement), independent of parallelism.

Then rerun the scaling study on each binary and compare their efficiency
curves (adapt the thread list to the physical core count):

    OMP_PROC_BIND=close OMP_PLACES=cores bash benchmark.sh 8 "1 2 4 8" 3
    python3 plot-efficiency.py results.csv plot

Report three things:
1. Single-thread throughput gain v1 -> v2 (Change 1-4 combined).
2. Speedup and efficiency curves for each version vs ideal.
3. That efficiency is reported only up to physical cores, with the v1
   hyperthread cliff explained (Change 5).
