#!/usr/bin/env bash
# run.sh <dir with spec+cfgs> <glob>  : like check.sh but for chosen configs, prints states and time
cd "$1"; shift
for cfg in "$@"; do
  spec=${cfg%%_*}.tla
  t0=$(date +%s)
  out=$(tlc -workers 4 -deadlock -metadir "/tmp/pr311-states/${cfg%.cfg}.$$" -config "$cfg" "$spec" 2>&1)
  t1=$(date +%s)
  if grep -q "No error has been found" <<<"$out"; then got=pass
  elif grep -qE "is violated|was violated|properties were violated" <<<"$out"; then got=fail
  else got=error; fi
  want=$(sed -n 's/^\\\* expect: //p' "$cfg")
  viol=$(grep -oE "(Invariant|property) [A-Za-z_0-9]+ (is|was) violated|Action property [A-Za-z_0-9]+ is violated" <<<"$out" | head -1)
  st=$(grep -oE "[0-9]+ distinct states found" <<<"$out" | tail -1)
  printf '%-26s want %-4s got %-5s %4ss %s %s\n' "$cfg" "$want" "$got" $((t1-t0)) "$st" "$viol"
  [ "$got" = error ] && echo "$out" | tail -15
done
