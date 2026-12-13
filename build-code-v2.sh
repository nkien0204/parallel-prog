#!/bin/bash
# Optimized build: -O3, native CPU instructions (SHA-NI/AVX if present),
# and loop unrolling. -Wno-deprecated-declarations kept in case you switch
# to the low-level SHA256_* API later.
g++ -O3 -march=native -funroll-loops -std=c++17 -fopenmp \
    brute-force-openmp-v2.cpp -o crack-openmp-v2 -lssl -lcrypto
