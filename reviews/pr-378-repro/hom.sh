#!/bin/sh
ASAN_OPTIONS=verify_asan_link_order=0:$ASAN_OPTIONS LD_PRELOAD=/home/claude/rv/shim.so exec /home/claude/Homeros/build/san/homeros "$@"
