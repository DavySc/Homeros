#!/usr/bin/env python3
"""Review of PR 291: applies each plant of LIST whose name matches PATTERN to a copy of src/debug/engine, builds
tests/test_debug_unwind_linux.c with it alone (gcc, ASan and UBSan) and runs it. usage: plants.py LIST PATTERN [JOBS]"""
import sys, os, re, shutil, subprocess, concurrent.futures as cf
H = os.path.abspath(os.path.dirname(__file__) + '/../..'); E = H + '/src/debug/engine'
os.environ['PATH'] = H + '/tools-env/bin:' + os.environ['PATH']
def one(line):
    name, target, prep, file, old, new = line.rstrip('\n').split('~', 5)
    d = '/tmp/pr-291-plants/' + re.sub(r'\W+', '_', name)[:60]
    shutil.rmtree(d, ignore_errors=True); shutil.copytree(E, d)
    p = d + '/' + os.path.basename(file); s = open(p).read(); old = old.replace('¶', '\n'); new = new.replace('¶', '\n')
    if s.count(old) != 1: return f'BROKEN        {name}'
    open(p, 'w').write(s.replace(old, new))
    c = subprocess.run(['gcc', '-std=c17', '-D_DEFAULT_SOURCE', '-Wall', '-Wextra', '-Werror', '-O1', '-g', '-fsanitize=address,undefined', '-fno-sanitize-recover=all', '-I' + H + '/include', '-I' + H + '/tests', '-I' + d,
                        '-o', d + '/t', H + '/tests/test_debug_unwind_linux.c', '-I' + H + '/src/debug/engine'] + [d + '/' + f for f in ('unwind.c', 'target.c', 'dwarf.c', 'x64.c')], capture_output=True, text=True)
    if c.returncode: return f'NO BUILD      {name}: {c.stderr.strip().splitlines()[0] if c.stderr.strip() else ""}'
    r = subprocess.run([d + '/t'], capture_output=True, text=True, env=dict(os.environ, ASAN_OPTIONS='detect_leaks=0'))
    out = [l for l in (r.stdout + r.stderr).splitlines() if l != '63']
    shutil.rmtree(d, ignore_errors=True)
    return f'NOT CAUGHT    {name}' if r.returncode == 0 else f'caught        {name}: {next((l for l in out if "CHECK" in l or "frames up" in l or "ERROR" in l or "runtime error" in l), out[-1] if out else "?")[:150]}'
lines = [l for l in open(sys.argv[1], encoding='utf-8') if re.search(sys.argv[2], l.split('~')[0]) and not l.startswith('#')]
with cf.ThreadPoolExecutor(int(sys.argv[3]) if len(sys.argv) > 3 else 2) as ex:
    for res in ex.map(one, lines): print(res, flush=True)
