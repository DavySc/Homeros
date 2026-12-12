#!/usr/bin/env python3
"""reduce.py PROBE FUZZLOG: the first failing case of a fuzz.py log, reduced
key by key (still exit 1 in a .lean buffer); then the same keys in .txt."""
import re, subprocess, ast, os, sys
probe = sys.argv[1]
s = open(sys.argv[2]).read()
keys = ast.literal_eval(s.split("rc 1 ", 1)[1].split("\n", 1)[0])
tok = re.findall(r'<[A-Za-z-]+>|.', keys, re.S)
inits = ['', 'x ', 'ab\ncd\nef', 'theorem t : a \\to b := by\n  simp\n']
def run(path, init, t):
    if os.path.exists(path): os.remove(path)
    try: return subprocess.run([probe, path, init, ''.join(t)], capture_output=True, timeout=10).returncode
    except subprocess.TimeoutExpired: return -9
bad = lambda init, t: run('/tmp/rvred%d.lean' % os.getpid(), init, t) == 1
init = [i for i in inits if bad(i, tok)][0]
n = len(tok) // 2
while True:
    i = 0; ch = False
    while i < len(tok):
        t = tok[:i] + tok[i + n:]
        if t and bad(init, t): tok = t; ch = True
        else: i += n
    if n == 1 and not ch: break
    n = max(n // 2, 1)
print(repr(''.join(tok)), 'initial', repr(init), '.txt exit', run('/tmp/rvred%d.txt' % os.getpid(), init, tok))
