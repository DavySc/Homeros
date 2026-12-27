#!/bin/bash
# show.sh FILE [regex]: per query, the offers whose label matches
SHOW=1 ASAN_OPTIONS=detect_leaks=0 /tmp/w/probe "$1" 2>&1 | sed -E 's/^== ([a-z0-9]+): .*; *(select|with|update|insert|SELECT|Select)/== \1: \2/' | awk -v r="${2:-running total|row number}" '/^==/ {print; next} /^  [0-9]/ { if ($0 ~ r) print; next } {print}' | sed -E 's/ {3,}/  |  /g'
