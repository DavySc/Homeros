# PR 265 review: what lean.nvim's show_reverse_lookup and VS Code's
# AbbreviationHoverProvider say for each symbol of src/snip/abbrev.h,
# against Homeros's \\ message (look.c)
import re, subprocess, sys
ab = []
for l in open(sys.argv[1], encoding='utf8'):
    m = re.match(r'\{ "((?:[^"\\]|\\.)*)", "((?:[^"\\]|\\.)*)" \},', l)
    if m: ab.append(tuple(re.sub(r'\\(.)', r'\1', x) for x in m.groups()))
syms = []
for a, s in ab:
    if s not in syms and '$CURSOR' not in s and '\n' not in s: syms.append(s)
open('/tmp/pr265-syms.txt', 'w', encoding='utf8').write(''.join(s + '\n' for s in syms))
out = subprocess.run([sys.argv[2], '/tmp/pr265-syms.txt'], capture_output=True, text=True).stdout.splitlines()
got = dict(l.split('\t', 1) for l in out)
def nvim(text):   # reverse_lookup: every symbol the text starts with, longest first; shorter abbreviations first, then by bytes
    r = []
    for n in range(len(text.encode()), 0, -1):
        v = sorted((a for a, s in ab if s.encode() == text.encode()[:n]), key=lambda a: (len(a.encode()), a.encode()))
        if v: r.append('Type %s with: %s' % (text.encode()[:n].decode(), ' '.join('\\' + a for a in v)))
    return r
def vscode(text):   # findSymbolsIn + collectAllAbbreviations: the table's order
    seen = []
    for a, s in ab:
        if text.startswith(s) and s not in seen: seen.append(s)
    return ['Type %s using %s' % (s, ' or '.join('\\' + a for a, t in ab if t == s)) for s in seen]
more = order_nv = order_vs = same_vs = 0
ex = []
for s in syms:
    h = got[s]
    n, v = nvim(s), vscode(s)
    if len(n) > 1: more += 1; len(ex) < 3 and ex.append((s, h, n))
    hl = h.split(' using ')[1].split(' or ')
    order_nv += hl != n[0].split(': ')[1].split(' ')
    order_vs += [h] != [x for x in v if x.startswith('Type %s using' % s)]
    same_vs += [h] == v
print('%d abbreviations, %d symbols' % (len(ab), len(syms)))
print('Homeros shows one symbol where both references show more: %d symbols' % more)
print('order of the abbreviations differs from lean.nvim: %d; from VS Code: %d; whole message equals VS Code: %d' % (order_nv, order_vs, same_vs))
for s, h, n in ex: print(' ', s, '|', h, '|', n)
for s in ['→', '⋂₀']: print(' ', got[s], '| nvim', nvim(s), '| vscode', vscode(s))
