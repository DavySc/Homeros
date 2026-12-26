#!/usr/bin/env python3
# usage: rules.py CONFORM_PY DRIVER STREAM N SEED : per known rule, how many differing cases it hides and in how many of those Neovim wrote a split character
import sys, json, random, os, collections
src = open(sys.argv[1]).read().replace("if __name__ == '__main__': main()", '').rsplit('\nmain()', 1)[0]
g = {'__name__': 'conform', '__file__': os.path.abspath(sys.argv[1])}
exec(compile(src, sys.argv[1], 'exec'), g)
r = random.Random(int(sys.argv[5])); cases = [g['gen_' + sys.argv[3]](r) for _ in range(int(sys.argv[4]))]
known = json.load(open(os.path.join(os.path.dirname(os.path.abspath(sys.argv[1])), '..', 'tests', 'conform-known.json')))
want = g['nvim'](cases)
hid = collections.Counter(); split = collections.Counter(); bad = 0; out = []
for c, w in zip(cases, want):
    p = g['ours'](sys.argv[2], c)
    if g['same'](p, w): continue
    k = None if 'error' in p else g['known_rule'](known, c)
    if not k:
        bad += 1; print('DIFF', json.dumps(c, ensure_ascii=False)[:500], '\n nvim', str(w)[:200], '\n ours', str(p)[:200]); continue
    hid[k['why'][:60]] += 1
    s = any('\udc80' <= ch <= '\udcff' for l in w['lines'] for ch in l)
    split[k['why'][:60]] += s
    if k['why'].startswith('Visual A') : out.append(dict(c, nvim=w, ours=p, split=s))
print('%s %s seed %s: %d differ, %d known' % (sys.argv[3], sys.argv[4], sys.argv[5], bad, sum(hid.values())))
for k, n in hid.most_common(): print('  %3d (Neovim split a character in %d)  %s' % (n, split[k], k))
json.dump(out, open('visualA-%s-%s.json' % (sys.argv[3], sys.argv[5]), 'w'), ensure_ascii=False)
