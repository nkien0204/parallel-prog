#!/bin/bash
# Script 2 of 3 -- GENERATE the MD5 hash of a known password.
#
# Prints the clean 32-char lowercase hex digest (no "MD5(stdin)=" prefix),
# ready to paste into ./crack-md5.sh.
#
# Usage:
#   ./gen-md5-hash.sh <password>
#
# Example:
#   ./gen-md5-hash.sh abc12
#   -> e.g. 5fc9e...   (32 hex chars)
#
#   # one-liner: hash then crack
#   ./crack-md5.sh "$(./gen-md5-hash.sh abc12)" 5 4

if [ -z "$1" ]; then
    echo "Usage: $0 <password>"
    exit 2
fi

# printf '%s' avoids a trailing newline that would change the hash.
# awk '{print $NF}' keeps only the hex (works for both "MD5(stdin)= xxx"
# and "xxx *stdin" output styles).
printf '%s' "$1" | openssl dgst -md5 | awk '{print $NF}'
