#!/usr/bin/env bash
# bash reviews/pr-243-repro/session.sh   (from the repository's top)
# the real session.c and engine.c against tests/test_debug_session.c's pretend target, made hot (the idea is
# the review of PR 244's, reviews/pr-244-repro/session.sh on claude/project-thread-q4t580)
python3 - <<'PY'
s = open('tests/test_debug_session.c').read()
s = s[:s.index('#define FAIL')]
s = s.replace('void target_resume(', 'static int hot;\nvoid target_resume(', 1)
assert '(t->waits += 1) == 3' in s
s = s.replace('(t->waits += 1) == 3', '(hot || (t->waits += 1) == 3)')
old = 'thread == 1 && !strcmp(text, "two") && (conditions += 1) % 3 != 0; }'
assert old in s
s = s.replace(old, 'thread == 1 && (!strcmp(text, "never") ? (conditions += 1, true) : !strcmp(text, "two") && (conditions += 1) % 3 != 0); }')
open('tests/test_zz243s.c', 'w').write(s + open('reviews/pr-243-repro/session_main.c').read())
PY
make -s -f Makefile -f reviews/pr-222-repro/one.mk one T=zz243s 2>&1 | tail -12
rm -f tests/test_zz243s.c
