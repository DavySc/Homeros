#!/bin/bash
T=$1; D=$(dirname "$0")
cc -shared -fPIC -o /tmp/p210-forever.so $D/forever.c -ldl
cc -std=c17 -D_DEFAULT_SOURCE -O1 -I$T/include -I$T/src/sql $D/forever-main.c $T/src/sql/net.c $T/src/tools/match.c $T/src/uni/uni.c $T/src/str/str.c $T/src/loop/loop.c $T/src/loop/timer.c -lssl -lcrypto -o /tmp/p210-forever
LD_PRELOAD=/tmp/p210-forever.so /tmp/p210-forever
