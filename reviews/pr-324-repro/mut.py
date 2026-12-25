#!/usr/bin/env python3
# My own planted bugs: apply each to the worktree, rebuild the conform driver, replay the recorded traces, revert.
import subprocess, sys, os
W = sys.argv[1]
M = [
 ('M1 core_error never cleared', 'src/keys/keys.c', '\tcore_error = 0;\n', ''),
 ('M2 flush keeps the insert point', 'src/keys/keys.c', 'rb1.n = rb2.n = tb.n = rb1.at = rb2.at = 0;', 'rb1.n = rb2.n = tb.n = 0;'),
 ('M3 insert point not reset at a read', 'src/keys/keys.c', '\trb1.at = rb2.at = 0;\n\tif (!q) return 0;', '\tif (!q) return 0;'),
 ('M4 any E message is an error', 'src/core/core.c', "e->msg[0] == 'E' && e->msg[1] >= '0' && e->msg[1] <= '9'", "e->msg[0] == 'E'"),
 ('M5 no message is an error but E4xx', 'src/core/core.c', "e->msg[1] >= '0' && e->msg[1] <= '9'", "e->msg[1] == '4'"),
 ('M6 seq of the group as before', 'src/core/core.c', 'if (undo_seq(b->undo) > seq) seq', 'if (redo == 1) seq'),
 ('M7 Esc leaves the cursor past the end', 'src/keys/edit.c', '\tcheck_cursor();           /* normal_check(): off', '\t/* normal_check(): off'),
 ('M8 g- beeps when its count is left', 'src/keys/normal.c', 'if (n && redo < 2) beep();', 'if (n) beep();'),
 ('M9 block insert start moves from any line', 'src/keys/ops.c', 'if (oap->start.lnum == b_op_start_orig.lnum && lt(b_op_start_orig, oap->start))', 'if (lt(b_op_start_orig, oap->start))'),
 ('M10 g+ is g-', 'src/keys/normal.c', "cap->nchar == '-' ? -n : n, UNDO_SEQ", "-n, UNDO_SEQ"),
 ('M11 g- says nothing at the oldest change (message only)', 'src/keys/normal.c', 'if (redo > 1 && !undo_time(', 'if (redo > 1 && !undo_time(B->undo, 0, UNDO_SEQ) && !undo_time('),
 ('M12 an error flushes only the stuff buffers', 'src/keys/keys.c', 'if (core_error) flush();', 'if (core_error) rb1.n = rb2.n = rb1.at = rb2.at = 0;'),
 ('M13 an error flushes only the macro', 'src/keys/keys.c', 'if (core_error) flush();', 'if (core_error) tb.n = 0;'),
]
only = sys.argv[2:]
env = dict(os.environ, PATH='/usr/bin:/bin:/home/claude/tools-env/bin:' + os.environ['PATH'])
for name, f, old, new in M:
    if only and name.split()[0] not in only: continue
    p = os.path.join(W, f); s = open(p).read()
    if s.count(old) != 1: print('DOES NOT APPLY', name); continue
    open(p, 'w').write(s.replace(old, new))
    try:
        b = subprocess.run('make -s -j3 conform CONFORM_N=0', shell=True, cwd=W, env=env, capture_output=True, text=True)
        if 'error:' in b.stdout + b.stderr and 'conform_drv' not in os.listdir(W + '/build/san'): print(name, 'BUILD FAILED'); continue
        live = (b.stdout.strip().split('\n') or [''])[-1]
        r = subprocess.run('python3 tools/conform.py build/san/conform_drv --replay tests/conform-recorded.json', shell=True, cwd=W, env=env, capture_output=True, text=True)
        print('%s | recorded: %s | known examples: %s' % (name, r.stdout.strip().split('\n')[-1], live), flush=True)
    finally:
        open(p, 'w').write(s)
