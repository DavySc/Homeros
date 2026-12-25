#!/usr/bin/env python3
"""Plants of one file run fast, for the review of PR 267.
  plants.py apply            every plant in tests/plants/*.txt applies exactly once (prints the ones that do not)
  plants.py run FILE [word]  each plant of FILE whose name holds `word` (default "debug linux"), aimed at
                             src/debug/engine/target.c and test_debug_target: target.c with the plant and the
                             test compiled alone (ASan, UBSan), run once; caught = it fails.  JOBS at a time."""
import glob, os, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor

def plants(path):
	for n, l in enumerate(open(path, encoding='utf-8'), 1):
		l = l.rstrip('\n')
		if not l or l[0] == '#': continue
		f = l.split('~', 5)
		if len(f) == 6: yield n, f

def nl(s): return s.replace('¶', '\n')

if sys.argv[1] == 'apply':
	total = bad = 0
	for p in sorted(glob.glob('tests/plants/*.txt')):
		for n, f in plants(p):
			total += 1
			try: c = open(f[3], encoding='utf-8', errors='replace').read().count(nl(f[4]))
			except OSError: c = -1
			if c != 1: bad += 1; print(f'{p}:{n}: {c} occurrences in {f[3]}: {f[0]}')
	print(f'{total} plants, {bad} do not apply exactly once')
	sys.exit(bad != 0)

def one(item):
	n, f = item
	d = tempfile.mkdtemp(prefix='plant267-')
	src = open(f[3], encoding='utf-8').read().replace(nl(f[4]), nl(f[5]))
	open(d + '/target.c', 'w', encoding='utf-8').write(src)
	cc = subprocess.run(['gcc', '-std=c17', '-D_DEFAULT_SOURCE', '-Wall', '-Wextra', '-Werror', '-Iinclude', '-Isrc/debug/engine', '-O1', '-g',
		'-fsanitize=address,undefined', '-fno-omit-frame-pointer', '-fno-sanitize-recover=all', '-o', d + '/t', 'tests/test_debug_target.c', d + '/target.c'],
		capture_output=True, text=True)
	if cc.returncode: return n, f[0], 'DOES NOT COMPILE: ' + cc.stderr.strip().split('\n')[0]
	try: r = subprocess.run([d + '/t'] + sys.argv[4:], capture_output=True, text=True, timeout=900)
	except subprocess.TimeoutExpired: return n, f[0], 'caught (no end in 900 s)'
	last = [l for l in (r.stdout + r.stderr).strip().split('\n') if 'round' in l or 'CHECK' in l or 'ERROR' in l][:1]
	return n, f[0], ('caught' if r.returncode else 'NOT CAUGHT') + f' (exit {r.returncode}) ' + ' '.join(last)[:160]

word = sys.argv[3] if len(sys.argv) > 3 else 'debug linux'
todo = [(n, f) for n, f in plants(sys.argv[2]) if word in f[0] and f[3] == 'src/debug/engine/target.c']
with ThreadPoolExecutor(int(os.environ.get('JOBS', '3'))) as ex:
	for n, name, res in ex.map(one, todo): print(f'{sys.argv[2]}:{n}: {res}: {name}', flush=True)
