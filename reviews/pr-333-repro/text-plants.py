#!/usr/bin/env python3
# The reviewer's three planted errors in src/text/text.c, each proved alone with
# make frama's command for text.c (run from the repo's root; frama-c on PATH).
# Expected: none gives "Proved goals: 326 / 326".
import subprocess, shutil, tempfile, re
mk = open('Makefile').read()
fct = re.search(r'^PROVED_TEXT = (.*)$', mk, re.M).group(1)
plants = [
 ('an ensures removed (the count)', '    ensures l > t->r.nl ==> \\result == t->r.len;\n', ''),
 ('line start adds newline counts, not lengths', 'while (l > k->nl) { l -= k->nl; pos += k->len; k++;', 'while (l > k->nl) { l -= k->nl; pos += k->nl; k++;'),
 ('read stops a byte before the end', 'while (got < n && pos < t->r.len) {', 'while (got < n && pos + 1 < t->r.len) {'),
]
src = open('src/text/text.c').read()
for name, old, new in plants:
    assert src.count(old) == 1, name
    d = tempfile.mkdtemp(); shutil.copytree('include', d + '/include')
    open(d + '/text.c', 'w').write(src.replace(old, new))
    r = subprocess.run(['frama-c', '-wp', '-wp-rte', '-wp-model', 'Typed+ref', '-wp-check-memory-model',
        '-wp-prover', 'z3,cvc5', '-wp-timeout', '40', '-wp-fct', fct,
        '-cpp-extra-args=-I%s/include -D_DEFAULT_SOURCE' % d, d + '/text.c'], capture_output=True, text=True)
    print(name, '->', re.findall(r'Proved goals: +\d+ / \d+', r.stdout))
