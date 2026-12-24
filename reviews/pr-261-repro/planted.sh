#!/bin/sh
# tools/planted.sh itself on the plants of one file only (it has no filter
# but SHARD): a copy of the tree whose tests/plants/ holds that file alone.
# usage: planted.sh PLANTS.txt [grep pattern]
set -eu
root=$(cd "$(dirname "$0")/../.." && pwd)
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
(cd "$root" && cp -r Makefile README.md assets include ref src tests tools design "$d"/)
rm "$d"/tests/plants/*.txt
grep -e "${2:-.}" "$1" > "$d/tests/plants/only.txt"
bash "$d/tools/planted.sh"
