#!/bin/sh
# usage: run.sh HOMEROS_CHECKOUT (after make san-objs there)
set -e
H=$1; D=$(dirname "$0")
O=$(cd $H && for s in $(make -s --eval 'p: ; @echo $(call o,san,$(SRCS)) $(OBJS) $(LIBS)' p); do case $s in -*) echo $s;; *) echo $H/$s;; esac; done)
for f in recovered tail twobase; do gcc -std=c17 -I$H/include -O1 -g -fsanitize=address,undefined -o /tmp/pr340-$f $D/$f.c $O; done
ASAN_OPTIONS=detect_leaks=0 /tmp/pr340-recovered same || true
ASAN_OPTIONS=detect_leaks=0 /tmp/pr340-recovered || true
ASAN_OPTIONS=detect_leaks=0 /tmp/pr340-tail cut
ASAN_OPTIONS=detect_leaks=0 /tmp/pr340-tail
/tmp/pr340-twobase
