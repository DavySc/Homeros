#!/usr/bin/env python3
"""Makefile.fix = PR 184's Makefile with the review's two one-line changes."""
import os
S = os.path.dirname(os.path.abspath(__file__))
s = open(S + '/Makefile.pr').read()
for old, new in [
    ('-include $$(call o,$(1),$$(SRCS:.c=.d))',
     '-include $$(wildcard $$(patsubst %.c,build/$(1)/o/%.d,$$(SRCS)))'),
    ('san-objs fuzz-objs: ; @$(MAKE)', 'san-objs fuzz-objs: $(OBJS) ; @$(MAKE)'),
]:
    assert s.count(old) == 1
    s = s.replace(old, new)
open(S + '/Makefile.fix', 'w').write(s)
