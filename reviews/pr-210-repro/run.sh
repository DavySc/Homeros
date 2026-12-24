#!/bin/bash
# run.sh TREE args...: builds the probe against TREE's net.c under ASan+UBSan and runs it
T=$1; shift
cc -std=c17 -D_GNU_SOURCE -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all -Wall -Wextra \
  -I$T/include -I$T/src/sql "$(dirname "$0")/probe.c" $T/src/sql/net.c $T/src/tools/match.c $T/src/uni/uni.c $T/src/str/str.c $T/src/loop/loop.c $T/src/loop/timer.c -lssl -lcrypto -o /tmp/p210-probe 2>&1 | grep -v "^$" | head -20
/tmp/p210-probe "$@"
