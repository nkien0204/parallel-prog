#!/bin/bash
# Script 1 of 3 -- RUN the cracker on a given MD5 hash.
#
# Usage:
#   ./crack-md5.sh <md5_hex> [length] [threads]
#
#   <md5_hex>  32-char MD5 hash of the password to recover (required)
#   [length]   password length to search (default: 5)
#   [threads]  number of OpenMP threads (default: all logical cores)
#
# Examples:
#   ./crack-md5.sh 5f4dcc3b5aa765d61d8327deb882cf99          # length 5, all cores
#   ./crack-md5.sh 5f4dcc3b5aa765d61d8327deb882cf99 5 4       # length 5, 4 threads
#
# The hash can be produced from a known password with ./gen-md5-hash.sh.
set -e

HASH="$1"
LENGTH="${2:-5}"
# Default thread count = number of logical cores (nproc on Linux).
THREADS="${3:-$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 1)}"

if [ -z "$HASH" ]; then
    echo "Usage: $0 <md5_hex> [length] [threads]"
    exit 2
fi

# Build the binary if it is missing or older than the source.
if [ ! -x ./crack-md5 ] || [ brute-force-md5-openmp.cpp -nt ./crack-md5 ]; then
    echo "Building ./crack-md5 ..."
    bash build-md5.sh
fi

# Pin threads to physical cores so the efficiency measurement is steadier.
OMP_PROC_BIND=close OMP_PLACES=cores ./crack-md5 "$HASH" "$LENGTH" "$THREADS"
