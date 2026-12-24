#!/usr/bin/env python3
"""nomod.py WORKTREE N [seed]: tools/conform.py's random key sequences in a
'nomodifiable' buffer: nvim --headless (setlocal nomodifiable after :edit)
against nomod_drv.  Compares lines, cursor, whether Insert mode was ever
entered (nvim: InsertEnter) and counts crashes."""
import json, os, random, re, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
wt, n = sys.argv[1], int(sys.argv[2])
seed = int(sys.argv[3]) if len(sys.argv) > 3 else 1
src = open(wt + '/tools/conform.py').read()
src = src[:src.rindex('main()')]
sys.argv = ['x']
exec(src)
LUA2 = LUA.replace("vim.api.nvim_win_set_cursor(0, {1, 0})",
   "vim.api.nvim_win_set_cursor(0, {1, 0}) vim.bo.modifiable = false vim.g.ins = 0 vim.v.errmsg = ''").replace(
   "cursor = cur}", "cursor = cur, ins = vim.g.ins, e21 = vim.v.errmsg:find('E21') and 1 or 0, mod = vim.bo.modified and 1 or 0}")
assert LUA2 != LUA
def nv1(c):
  with tempfile.TemporaryDirectory() as d:
    fi, fo, fl = d + '/in.json', d + '/out.json', d + '/t.lua'
    json.dump([c], open(fi, 'w'))
    open(fl, 'w').write('local IN, OUT = %r, %r\n' % (fi, fo) + LUA2)
    subprocess.run(['nvim', '--clean', '--headless', '--cmd', 'let g:loaded_matchit=1', '-c', SETUP, '-c', 'au InsertEnter * let g:ins = 1', '-c', 'luafile ' + fl],
                   stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=600)
    return json.load(open(fo, errors='surrogateescape'))[0]
def our(c):
    with tempfile.NamedTemporaryFile('w', suffix='.txt', delete=False) as f: f.write(c['text'])
    keys = ' '.join(str(CODES[t]) if t in CODES else str(ord(t)) for k in c['keys'] for t in re.findall('<[^<>]+>|.', k))
    try: p = subprocess.run([wt + '/build/san/nomod_drv', f.name, '1'], input=keys.encode(), capture_output=True, timeout=20)
    except subprocess.TimeoutExpired: return {'error': 'timeout'}
    finally: os.unlink(f.name)
    if p.returncode: return {'error': p.returncode, 'stderr': p.stderr[-1500:].decode(errors='backslashreplace')}
    return json.loads(p.stdout.decode(errors='surrogateescape'))
r = random.Random(seed)
cases = [{'text': gen_text(r), 'keys': gen_keys(r)} for _ in range(n)]
if os.environ.get('CASES'): cases = json.load(open(os.environ['CASES'])); seed = 0   # hand-written cases instead
with ThreadPoolExecutor(os.cpu_count()) as x:
    want = list(x.map(nv1, cases)); got = list(x.map(our, cases))
crash = cur = ins = e21 = lines = 0
out = []
for c, w, g in zip(cases, want, got):
    kind = None
    if 'error' in g: crash += 1; kind = 'crash'
    elif g['lines'] != w['lines']: lines += 1; kind = 'lines'
    elif g['ins'] != w['ins']: ins += 1; kind = 'ins'
    elif g['cursor'] != w['cursor']: cur += 1; kind = 'cursor'
    elif g['e21'] != w['e21']: e21 += 1; kind = 'e21'
    if kind: out.append({'kind': kind, 'text': c['text'], 'keys': c['keys'], 'nvim': w, 'ours': g})
print('%d sequences (seed %d): %d crash, %d lines differ, %d Insert entered differs, %d cursor differs, %d only E21 differs' % (n, seed, crash, lines, ins, cur, e21))
json.dump(out, open('%s.%d.json' % (os.path.basename(wt), seed), 'w'), ensure_ascii=False, indent=0)
