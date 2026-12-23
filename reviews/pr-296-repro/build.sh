#!/bin/bash
# build.sh NAME: links reviews/pr-296-repro/NAME.c as the Makefile links a test (run in a checkout whose build/san objects exist)
cat > /tmp/rev.mk <<'M'
include Makefile
rev:
	gcc $(WARN) $(CPPFLAGS) $(SAN) -Itests -o build/san/rev_$(N) $(D)/$(N).c $(call o,san,$(SRCS)) $(OBJS) $(LIBS)
M
make -s -f /tmp/rev.mk rev N=$1 D=${2:-reviews/pr-296-repro}
