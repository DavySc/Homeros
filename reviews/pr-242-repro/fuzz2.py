#!/usr/bin/env python3
"""fuzz.py with more of what reached the crash of passes 2 and 3 (<Del>,
Enter, repeats, undo).  Random keys (Insert and Normal mode, several lines) into the probe under
ASan/UBSan: any exit but 0 is a finding.  No Ctrl-V: I<C-v><C-r>"<Esc>cc<C-r>" never ends in a .txt
buffer too (the register's Ctrl-R is run as typed; package 5's).  No macros: a macro that
calls itself never ends, in a .txt buffer too (not this PR's).  usage: fuzz.py PROBE N SEED"""
import random, subprocess, sys
probe, n, seed = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
rnd = random.Random(seed)
abbr = ['alpha', 'al', 'to', '<>', 'and', 'a', '\\', '(', '[[', 'x', 'Ga', 'r', 'le', 'ne', 'b', 'nat', '<', '{{}}', '^1', '_2', 'f<<>>']
ins = ['<Del>', '<Del>', '<Del>', '<BS>', '<CR>', '<CR>', '<C-w>', '<C-u>', '<Left>', '<Right>', '<BS>', '<Tab>', '<CR>', '<C-w>', '<C-u>', '<Del>', '<C-r>"', '<C-o>u', '<C-o>0', '<C-o>$', '<C-o>j', '<C-o>k', ' ', '7', 'λ', '(', ')', '<S-Tab>', '<Focus>i']
nor = ['3.', '2.', '.', '.', 'u', '<C-r>', 'u', '.', 'x', 'dd', 'p', 'P', 'yy', 'j', 'k', '0', '$', 'J', 'u', '<C-r>', '3.', 'cw', 'vjd', 'yiw', ':s/x/\\\\to/<CR>', 'ggVGy']
bad = 0
for c in range(n):
    keys = []
    for _ in range(rnd.randint(1, 12)):
        keys.append(rnd.choice(['i', 'a', 'A', 'o', 'O', 'I', '3i', 'cc', 'R']))
        for _ in range(rnd.randint(1, 10)):
            r = rnd.random()
            if r < .45: keys.append('\\' + rnd.choice(abbr)[:rnd.randint(0, 6)])
            elif r < .9: keys.append(rnd.choice(ins))
            else: keys.append(rnd.choice('abcdefgopqxyz<>=-'))
        keys.append(rnd.choice(['<Esc>', '<Esc>', '<C-c>']))
        for _ in range(rnd.randint(0, 3)): keys.append(rnd.choice(nor))
    k = ''.join(keys)
    p = subprocess.run([probe, '/tmp/rvfuzz%d.lean' % seed, rnd.choice(['', 'x ', 'ab\ncd\nef', 'theorem t : a \\to b := by\n  simp\n']), k], capture_output=True, timeout=60)
    if p.returncode:
        bad += 1
        print('case', c, 'rc', p.returncode, repr(k)); print(p.stderr.decode(errors='replace')[:1500])
        if bad > 3: break
print(n, 'cases', bad, 'bad')
