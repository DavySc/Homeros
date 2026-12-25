#!/bin/bash
# plant.sh NAME 'make target...' 'shell that edits the tree'  -- the check must fail; the tree is restored
cd /home/claude/pr; export PATH=/home/claude/tools-env/bin:$PATH
name=$1; target=$2; shift 2
eval "$@" || { echo "PLANT DID NOT APPLY: $name"; git checkout -q . ; exit 1; }
git diff --quiet && { echo "PLANT CHANGED NOTHING: $name"; exit 1; }
if make $target >/tmp/plant.log 2>&1; then echo "MISSED  $name"; else echo "caught  $name: $(grep -m1 -E 'FAIL|Error|error' /tmp/plant.log | cut -c1-150)"; fi
git checkout -q .; git clean -qfd tests src tools 2>/dev/null
