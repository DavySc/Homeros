#!/bin/sh
# planted.sh (this folder's wrapper) on plants FROM..TO of a plants file
# (comment lines not counted), N at a time; results appended to LOG.
# usage: par.sh PLANTS.txt FROM TO LOG [N=4]
set -u
here=$(cd "$(dirname "$0")" && pwd)
d=$(mktemp -d /tmp/par.XXXXXX)
n=${5:-4}
grep -v -e '^#' -e '^$' "$1" | sed -n "$2,$3p" | awk -v d="$d" -v n="$n" '{ print > (d "/" (NR - 1) % n ".txt") }'
for f in "$d"/*.txt; do sh "$here/planted.sh" "$f" > "$f.out" 2>&1 & done
wait
cat "$d"/*.out | tee -a "$4"
rm -rf "$d"
