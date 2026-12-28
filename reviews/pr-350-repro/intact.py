#!/usr/bin/env python3
"""intact.py LEV MODE FILE N SEED KIND: FILE with one random change, as while
typing (ins: " f(" typed, not yet closed; cut: a line cut in the middle; del:
one bracket deleted), N times.  The pairs judged are those no reading can
dispute: both halves on one line of the file as it was (paired by a stack over
the brackets Emacs's rainbow-delimiters gives a level), on another line than
the change.  Counts those to which Homeros gives two colours, or a colour to
one half only (both halves plain can be right: the cut may open a string or a
comment)."""
import subprocess, sys, os, random
lev, mode, path, n, seed, kind = sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4]), int(sys.argv[5]), sys.argv[6]
here = os.path.dirname(os.path.abspath(__file__))
src = open(path).read()
ext = os.path.splitext(path)[1]
e = subprocess.run(['emacs', '--batch', '-l', here + '/levels.el', path, mode], capture_output=True).stdout.decode()
h0 = subprocess.run([lev, 'a' + ext, path], capture_output=True).stdout.decode()
assert len(e) == len(src) == len(h0)
line = [0] * len(src); l = 0
for i, ch in enumerate(src):
    line[i] = l
    if ch == '\n': l += 1
st = []; pairs = []
for i, b in enumerate(e):
    if src[i] in '([{' and b in '123456789': st.append(i)
    elif src[i] in ')]}' and b in '123456789' and st:
        o = st.pop()
        if line[o] == line[i] and h0[o] == h0[i] != ' ': pairs.append((o, i))
rnd = random.Random(seed)
cases = clean = bad = judged = 0
worst = []
for c in range(n):
    if kind == 'del':
        p = rnd.choice([i for i, ch in enumerate(src) if ch in '()[]{}' and e[i] != ' ']); t = src[:p] + src[p + 1:]; d = -1
    elif kind == 'ins':
        p = rnd.choice([i for i, ch in enumerate(src) if ch == ' ' and e[i] == ' ']); t = src[:p] + ' f(' + src[p:]; d = 3
    else:
        p = rnd.randrange(len(src)); q = src.find('\n', p); t = src[:p] + src[q:]; d = p - q
    f = '/tmp/rvi' + ext
    open(f, 'w').write(t)
    h = subprocess.run([lev, 'a' + ext, f], capture_output=True).stdout.decode()
    if len(h) != len(t): continue
    cases += 1
    b = 0; first = None; far = 0
    for o, i in pairs:
        if line[o] == line[p]: continue
        judged += 1
        o2, i2 = (o + d, i + d) if o > p else (o, i)
        assert t[o2] == src[o] and t[i2] == src[i]
        if h[o2] != h[i2]:
            b += 1; far = max(far, abs(line[o] - line[p]))
            if first is None: first = (line[o] + 1, h[o2], h[i2], src.splitlines()[line[o]].strip()[:70])
    bad += b
    if not b: clean += 1
    else: worst.append((b, far, line[p] + 1, first))
worst.sort(reverse=True)
print(f'{os.path.basename(path)} {kind}: {cases} changes, {cases - clean} leave an intact pair in two colours or half coloured; {bad} such pairs of {judged} judged')
for w in worst[:4]: print('   pairs %d, up to %d lines from the change at line %d; e.g. line %d %r %r: %s' % (w[0], w[1], w[2], *w[3]))
