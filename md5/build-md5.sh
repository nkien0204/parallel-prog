#!/bin/bash
# Build the OpenMP MD5 brute-forcer on the Ubuntu VM.
#   -O3            : full optimization
#   -march=native  : use this CPU's instructions (SSE/AVX)
#   -funroll-loops : unroll the hot hashing loop
#   -fopenmp       : enable OpenMP (threads)
#   -lssl -lcrypto : link OpenSSL (provides MD5 via the EVP API)
#
# Prereqs on Ubuntu:
#   sudo apt-get install -y g++ libssl-dev
#
# Usage: bash build-md5.sh
set -e

g++ -O3 -march=native -funroll-loops -std=c++17 -fopenmp \
    brute-force-md5-openmp.cpp -o crack-md5 -lssl -lcrypto

echo "Built: ./crack-md5"
