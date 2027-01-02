#!/bin/bash
# 40 submodules of 4,000 files, one edited inside, one at another commit: git status and diff-files as the status screen runs them, before and after the PR's setting; 5 runs each, in ms
export PATH=/usr/bin:/bin:$PATH; T=$(mktemp -d); cd $T && git init -q . && git config user.name t && git config user.email t@e
for i in $(seq 1 40); do mkdir -p c/m$i && (cd c/m$i && git init -q . && git config user.name t && git config user.email t@e && for d in $(seq 1 40); do mkdir d$d; for f in $(seq 1 100); do echo x > d$d/f$f.c; done; done && git add . && git commit -qm c); done
echo a > a.txt; git add . 2>/dev/null; git commit -qm init; echo b >> a.txt; echo y >> c/m3/d1/f1.c; (cd c/m5 && echo z >> d1/f1.c && git commit -qam z)
t() { all=; for i in 1 2 3 4 5; do s=$(date +%s%N); "$@" >/dev/null 2>&1; all="$all $(( ($(date +%s%N)-s)/1000000 ))"; done; echo "$all ms : $*"; }
G="git --no-pager -c core.preloadIndex=true"
t $G status --porcelain; t $G -c diff.ignoreSubmodules=dirty status --porcelain
t $G diff-files -p --ignore-submodules=none --; t $G diff-files -p --ignore-submodules=dirty --
$G -c diff.ignoreSubmodules=dirty status --porcelain; rm -rf $T
