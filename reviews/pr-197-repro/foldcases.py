#!/usr/bin/env python3
"""Review of PR 197, sixth pass: records given cases (folddrag.py's JSON, or
random ones with the lines left whole) with the PR's own real-loop recorder,
tests/test_core_fold.py --mouse.
usage: foldcases.py REPO CASES.json OUT      (replay: test_core_fold OUT -v)
       foldcases.py REPO whole:N:SEED OUT    (N random cases, lines not cut)"""
import json, random, sys
repo, what, out = sys.argv[1:4]
sys.path.insert(0, repo + '/tests')
src = open(repo + '/tests/test_core_fold.py').read()
src = src[:src.rindex("if __name__")]
if what.startswith('whole:'):
    a = "        text = '\\n'.join(l[:cols // 2] for l in text.split('\\n'))\n"
    assert src.count(a) == 1
    src = src.replace(a, '')
exec(src)
if what.startswith('whole:'):
    _, n, seed = what.split(':')
    sys.argv = ['x', n, seed, '--mouse', '--record', out]
else:
    cs = json.load(open(what))
    for c in cs:
        c['mouse'] = True
        c['tokens'] = [['sp'] if t == ['s'] else t for t in c['tokens']]
    it = iter(cs)
    gen_case = lambda r, mouse=False: next(it)
    sys.argv = ['x', str(len(cs)), '1', '--mouse', '--record', out]
main()
