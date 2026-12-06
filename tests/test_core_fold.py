#!/usr/bin/env python3
"""Closed folds as Neovim 0.12 draws and scrolls them (package 4), for
test_core_fold.c.
usage: test_core_fold.py N [SEED] [--mouse] --record FILE
Each case: a random text, a fold level per line (foldmethod=expr, "N" or
">N"), 'foldlevel' 0, 1 or 99, 'wrap' or not, a screen size, then commands:
a fold closed or opened at a line (:foldclose, :foldopen), zM, zR, the cursor
put on a line (cursor()), and the scrolling keys with counts (CTRL-E CTRL-Y
CTRL-D CTRL-U CTRL-F CTRL-B zt zz zb H M L gj gk).  With --mouse the case
may start with a :split (sp, 'splitbelow', the new window current) and has
press, drags and release (m: press 0, drag 1 or release 2 at a cell) then
ESC, sent as typed: from timers through nvim_input() and nvim_input_mouse(),
so Neovim's main loop runs normal_check() (foldAdjustVisual()) after each.
After each command it records the current window's rows (screenstring()),
which cells are Folded (F) or not (.), the top line, the cursor and the
Visual area's start.

The one known difference (--mouse): a drag below the window when a closed
fold reaches the text's end leaves Neovim's w_topline on the fold's last line
(jump_to_mouse()'s hasFolding()); Neovim draws the fold from there ("+-- 1
line") and its w_lines cache then answers hasFolding() with a fold from that
line, so the cursor, Visual mode and later scrolling follow a fold that is
not the buffer's.  Homeros keeps the top on the fold's first line, and the
recorder puts Neovim's top there too (winrestview()) after such a step; also
on the first line where a drag above the window took Neovim's w_topline to
0 (the same hasFolding() step from a fold that starts the text)."""
import concurrent.futures, json, os, random, subprocess, sys, tempfile
from test_core_screens import SETUP, gen_text

LUA = r'''
local c = vim.json.decode(io.open(IN):read('*a'))
vim.o.lines = c.rows
vim.o.columns = c.cols
LV = c.levels
function FE(l) return LV[l] or '0' end
vim.o.wrap = c.wrap
vim.wo.foldmethod = 'expr'
vim.wo.foldexpr = 'v:lua.FE(v:lnum)'
vim.wo.foldlevel = c.foldlevel
vim.cmd('normal! 1G^')
-- matchparen (--clean loads it) moves the top line from CursorMoved
vim.cmd('silent! NoMatchParen')
local function shot()
  vim.cmd('redraw!')
  local info = vim.fn.getwininfo(vim.fn.win_getid())[1]
  local rows, attrs = {}, {}
  for r = info.winrow, info.winrow + info.height - 1 do
    local s, a = {}, {}
    for col = 1, info.width do s[#s + 1] = vim.fn.screenstring(r, col) a[#a + 1] = vim.fn.screenattr(r, col) end
    rows[#rows + 1] = table.concat(s)
    attrs[#attrs + 1] = a
  end
  local p = vim.api.nvim_win_get_cursor(0)
  local v = vim.fn.getpos('v')
  local m = vim.fn.mode()
  return {rows = rows, attrs = attrs, top = info.topline - 1, line = p[1] - 1, col = p[2],
          mode = (m == 'v' or m == 'V') and m or 'n', vl = v[2] - 1, vc = v[3] - 1}
end
local out = {shot()}
local function finish()
  -- Folded's attribute, from a fold made by hand
  vim.cmd('only')
  vim.cmd('enew')
  vim.wo.foldmethod = 'manual'
  vim.api.nvim_buf_set_lines(0, 0, -1, false, {'a', 'b'})
  vim.cmd('1,2fold')
  vim.cmd('redraw!')
  local folded = vim.fn.screenattr(1, vim.fn.getwininfo(vim.fn.win_getid())[1].textoff + 1)
  for _, o in ipairs(out) do
    for r, a in ipairs(o.attrs) do
      for k, x in ipairs(a) do a[k] = x == folded and 'F' or '.' end
      o.attrs[r] = table.concat(a)
    end
  end
  io.open(OUT, 'w'):write(vim.json.encode(out))
  vim.cmd('qa!')
end
if not c.mouse then
  for _, k in ipairs(c.keys) do
    pcall(vim.api.nvim_feedkeys, vim.api.nvim_replace_termcodes(k, true, false, true), 'xt', false)
    out[#out + 1] = shot()
  end
  finish()
  return
end
local i = 0
local function step()
  if i > 0 then
    -- the known differences: the top on the first line of its closed fold,
    -- and on the first line where Neovim left w_topline 0
    local t = vim.fn.getwininfo(vim.fn.win_getid())[1].topline
    local f = vim.fn.foldclosed(math.max(t, 1))
    if t < 1 or f > 0 and f < t then vim.fn.winrestview({topline = f > 0 and f or 1}) end
    out[#out + 1] = shot()
  end
  i = i + 1
  local t = c.tokens[i]
  if not t then finish() return end
  if t[1] == 'm' then vim.api.nvim_input_mouse('left', ({'press', 'drag', 'release'})[t[2] + 1], '', 0, t[3], t[4])
  elseif t[1] == 'c' then pcall(vim.cmd, (t[2] + 1) .. 'foldclose')
  elseif t[1] == 'o' then pcall(vim.cmd, (t[2] + 1) .. 'foldopen')
  elseif t[1] == 'g' then vim.fn.cursor(t[2] + 1, 1)
  elseif t[1] == 'sp' then vim.cmd('split')
  else vim.api.nvim_input(c.keys[i]) end
  vim.defer_fn(step, 8)
end
vim.defer_fn(step, 8)
'''

