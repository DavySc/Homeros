#!/bin/sh
# put on PATH as "zls" ahead of the real one: records ZLS's traffic
# (S1: which requests ZLS sends the client; none in one flow_zig run)
tee -a /tmp/zls.in | "$REAL_ZLS" "$@" | tee -a /tmp/zls.out
