#!/usr/bin/env python3
"""Review of PR 197, fifth pass: drags over closed folds against Neovim's
real main loop (typed input through nvim_input()/nvim_input_mouse() from
timers, so normal_check() and foldAdjustVisual() run), in
tests/test_core_fold.py's record format plus two tokens: "s" (:split with
'splitbelow', the new window current) and ESC.
usage: folddrag.py REPO N SEED OUT   (replay: test_zz_folddrag OUT -v)
Environment: NOFOLD=1 (every level 0), NOSPLIT=1, CASES=file.json (those
cases instead of random ones; OUT.json holds a run's cases)."""
import concurrent.futures, json, os, random, subprocess, sys, tempfile
repo = sys.argv[1]
sys.path.insert(0, repo + '/tests')
src = open(repo + '/tests/test_core_fold.py').read()
src = src[:src.rindex("if __name__")]
exec(src)

LUA2 = r'''
local c = vim.json.decode(io.open(IN):read('*a'))
vim.o.lines = c.rows
vim.o.columns = c.cols
vim.o.wrap = c.wrap
vim.o.splitbelow = true
LV = c.levels
function FE(l) return LV[l] or '0' end
vim.wo.foldmethod = 'expr'
vim.wo.foldexpr = 'v:lua.FE(v:lnum)'
vim.wo.foldlevel = c.foldlevel
vim.cmd('normal! 1G^')
-- matchparen (loaded by --clean) searches from CursorMoved and restores the view, which moves the top line
vim.cmd('silent! NoMatchParen')
local function shot()
  vim.cmd('redraw!')
  local info = vim.fn.getwininfo(vim.fn.win_getid())[1]
  local rows, attrs = {}, {}
  for r = 1, info.height do
    local s = {}
    for col = 1, info.width do s[#s + 1] = vim.fn.screenstring(info.winrow + r - 1, col) end
    rows[#rows + 1] = table.concat(s)
    attrs[#attrs + 1] = ''
  end
  local p = vim.api.nvim_win_get_cursor(0)
  local m = vim.fn.mode()
  local v = vim.fn.getpos('v')
  return {rows = rows, attrs = attrs, top = info.topline - 1, line = p[1] - 1, col = p[2], mode = m, vl = v[2] - 1, vc = v[3] - 1}
end
local out = {shot()}
local i = 0
local function step()
  if i > 0 then out[#out + 1] = shot() end
  i = i + 1
  local t = c.tokens[i]
  if not t then
    io.open(OUT, 'w'):write(vim.json.encode(out))
    vim.cmd('qa!')
    return
  end
  if t[1] == 'm' then
    vim.api.nvim_input_mouse('left', ({'press', 'drag', 'release'})[t[2] + 1], '', 0, t[3], t[4])
  elseif t[1] == 'c' then pcall(vim.cmd, (t[2] + 1) .. 'foldclose')
  elseif t[1] == 'o' then pcall(vim.cmd, (t[2] + 1) .. 'foldopen')
  elseif t[1] == 'g' then vim.fn.cursor(t[2] + 1, 1)
  elseif t[1] == 's' then vim.cmd('split')
  else
    vim.api.nvim_input(c.keys[i])
  end
  vim.defer_fn(step, 8)
end
vim.defer_fn(step, 8)
'''

def gen(r):
    c = gen_case(r, True)
    n = max(1, c['text'].count('\n') + (not c['text'].endswith('\n')))
    rows, cols = c['rows'], c['cols']
    toks = []
    split = r.random() < .5 and not os.environ.get('NOSPLIT')
    if os.environ.get('NOFOLD'): c['levels'] = ['0'] * n
    if split: toks.append(['s'])
    # a press on a status line drags it (Neovim resizes the windows): not here
    mid = (rows - 2) // 2
    ok = [y for y in range(rows - 2) if not split or abs(y - mid) > 1]
    last = None
    for _ in range(r.randint(2, 12)):
        x = r.random()
        if x < .5:
            p = last
            while p == last: p = [r.choice(ok), r.randrange(cols)]
            last = p
            toks.append(['m', 0] + p)
            for _ in range(r.randint(1, 4)):
                toks.append(['m', 1, r.randrange(rows), r.randrange(cols)])
            toks.append(['m', 2] + toks[-1][2:])
            toks.append(['\x1b'])
        elif x < .7: toks.append(['c', r.randrange(n)])
        elif x < .75: toks.append(['o', r.randrange(n)])
        elif x < .8: toks.append(['zM'])
        else: toks.append([r.choice(['C-e', 'C-y', 'C-d', 'C-u', 'zt', 'zb', 'zz'])])
    c['tokens'] = toks
    return c

def key2(t):
    if t[0] == 's': return ':split\r'
    if t[0] == '\x1b': return '<Esc>'
    if t[0] == 'm': return ''
    k = nvim_key(t)
    return k.replace('\r', '<CR>').replace('\x05', '<C-e>').replace('\x19', '<C-y>').replace('\x04', '<C-d>').replace('\x15', '<C-u>')

def run2(c):
    d = tempfile.mkdtemp()
    open(d + '/f', 'w').write(c['text'])
    json.dump(dict(c, keys=[key2(t) for t in c['tokens']]), open(d + '/in.json', 'w'))
    open(d + '/t.lua', 'w').write('local IN, OUT = %r, %r\n' % (d + '/in.json', d + '/out.json') + LUA2)
    subprocess.run(['nvim', '--clean', '--headless', '-c', SETUP, '-c', 'luafile ' + d + '/t.lua', 'f'],
                   cwd=d, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=120)
    return json.load(open(d + '/out.json'))

n, seed, outp = int(sys.argv[2]), int(sys.argv[3]), sys.argv[4]
r = random.Random(seed)
cases = [gen(r) for _ in range(n)]
if os.environ.get('CASES'): cases = json.load(open(os.environ['CASES']))   # hand-made cases
json.dump(cases, open(outp + '.json', 'w'))
with concurrent.futures.ThreadPoolExecutor(os.cpu_count()) as ex:
    out = list(ex.map(run2, cases))
with open(outp, 'w') as f:
    for c, o in zip(cases, out):
        f.write('C %d %d %d %d\nL %s\nF %s\n' % (c['rows'], c['cols'], c['wrap'], c['foldlevel'], ' '.join(c['levels']), c['text'].encode().hex()))
        for i, s in enumerate(o):
            if i: f.write('T %s\n' % ' '.join(map(str, c['tokens'][i - 1])))
            f.write('W %d %d %d\nV %s %d %d\n' % (s['top'], s['line'], s['col'], s['mode'] if s['mode'] in 'vV' else 'n', s['vl'], s['vc']))
            for row in s['rows']: f.write('R %s\n' % row.rstrip(' ').encode().hex())
        f.write('E\n')
