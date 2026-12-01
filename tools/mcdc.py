"""Structural coverage of the level A files (DO-178C's MC/DC and dead code
objectives, Davy 2026-12-01): from the .gcda files `make mcdc` leaves, gcc
14's condition coverage (masking MC/DC) and its line counts.  A gap is a
condition not shown to decide its outcome alone, either way, or a line no
run reaches.  Gaps inside a function Frama-C proves are exempt (DO-333: the
proof covers every input).  Every other gap must be in
tests/mcdc-known.txt, which only shrinks: a gap closed and still listed
fails too.  Keys name the source text, not the line number, so an edit
elsewhere leaves them alone.

usage: mcdc.py [--proved file:fn,fn]... files"""
import collections, json, subprocess, sys

proved, files, args = {}, [], sys.argv[1:]
while args:
    a = args.pop(0)
    if a == '--proved':
        f, fns = args.pop(0).split(':')
        proved[f] = set(fns.split(','))
    else: files.append(a)

gaps, conds, done = collections.Counter(), 0, 0
for f in files:
    src = open(f).read().split('\n')
    o = 'build/mcdc/o/' + f[:-2] + '.o'
    out = subprocess.run(['gcov-14', '--conditions', '--json-format', '--stdout', '-o', o, f],
                         capture_output=True, text=True, check=True).stdout
    for d in (json.loads(l) for l in out.splitlines() if l.startswith('{')):
        for g in d['files']:
            if not f.endswith(g['file']) and g['file'] != f: continue
            for l in g['lines']:
                fn = l.get('function_name', '?')
                if fn in proved.get(f, ()): continue
                text = ' '.join(src[l['line_number'] - 1].split())
                if l['count'] == 0: gaps[f'{f} {fn}: not run: {text}'] += 1
                for c in l.get('conditions', []):
                    conds, done = conds + c['count'], done + c['covered']
                    for k in c['not_covered_true']: gaps[f'{f} {fn}: condition {k} never true alone: {text}'] += 1
                    for k in c['not_covered_false']: gaps[f'{f} {fn}: condition {k} never false alone: {text}'] += 1

lines = [l.rstrip('\n') for l in open('tests/mcdc-known.txt') if l.strip() and l[0] != '#']
known = collections.Counter(l for l in lines if l[:2] != '~ ')
either = collections.Counter(l[2:] for l in lines if l[:2] == '~ ')   # a gap one machine has and another not
print(f'mcdc: {done} of {conds} condition outcomes shown (outside proved functions), {sum(gaps.values())} gaps')
bad = [f'mcdc: FAIL new gap: {g}' for g in sorted((gaps - known - either).elements())]
bad += [f'mcdc: FAIL closed, so off tests/mcdc-known.txt: {g}' for g in sorted((known - gaps).elements())]
for b in bad: print(b)
sys.exit(1 if bad else 0)
