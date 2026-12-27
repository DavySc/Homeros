#!/usr/bin/env python3
"""alt.py RUNS: bench.c of the PR and of main, alternating, RUNS each per case;
median (range) of open, frame after a key, parse, frame after the parse, in ms."""
import subprocess, sys, statistics
runs = int(sys.argv[1])
cases = [('a.c', '/home/claude/w350/src/lsp/lsp.c', 1200, 300), ('a.c', 'big.c', 110000, 100), ('a.c', 'nums.c', 239990, 100),
         ('a.sql', 'real.sql', 150000, 300), ('a.sql', 'real.sql', 100, 300), ('a.sql', 'blocks.sql', 380000, 300),
         ('a.json', 'big.json', 1300000, 100), ('a.lua', '/home/claude/w350/tests/test_syntax.lua', 50, 300)]
sel = sys.argv[2:]
for name, f, line, reps in cases:
    if sel and f.split('/')[-1] not in sel: continue
    res = {'pr': [], 'main': []}
    for r in range(runs):
        for side, d in (('pr', 'w350'), ('main', 'wmain')) if r % 2 == 0 else (('main', 'wmain'), ('pr', 'w350')):
            o = subprocess.run([f'/home/claude/{d}/build/rv_bench', name, f, str(line), str(reps)], capture_output=True).stdout.split()
            res[side].append([float(x) for x in o])
    print(f'{f.split("/")[-1]} line {line}')
    for i, m in enumerate(['open', 'key', 'parse', 'after']):
        row = []
        for side in ('pr', 'main'):
            v = [x[i] for x in res[side]]
            row.append(f'{side} {statistics.median(v):.3f} ({min(v):.3f}-{max(v):.3f})')
        print(f'  {m:6} ' + '   '.join(row))