def gen_levels(r, n):
    """foldexpr's value per line: a random walk of levels, a fold start
    now and then"""
    out, lv = [], 0
    for _ in range(n):
        x = r.random()
        if x < .25 and lv < 4: lv += 1; out.append('>%d' % lv)
        elif x < .4 and lv > 0: lv -= 1; out.append('%d' % lv)
        elif x < .5 and lv > 0: out.append('>%d' % lv)
        else: out.append('%d' % lv)
    return out

KEYS = ['C-e', 'C-y', 'C-d', 'C-u', 'C-f', 'C-b', 'zt', 'zz', 'zb', 'H', 'M', 'L', 'gj', 'gk']

def gen_mouse(r, ok, rows, cols, last):
    """a press at a cell of a window's text or below it (not a status line,
    which a press drags), one to four drags anywhere, the release, ESC.  Not
    on the last press's cell, which Neovim counts as a double click within
    'mousetime' and keys counts by cell alone"""
    p = last[0]
    while p == last[0]: p = [r.choice(ok), r.randrange(cols)]
    last[0] = p
    t = [['m', 0] + p] + [['m', 1, r.randrange(rows), r.randrange(cols)] for _ in range(r.randint(1, 4))]
    return t + [['m', 2] + t[-1][2:], ['\x1b']]

