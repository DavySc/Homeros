#!/usr/bin/env bash
# Which must-fail configurations break more than one of the invariants they
# check (TLC told to go on after a violation, 45 s each), in a copy of
# design/specs given as $1.  Then run those N times through check.sh to see
# whether the property TLC reports first varies.
cd "$1" || exit 1
for cfg in *.cfg; do
  head -1 "$cfg" | grep -q fail || continue
  [ "$(grep -E '^INVARIANT' "$cfg" | sed 's/^INVARIANT[S]* *//' | wc -w)" -ge 2 ] || continue
  names=$(timeout 45 tlc -workers 4 -deadlock -continue -metadir "states/s-${cfg%.cfg}" -config "$cfg" "${cfg%%_*}.tla" 2>&1 |
    sed -nE 's/^Error: (Invariant|Action property) ([^ ]+) is violated.*/\2/p' | sort -u | tr '\n' ' ')
  echo "$cfg | want $(head -1 "$cfg" | sed 's/.*fail //') | violated: $names|"
done
