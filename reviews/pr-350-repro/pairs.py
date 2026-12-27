#!/usr/bin/env python3
"""pairs.py LEV MODE FILE...: the pairs Emacs's rainbow-delimiters finds in each
file as it is (a stack over the brackets it gives a level), and whether Homeros
gives both halves one level."""
import subprocess, sys, os
lev, mode, files = sys.argv[1], sys.argv[2], sys.argv[3:]
here = os.path.dirname(os.path.abspath(__file__))
pairs = half = two = nofile = 0
for f in files:
    t = open(f, encoding='utf-8', errors='replace').read()
    h = subprocess.run([lev, os.path.basename(f), f], capture_output=True).stdout.decode()
    e = subprocess.run(['emacs', '--batch', '-l', here + '/levels.el', f, mode], capture_output=True).stdout.decode()
    if len(h) != len(t) or len(e) != len(t):
        nofile += 1; continue
    st = []
    for i, b in enumerate(e):
        if t[i] in '([{' and b in '123456789': st.append(i)
        elif t[i] in ')]}' and b in '123456789' and st:
            o = st.pop()
            pairs += 1
            if h[o] == h[i] and h[o] != ' ': continue
            if h[o] == ' ' and h[i] == ' ': continue   # not brackets to Homeros's highlights
            if h[o] == ' ' or h[i] == ' ': half += 1
            else: two += 1
            ln = t.count('\n', 0, o)
            print(f'{f}:{ln + 1}: {h[o]!r} {h[i]!r}: {t.splitlines()[ln][:90]}')
print(f'{len(files) - nofile} files, {pairs} pairs: half coloured {half}, in two colours {two}')
