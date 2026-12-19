#!/usr/bin/env bash
# rustfmt alone against `nix develop ROOT --command rustfmt`, 5 alternating
# runs, in a git tree with one tracked file edited before every run (what a
# save does).  usage: nix-time.sh ROOT FILE   (ROOT: a git repository with a
# flake.nix whose dev shell has rustfmt, entered once before)
root=$1 f=$2
t() { local s=$(date +%s%N); "$@" < "$f" > /dev/null 2>&1; echo -n "$(( ($(date +%s%N)-s)/1000000 )) "; }
for i in 1 2 3 4 5; do
	t rustfmt --emit=stdout --edition=2024
	t nix develop "$root" --command rustfmt --emit=stdout --edition=2024
	echo; echo "// edit $i" >> "$f"
done
