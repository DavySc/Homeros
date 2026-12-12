#!/usr/bin/env bash
# bash reviews/pr-244-repro/session.sh   (from the repository's top)
# Finding 2: tests/test_debug_session.c with its pretend target made a hot loop for the message case only: from the
# case "a breakpoint with a message does not stop" on, the thread comes to the breakpoint at every wait (no wait
# times out, as a loop's breakpoint under a real target).  The halt sent after 3 messages is then never taken:
# engine.c polls halt() only when target_wait() times out.  The test's own alarm ends it after 20 s here.
python3 - <<'PY'
s = open('tests/test_debug_session.c').read()
s = s.replace('void target_resume(', 'static int hot;\nvoid target_resume(', 1)
assert '(t->waits += 1) == 3' in s
s = s.replace('(t->waits += 1) == 3', '(hot || (t->waits += 1) == 3)')
a = '\tuint32_t said = 1;\n'
assert a in s
s = s.replace(a, a + '\thot = 1, alarm(20);\n')
s = s.replace('while (take(&ev, 5000) && ev.said) said += 1;', 'while (take(&ev, 5000) && ev.said) if ((said += 1) % 10000 == 0) fprintf(stderr, "%u messages after the halt was sent, no halt yet\\n", said);')
open('tests/test_zz244s.c', 'w').write(s)
PY
make -s -f Makefile -f reviews/pr-222-repro/one.mk one T=zz244s 2>&1 | tail -12
rm -f tests/test_zz244s.c
