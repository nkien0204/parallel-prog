#!/bin/bash
# Script 3 of 3 -- GENERATE a list of 10 random passwords of a given length.
#
# Characters are drawn from the same 36-symbol alphabet the cracker searches:
# 26 lowercase letters + 10 digits (a-z 0-9). Use these as test passwords:
# hash one with ./gen-md5-hash.sh, then recover it with ./crack-md5.sh.
#
# Usage:
#   ./gen-passwords.sh [length]      # default length: 5
#
# Example:
#   ./gen-passwords.sh 5
#   ./gen-passwords.sh 5 > passwords.txt
set -e

LENGTH="${1:-5}"
COUNT=10
ALPHABET="abcdefghijklmnopqrstuvwxyz0123456789"
BASE=${#ALPHABET}   # 36

if ! [ "$LENGTH" -gt 0 ] 2>/dev/null; then
    echo "Usage: $0 [length]   (length must be a positive integer)"
    exit 2
fi

for n in $(seq 1 "$COUNT"); do
    pw=""
    for c in $(seq 1 "$LENGTH"); do
        # Use /dev/urandom for an unbiased pick in [0, BASE).
        idx=$(( $(od -An -N2 -tu2 /dev/urandom | tr -d ' ') % BASE ))
        pw="${pw}${ALPHABET:$idx:1}"
    done
    echo "$pw"
done
