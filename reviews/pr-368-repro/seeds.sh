#!/usr/bin/env bash
# seeds.sh [MODEL]: after `make follow`, the reload driver's histories of seeds 1 to 11 against
# ReloadFollow (MODEL: another ReloadFollow.tla, e.g. the one here, which allows a watch read inside a key).
# Needs tlc on PATH; run from the repository's root.
B=build/follow
for s in 1 2 3 4 5 6 7 8 9 10 11; do
  d=$(mktemp -d); cp $B/check.sh $B/FileReload.tla ${1:-$B/ReloadFollow.tla} $B/ReloadFollow_ok.cfg $d/
  $B/reload 60 $s >$d/FileReloadT.tla
  echo "seed $s: $(bash $d/check.sh 2>&1 | tail -1 | sed 's/ *want.*got/ got/')"; rm -rf $d
done
