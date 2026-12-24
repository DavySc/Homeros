#!/usr/bin/env bash
# bash reviews/pr-243-repro/session2.sh   (from the repository's top; second pass, head 836296ab on)
# session.sh for the heads whose tests/test_debug_session.c has its own hot target and "never" condition:
# the same main (session_main.c), with the test's own counter
python3 - <<'PY'
s = open('tests/test_debug_session.c').read()
s = s[:s.index('#define FAIL')]
m = open('reviews/pr-243-repro/session_main.c').read().replace('conditions', 'nevers').replace('(void)is_answer', '(void)is_answer, (void)send_hot')
open('tests/test_zz243s.c', 'w').write(s + m)
PY
make -s -f Makefile -f reviews/pr-222-repro/one.mk one T=zz243s 2>&1 | tail -12
rm -f tests/test_zz243s.c
