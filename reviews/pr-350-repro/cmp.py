#!/usr/bin/env python3
"""cmp.py LEV MODE FILE...: Homeros's bracket levels (LEV, rv_lev) against Emacs's
rainbow-delimiters (levels.el) on each file; prints the differing characters."""
import subprocess, sys, os
lev, mode, files = sys.argv[1], sys.argv[2], sys.argv[3:]
here = os.path.dirname(os.path.abspath(__file__))
tot = same = 0
kinds = {}
for f in files:
    h = subprocess.run([lev, os.path.basename(f), f], capture_output=True).stdout.decode()
    e = subprocess.run(['emacs', '--batch', '-l', here + '/levels.el', f, mode], capture_output=True).stdout.decode()
    src = open(f, encoding='utf-8', errors='replace').read()
    if len(h) != len(src) or len(e) != len(src):
        print(f, 'LENGTH', len(src), len(h), len(e)); continue
    bad = 0
    for i, (a, b) in enumerate(zip(h, e)):
        if src[i] in '()[]{}':
            tot += 1
            # Emacs has nine levels before it starts again; Homeros eight
            if a == b: same += 1
            else:
                bad += 1
                k = (a, b)
                kinds[k] = kinds.get(k, 0) + 1
                if bad <= int(os.environ.get('SHOW', '3')):
                    ln = src.count('\n', 0, i) + 1
                    ls = src.rfind('\n', 0, i) + 1
                    print(f'{f}:{ln}:{i - ls + 1}: {src[i]!r} homeros {a!r} emacs {b!r}: {src[ls:src.find(chr(10), i)][:110]}')
    if bad: print(f, bad, 'differ')
print('brackets', tot, 'same', same, 'kinds (homeros, emacs):', sorted(kinds.items(), key=lambda x: -x[1])[:12])
