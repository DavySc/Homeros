#!/bin/bash
# bld.sh NAME SOURCE: build SOURCE as the test build/san/test_NAME, with the Makefile's own command
cd /home/claude/Homeros && cp "$2" tests/test_$1.c && t=$1 && eval "$(cat /tmp/cc.txt)"; r=$?; rm -f tests/test_$1.c; exit $r