def gen_case(r, mouse=False):
    text = gen_text(r)
    # foldtext()'s cases: a C comment's start, fold markers, blank lines
    lines = text.split('\n')
    for i in range(len(lines)):
        x = r.random()
        if x < .05: lines[i] = r.choice(['/*', '// x', '/* a {{{1', '   ', '\t', ' * b', 'c }}} d', '{{{']) + lines[i]
    text = '\n'.join(lines)
    # mouse cases: ASCII, as a click's column is the drawn cell's vcol in
    # Neovim (mouse_check_grid()), which a wide character at a wrap moves
    if mouse: text = ''.join(ch if ch < '\x80' else 'x' for ch in text)
    n = max(1, text.count('\n') + (not text.endswith('\n')))
    toks = []
    rows = cols = None   # drawn last, as before --mouse, so seed 1's cases stay
    if mouse:
        rows, cols = r.choice([6, 10, 15, 24]), r.choice([20, 40, 60, 80])
        # lines of one row: a drag past a window whose line is taller sets
        # skipcol where Neovim does not (owed, PR 197's review c18)
        text = '\n'.join(l[:cols // 2] for l in text.split('\n'))
        mid = (rows - 2) // 2   # the upper window's status line after a split
        if r.random() < .5: toks.append(['sp'])
        ok = [y for y in range(rows - 2) if not toks or abs(y - mid) > 1]
    last = [None]
    for _ in range(r.randint(1, 24)):
        x = r.random()
        if mouse and x < .4: toks += gen_mouse(r, ok, rows, cols, last)
        elif x < .2: toks.append(['c', r.randrange(n)])
        elif x < .3: toks.append(['o', r.randrange(n)])
        elif x < .33: toks.append(['zM'])
        elif x < .35: toks.append(['zR'])
        elif x < .5 or mouse: toks.append(['g', r.randrange(n)])   # mouse cases: no scrolling keys
        else:
            k = r.choice(KEYS)
            # [count]zt puts line count at the top, which keys does not take yet
            toks.append([('' if k[0] == 'z' else r.choice(['', '', '', '2', '3', '7'])) + k])
    return {'text': text, 'levels': gen_levels(r, n), 'rows': rows or r.choice([6, 10, 15, 24]),
            'cols': cols or r.choice([20, 40, 60, 80]), 'wrap': r.random() < .5,
            'foldlevel': r.choice([0, 1, 99, 99]), 'tokens': toks, 'mouse': mouse}

def nvim_key(t):
    if t[0] == 'c': return ':%dfoldclose\r' % (t[1] + 1)
    if t[0] == 'o': return ':%dfoldopen\r' % (t[1] + 1)
    if t[0] == 'g': return ':call cursor(%d, 1)\r' % (t[1] + 1)
    if t[0] in ('m', 'sp'): return ''   # the Lua sends these
    if t[0] == '\x1b': return '<Esc>'
    s = t[0]
    i = 0
    while s[i].isdigit(): i += 1
    k = s[i:]
    return s[:i] + ('<%s>' % k if k.startswith('C-') else k)

def run_nvim(c):
    d = tempfile.mkdtemp()
    open(d + '/f', 'w').write(c['text'])
    json.dump(dict(c, keys=[nvim_key(t) for t in c['tokens']]), open(d + '/in.json', 'w'))
    open(d + '/t.lua', 'w').write('local IN, OUT = %r, %r\n' % (d + '/in.json', d + '/out.json') + LUA)
    subprocess.run(['nvim', '--clean', '--headless', '-c', SETUP, '-c', 'luafile ' + d + '/t.lua', 'f'],
                   cwd=d, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=120)
    return json.load(open(d + '/out.json'))

def main():
    a = sys.argv[1:]
    n, seed = int(a[0]), int(a[1]) if len(a) > 1 and a[1][0] != '-' else 1
    r = random.Random(seed)
    cases = [gen_case(r, '--mouse' in a) for _ in range(n)]
    with concurrent.futures.ThreadPoolExecutor(os.cpu_count()) as ex:
        out = list(ex.map(run_nvim, cases))
    # C rows cols wrap foldlevel, L the levels, F the text in hex, then per
    # screen (the first, then one after each command) T the command (none
    # before the first), W top line cursor line col, V (--mouse) the mode
    # (n, v or V) and the Visual start's line and col, R a row in hex, A
    # its cells (F Folded, . not), both without what ends them blank; E
    # ends the case
    with open(a[a.index('--record') + 1], 'w') as f:
        for c, o in zip(cases, out):
            f.write('C %d %d %d %d\nL %s\nF %s\n' % (c['rows'], c['cols'], c['wrap'], c['foldlevel'],
                                                    ' '.join(c['levels']), c['text'].encode().hex()))
            for i, s in enumerate(o):
                if i: f.write('T %s\n' % ' '.join(map(str, c['tokens'][i - 1])))
                f.write('W %d %d %d\n' % (s['top'], s['line'], s['col']))
                if c['mouse']: f.write('V %s %d %d\n' % (s['mode'], s['vl'], s['vc']))
                for row, at in zip(s['rows'], s['attrs']): f.write('R %s\nA %s\n' % (row.rstrip(' ').encode().hex(), at.rstrip('.')))
            f.write('E\n')

if __name__ == '__main__':
    main()
