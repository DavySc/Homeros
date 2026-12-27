#!/usr/bin/env python3
"""Lays our chains beside gdb's, step by step, aligned on the innermost pc (difflib), and counts the steps whose chains differ."""
import sys, difflib
a = [l.split()[1:] or ["-"] for l in open(sys.argv[1])]
b = [l.split()[1:] for l in open(sys.argv[2])]
sm = difflib.SequenceMatcher(None, [x[0] for x in a], [x[0] for x in b], autojunk=False)
same = diff = 0; shown = 0
for tag, i1, i2, j1, j2 in sm.get_opcodes():
    if tag != 'equal': continue
    for i, j in zip(range(i1, i2), range(j1, j2)):
        if a[i] == b[j]: same += 1
        else:
            diff += 1
            if shown < int(sys.argv[3]) : shown += 1; print('step', i, '\n  ours', ' '.join(a[i]), '\n  gdb ', ' '.join(b[j]))
print(f'{sys.argv[1]}: {len(a)} steps ours, {len(b)} gdb, aligned {same + diff}: {same} chains equal, {diff} differ')
