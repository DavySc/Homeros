#!/usr/bin/env bash
# review of PR 206: the tree of edge cases walk_cmp is compared with fd and rg on,
# the 300,000-file tree and the long-path tree
T=/tmp/rv206tree; rm -rf $T; mkdir -p $T && cd $T && mkdir -p a/b/c .hid/x repo/.git repo/build repo/src plain/node_modules/m ign/out deep && touch top.txt a/1.c a/b/2.c a/b/c/3.c .hid/x/h.c .dotfile repo/src/main.c repo/build/main.o plain/node_modules/m/i.js ign/keep.c ign/out/gen.c 'sp ace.txt' && echo 'build/' > repo/.gitignore && (cd repo && git init -q .); echo 'out/' > ign/.ignore; echo '*.log' > .gitignore; touch a/x.log; echo 'gen2.c' > ign/.fdignore; touch ign/gen2.c; ln -s .. a/loop; ln -s a/1.c link1; ln -s nowhere broken; mkfifo fifo; p=deep; for i in $(seq 1 70); do p=$p/d; done; mkdir -p $p && touch $p/bottom.c deep/d/d/near.c
# walk_cmp $T | sort > walk.txt; (cd $T && fdfind --type f --type l --color never -E .git | sort) > fd.txt; diff walk.txt fd.txt
T=/tmp/rv206big; rm -rf $T; mkdir -p $T && cd $T && python3 -c '
import os
for i in range(1500):
    d = "d%04d/s" % i; os.makedirs(d)
    for j in range(100): open("d%04d/f%03d.c" % (i, j), "w").close()
    for j in range(100): open("%s/g%03d.c" % (d, j), "w").close()'
T=/tmp/rv206long; rm -rf $T; mkdir -p $T && cd $T && python3 -c '
import os
n = "L" * 250
for i in range(20):
    os.mkdir(n); os.chdir(n); open("f%d.c" % i, "w").close()'
