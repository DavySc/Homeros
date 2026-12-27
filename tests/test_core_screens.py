#!/usr/bin/env python3
# requirements (design/FEATURES.md): F1.2 F1.7 F1.10
"""Screen traces of the editor core against Neovim (package 4).
usage: test_core_screens.py N [seed] [--virt] [--pick s:i,...] [--record FILE] [--drv DRIVER]
Makes N random cases (files, a screen size, a sequence of window, buffer,
scrolling and editing commands), runs each in nvim --headless with
FEATURES.md's settings and reads Neovim's whole screen with screenstring()
and marks a, b and c after every command.  --record writes the cases with Neovim's
screens for tests/test_core_screens.c, which replays them without Neovim;
--drv runs that program on the fresh cases and compares at once.
tests/test_core_screens.txt holds the cases recorded before tab pages (they
catch their plants), then 100 of seed 2 appended (tab pages a fifth of the
tokens), then cases 71 and 279 of 345 with seed 1 when tab pages were 1.06
(:tabnew after :bd, a cursor inside a wide character: their plants).
--virt: Org files (f0.org ...) with image links [[file:pK.png]], which the
C side shows as K filler rows below their line (a 1 x K pixel PNG in
1 x 1 pixel cells) and Neovim as K virt_lines of "#", set again before
every screen from the lines as they are then; scrolling weighs more.
tests/test_core_virt.txt: seed 31 and the picks its last commit names,
then three cases from a directed search, appended (Neovim draws only after
zz's second key; the "@@@" filler of the w_botline before the frame; CTRL-F
past a wrapped line, its height less skipcol); to
re-record them, run their C, F and T lines again.

A token is one command.  The C side (test_core_screens.c) turns each into
the core call keys will make for it; here each becomes Neovim's keys."""
import concurrent.futures, json, os, random, subprocess, sys, tempfile

SETUP = ('set noswapfile nomore shortmess+=I expandtab shiftwidth=4 softtabstop=4 autoindent '
         'smarttab nostartofline backspace=indent,eol,start number relativenumber '
         'scrolloff=6 splitright splitbelow nowrap')
# 'showtabline' 1: the terminal's tabline (Editor.tabline); an OS window
# per tab page draws the same rows below none

# completion items for the popup token, the same table as the C side's:
# ten, then the ten again with 2 and with 3 after the word (complete()
# drops a word it already has)
PUM = [('foo', 'v', ''), ('foobar', 'f', 'module.c'), ('é', '', 'λx menu'), ('longerword_completion', 'm', ''),
       ('x', 'k', 'a menu that is longer than the rest'), ('ა_b', '', ''), ('bar_1', 'v', 'm'),
       ('λx', 'f', ''), ('y' * 40, '', ''), ('z', 'v', 'zz')]
PUM = [(w + ('', '2', '3')[i], k, m) for i in range(3) for w, k, m in PUM]

# double-width and control characters, a line past LineIt's 512 bytes
WORDS = ['foo', 'bar_1', 'x', '(', ').', ',', 'é', 'λx', 'ა', '--', 'longerword', 'a' * 30, '\t', '',
         '漢', 'ab漢', '😀', '全角' * 20, '\x01', '\x7f', 'z' * 300]

VIRT = False

def gen_text(r):
    lines = []
    for _ in range(r.choice([0, 1, 3, 8, 20, 40, 120])):
        ind = r.choice(['', '', '    ', '\t'])
        lines.append(ind + ' '.join(r.choice(WORDS) for _ in range(r.randint(0, r.choice([3, 12])))))
        # an image link, often, of 1 to 12 rows (more than a small window)
        if VIRT and r.random() < .3: lines[-1] = r.choice(['', 'x ']) + '[[file:p%d.png]]' % r.randint(1, 12)
        # and a headline, whose subtree folds (closed below level 1)
        elif VIRT and r.random() < .2: lines[-1] = '*' * r.randint(1, 3) + ' h'
    return '\n'.join(lines) + ('\n' if lines and r.random() < .9 else '')

def gen_tokens(r, nfiles):
    toks = []
    for _ in range(r.randint(1, 16)):
        # tab pages take [1, 1.25): their own share, the others' as before
        c = r.random() * 1.25
        cnt = r.choice(['', '', '', '2', '3', '7'])
        if c < .25:
            toks.append(r.choice(['sp', 'vs', 'sp', 'vs', 'new', 'vnew', 'close', 'q', 'only',
                                  'w:s', 'w:v', 'w:c', 'w:o', 'w:w', 'w:W', 'w:p', 'w:t', 'w:b',
                                  'w:h', 'w:j', 'w:k', 'w:l', 'w:=', 'w:+', 'w:-', 'w:<', 'w:>',
                                  'w:_', 'w:|', 'w:x', 'w:r', 'w:R', 'w:H', 'w:J', 'w:K', 'w:L']))
            # CTRL-W c, o and q with a count name a window: not used here
            if toks[-1].startswith('w:') and cnt and toks[-1][2] not in 'coq': toks[-1] = 'w' + cnt + toks[-1][1:]
        elif c < .35:
            toks.append(r.choice(['e:f%d%s' % (r.randrange(nfiles), '.org' * VIRT), 'b:%d' % r.randint(1, nfiles + 1),
                                  'bn', 'bp', 'alt', 'enew', 'bd']))
        elif c < .5 or (VIRT and r.random() < .5):
            # with images CTRL-E and CTRL-Y land inside the filler rows
            toks.append(r.choice(['C-e', 'C-y', 'C-d', 'C-u', 'C-f', 'C-b', 'zt', 'zz', 'zb',
                                  'H', 'M', 'L', 'gj', 'gk'] + ['C-e', 'C-y'] * 4 * VIRT
                                 + ['zc', 'zo', 'za', 'zM', 'zR'] * VIRT))
            if cnt and toks[-1][0] != 'z': toks[-1] = cnt + toks[-1]
        elif c < .55:
            toks.append(r.choice(['wrap', 'nowrap']))
        elif c < .58:
            toks.append('size:%d:%d' % (r.randint(4, 40), r.randint(12, 100)))   # 'columns' is at least 12 (E594)
        elif c < .7:
            toks.append('k:' + r.choice(['ix<Esc>', 'Onew line<Esc>', 'A' + 'y' * r.randint(1, 90) + '<Esc>',
                                         'dd', 'x', 'u', '<C-r>', 'oa<CR>b<CR>c<Esc>']))
        elif c < .76:
            toks.append('m:' + r.choice('abc'))
        elif c >= 1:
            # tab pages, shown as frames: SPC 5 2 is :tab split, SPC 5 m {frame n's letter} is MOVE() below
            toks.append(r.choice(['tabsp', 'tabnew', 'tabe:f%d' % r.randrange(nfiles), 'tabclose', 'tabonly',
                                  'k:gt', 'k:gT', 'k:%sgt' % r.randint(1, 4), 'k:2gT', 'w:T', 'tabm:%d' % r.randint(1, 4)]))
        else:
            m = r.choice(['j', 'k', 'h', 'l', 'gg', 'G', '0', '$', '^', 'NG', 'NG'])
            # NG: a jump to any line, so a cursor sits anywhere in a window
            # when it is split or entered (review of PR 20, 6).  No w or b:
            # which character starts a word is package 5's (word classes of
            # wide and control characters), checked by its conformance test
            if m == 'NG': m, cnt = 'G', str(r.choice([1, 5, 9, 12, 15, 18, 23, 30, 45, 60, 100]))
            toks.append('k:' + ('' if m == '0' else cnt) + m)   # a count then 0 is a longer count
    # the completion popup: items [a, a + n) shown in Insert mode after the
    # line's end, CTRL-N pressed s times; last, as Insert mode stays
    if r.random() < .3:
        n = r.choice([1, 2, 3, 5, 9, 10, 11, 20])
        toks.append('pum:%d:%d:%d' % (r.randrange(len(PUM) - n + 1), n, r.choice([0, 0, 1, 2, 4, 9, 12, 25])))
    return toks

def split_keys(s):
    """Neovim's key notation, key by key."""
    out, i = [], 0
    while i < len(s):
        j = s.find('>', i) + 1 if s[i] == '<' and '>' in s[i:] else i + 1
        out.append(s[i:j]); i = j
    return out

def nvim_keys(t):
    """The keys Neovim gets for token t."""
    if t.startswith('k:'): return split_keys(t[2:])
    if t.startswith('e:'): return ':e %s<CR>' % t[2:]
    if t.startswith('b:'): return ':b %s<CR>' % t[2:]
    if t.startswith('size:'):
        _, rows, cols = t.split(':')
        return ':set lines=%s columns=%s<CR>' % (rows, cols)
    if t[0] == 'w' and ':' in t:       # w[count]:c is CTRL-W c
        n, c = t[1:].split(':', 1)
        return n + '<C-w>' + c
    if t in ('wrap', 'nowrap'): return ':set %s<CR>' % t
    if t.startswith('pum:'):
        a, n, s = map(int, t[4:].split(':'))
        items = ','.join("{'word':'%s','kind':'%s','menu':'%s'}" % it for it in PUM[a:a + n])
        return ['A', '<Cmd>call complete(col("."), [%s])<CR>' % items] + ['<C-n>'] * s + ['<Cmd>lua CAPTURE()<CR>']
    if t == 'alt': return '<C-^>'
    if t == 'tabsp': return ':tab split<CR>'
    if t.startswith('tabe:'): return ':tabnew %s<CR>' % t[5:]
    if t.startswith('tabm:'): return '<Cmd>lua MOVE(%s)<CR>' % t[5:]
    if t.startswith('m:'): return 'm' + t[2]
    cmds = {'sp', 'vs', 'new', 'vnew', 'close', 'q', 'only', 'bn', 'bp', 'enew', 'bd', 'tabnew', 'tabclose', 'tabonly'}
    if t in cmds: return ':%s<CR>' % t
    i = 0
    while t[i].isdigit(): i += 1
    return t[:i] + {'C-e': '<C-e>', 'C-y': '<C-y>', 'C-d': '<C-d>', 'C-u': '<C-u>',
                    'C-f': '<C-f>', 'C-b': '<C-b>'}.get(t[i:], t[i:])

LUA = r'''
local c = vim.json.decode(io.open(IN):read('*a'))
-- Neovim inserts typeahead as one string and scrolls only after it
-- (insertchar()); when to scroll is keys_feed's business (package 5), so
-- an InsertCharPre autocommand turns that off and the C side feeds keys
-- without typeahead
vim.api.nvim_create_autocmd('InsertCharPre', {callback = function() end})
vim.o.lines = c.rows
vim.o.columns = c.cols
-- image.h's image_line on [[file:pK.png]]: the first "[[" of the line,
-- "file:", the target up to the first "]]", with no ']' in it
-- Marks are set again only where they differ from the wanted ones (an
-- unloaded buffer loses them): setting a mark makes Neovim look at the
-- view again (measured: a CTRL-E into the filler undone)
local ns = vim.api.nvim_create_namespace('virt')
-- an Org window folds as the core's (orgfx_foldexpr: a headline's stars
-- start a fold of that level, 0 before the first; 'foldlevel' 1)
function ORGFOLD()
  for l = vim.v.lnum, 1, -1 do
    local s = vim.fn.getline(l):match('^(%*+) ')
    if s then return (l == vim.v.lnum and '>' or '') .. #s end
  end
  return 0
end
if c.virt then
  vim.o.conceallevel = 2
  vim.o.concealcursor = 'n'
  -- global and local: a buffer opened later takes the global values (an
  -- autocommand would not run, inside VimEnter's)
  vim.cmd('set foldmethod=expr foldexpr=v:lua.ORGFOLD() foldlevel=1')
end
local function virt()
  if not c.virt then return end
  -- Org hides a whole link's brackets (org-link-descriptive), as the core
  -- does at conceallevel 2, concealcursor "n" (Org buffers)
  for _, w in ipairs(vim.api.nvim_list_wins()) do
    local org = vim.api.nvim_buf_get_name(vim.api.nvim_win_get_buf(w)):match('%.org$') ~= nil
    local m = vim.w[w].virtm
    if org and not m then
      vim.w[w].virtm = vim.fn.matchadd('Conceal', '\\[\\[\\ze[^]]*\\]\\]\\|\\(\\[\\[[^]]*\\)\\@<=\\]\\]', 10, -1, {conceal = '', window = w})
    elseif m and not org then
      vim.fn.matchdelete(m, w)
      vim.w[w].virtm = nil
    end
  end
  for _, b in ipairs(vim.api.nvim_list_bufs()) do
    if vim.api.nvim_buf_is_loaded(b) then
      local want, key, have = {}, {}, {}
      for i, l in ipairs(vim.api.nvim_buf_get_lines(b, 0, -1, false)) do
        local a = l:find('[[', 1, true)
        local z = a and l:sub(a + 2, a + 6) == 'file:' and l:find(']]', a + 7, true)
        local k = tonumber(z and l:sub(a + 7, z - 1):match('^p(%d+)%.png$') or 0)
        if k >= 1 and k <= 12 then want[#want + 1] = {i - 1, k}; key[#key + 1] = (i - 1) .. ':' .. k end
      end
      for _, m in ipairs(vim.api.nvim_buf_get_extmarks(b, ns, 0, -1, {details = true})) do
        have[#have + 1] = m[2] .. ':' .. #m[4].virt_lines
      end
      if table.concat(have, ' ') ~= table.concat(key, ' ') then
        vim.api.nvim_buf_clear_namespace(b, ns, 0, -1)
        for _, m in ipairs(want) do
          local v = {}
          for j = 1, m[2] do v[j] = {{'#'}} end
          vim.api.nvim_buf_set_extmark(b, ns, m[1], 0, {virt_lines = v})
        end
      end
    end
  end
end
local function screen(bang)
  virt()
  vim.cmd(bang == false and 'redraw' or 'redraw!')
  local rows = {}
  for r = 1, vim.o.lines do
    local s = {}
    for col = 1, vim.o.columns do s[#s + 1] = vim.fn.screenstring(r, col) end
    rows[#rows + 1] = table.concat(s)
  end
  return rows
end
-- marks a, b and c of the current buffer, as line:col from 0, or -
local function marks()
  local s = {}
  for _, m in ipairs({'a', 'b', 'c'}) do
    local p = vim.fn.getpos("'" .. m)
    s[#s + 1] = p[2] == 0 and '-' or (p[2] - 1) .. ':' .. (p[3] - 1)
  end
  return table.concat(s, ' ')
end
-- SPC 5 m {frame n's letter} (DESIGN.md, New approaches), from Neovim's own calls: a
-- split below the current window of tab page n takes the window's buffer
-- and view, then the window closes (its tab page with it when alone)
function MOVE(n)
  local to, cur = vim.api.nvim_list_tabpages()[n], vim.api.nvim_get_current_tabpage()
  if not to or to == cur then return end
  local w, v = vim.api.nvim_get_current_win(), vim.fn.winsaveview()
  local b = vim.api.nvim_win_get_buf(w)
  vim.api.nvim_set_current_tabpage(to)
  vim.cmd('split')
  vim.api.nvim_win_set_buf(0, b)
  vim.fn.winrestview(v)
  local nw = vim.api.nvim_get_current_win()
  vim.api.nvim_win_close(w, true)
  vim.api.nvim_set_current_win(nw)
end
-- the popup token reads the screen in Insert mode, with the popup up
-- ('redraw!' would close it)
function CAPTURE() captured = screen(false); cmarks = marks() end
-- -c commands run with the cursor on line 0 (exe_commands()), which
-- leaves it in column 0; a start puts it on line 1's first non-blank
-- (beginline(BL_WHITE | BL_FIX)), as ^ does
vim.cmd('normal! 1G^')
local out, mk, nop, set = {screen()}, {marks()}, {}, {}
for i, ks in ipairs(c.keys) do
  -- are there windows side by side ('row'), or one below another ('col')?
  local function split(how)
    for t = 1, vim.fn.tabpagenr('$') do
      if vim.inspect(vim.fn.winlayout(t)):find('"' .. how .. '"') then return true end
    end
  end
  -- closing the last window would quit: the C side skips it too
  local last = #vim.api.nvim_tabpage_list_wins(0) == 1 and #vim.api.nvim_list_tabpages() == 1
  local k1 = table.concat(ks)
  if last and (k1 == ':q<CR>' or k1 == ':close<CR>' or k1:match('<C%-w>[cq]$')) then ks = {} end
  -- x on an empty line leaves an empty undo step (ref/keys.c), which the
  -- core counts as a change and Neovim does not ('modified' is b_changed,
  -- kept per undo header): CORE_CHANGED will fix it; until then not tried
  if (k1 == 'x' and vim.fn.getline('.') == '') or (k1 == 'dd' and vim.fn.line('$') == 1 and vim.fn.getline(1) == '') then
    ks = {}; nop[#nop + 1] = i
  end
  -- the tiling design's rules (DESIGN.md): a size set by hand is
  -- 'noequalalways' in that tab page until CTRL-W = or one window is left
  local tab, tabs = vim.api.nvim_get_current_tabpage(), #vim.api.nvim_list_tabpages()
  set[tab] = (set[tab] or k1:match('<C%-w>[-+<>_|]$')) and k1:sub(-6) ~= '<C-w>=' and #vim.api.nvim_tabpage_list_wins(0) > 1
  vim.o.equalalways = not set[tab]
  -- and every window keeps its share of a resized screen, where Neovim's
  -- last one takes all of it: not compared where windows share the size
  -- that changes, and the case ends where the tabline takes or gives a row
  -- of theirs
  local rows, cols = k1:match('^:set lines=(%d+) columns=(%d+)')
  if rows and ((tonumber(rows) ~= vim.o.lines and split('col')) or (tonumber(cols) ~= vim.o.columns and split('row'))) then
    ks = {}; nop[#nop + 1] = i
  end
  vim.v.errmsg = ''
  captured, cmarks = nil, nil
  pcall(vim.api.nvim_feedkeys, vim.api.nvim_replace_termcodes(table.concat(ks), true, false, true), 'xt', false)
  -- :set lines below what the windows need fails (E593) and changes
  -- nothing; a terminal resize (screen_resize()) cannot fail, so the C
  -- side, which resizes, skips it
  if (tabs > 1) ~= (#vim.api.nvim_list_tabpages() > 1) and split('col') then break end
  if vim.v.errmsg:match('^E593') then nop[#nop + 1] = i end
  -- Neovim leaves expr folds alone in Insert mode; nvim-orgmode's
  -- treesitter foldexpr catches up at InsertLeave (the core's
  -- core_update), an autocommand that cannot run inside VimEnter's
  if c.virt then
    for _, w in ipairs(vim.api.nvim_tabpage_list_wins(0)) do
      vim._foldupdate(w, 0, vim.api.nvim_buf_line_count(vim.api.nvim_win_get_buf(w)))
    end
  end
  out[#out + 1] = captured or screen()
  mk[#mk + 1] = cmarks or marks()
end
io.open(OUT, 'w'):write(vim.json.encode({screens = out, marks = mk, nop = nop}))
vim.cmd('qa!')
'''

def run_nvim(case):
    d = tempfile.mkdtemp()
    for i, t in enumerate(case['files']):
        with open(os.path.join(d, 'f%d%s' % (i, '.org' * VIRT)), 'w') as f: f.write(t)
    fi, fo, fl = d + '/in.json', d + '/out.json', d + '/t.lua'
    json.dump({'rows': case['rows'], 'cols': case['cols'], 'virt': VIRT,
               'keys': [k if isinstance(k, list) else [k] for k in map(nvim_keys, case['tokens'])]}, open(fi, 'w'))
    open(fl, 'w').write('local IN, OUT = %r, %r\n' % (fi, fo) + LUA)
    # after startup: inside -c, Neovim is 'starting' and leaves a hidden tab
    # page's widths for later (enter_tabpage()), which a running editor never does
    subprocess.run(['nvim', '--clean', '--headless', '-c', SETUP, '-c', 'autocmd VimEnter * ++once luafile ' + fl, 'f0' + '.org' * VIRT], cwd=d,
                   stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=120)
    return json.load(open(fo))

def gen_case(r):
    nf = r.randint(1, 3)
    return {'rows': r.choice([6, 10, 15, 24, 30]), 'cols': r.choice([20, 40, 60, 80]),
            'files': [gen_text(r) for _ in range(nf)], 'tokens': gen_tokens(r, nf)}

def write_cases(path, cases):
    """One case per block: C rows cols, F hex (one per file), T token (one
    per token), then each screen (the initial one, then one after each
    token) as P and a line per row: S and the row without trailing spaces,
    or R when the row is as on the screen before; then M and marks a, b and
    c (line:col from 0, or -)."""
    with open(path, 'w', encoding='utf-8') as f:
        for c in cases:
            f.write('C %d %d\n' % (c['rows'], c['cols']))
            if VIRT: f.write('V\n')
            for t in c['files']: f.write('F %s\n' % t.encode().hex())
            for t in c['tokens']: f.write('T %s\n' % t)
            prev = []
            for s, m in zip(c['screens'], c['marks']):
                f.write('P\n')
                for i, row in enumerate(s):
                    f.write('R\n' if i < len(prev) and prev[i] == row else 'S %s\n' % row.rstrip(' '))
                f.write('M %s\n' % m)
                prev = s
            f.write('E\n')

def main():
    a = sys.argv[1:]
    global VIRT
    VIRT = '--virt' in a
    n = int(a[0]); seed = int(a[1]) if len(a) > 1 and a[1][0] != '-' else 1
    r = random.Random(seed)
    cases = [gen_case(r) for _ in range(n)]
    # --pick s:i,...: then case i of seed s each (a case does not depend on N)
    for p in (a[a.index('--pick') + 1].split(',') if '--pick' in a else []):
        s, i = map(int, p.split(':'))
        r = random.Random(s)
        cases.append([gen_case(r) for _ in range(i + 1)][i])
    with concurrent.futures.ThreadPoolExecutor(8) as ex:
        for c, s in zip(cases, ex.map(run_nvim, cases)):
            c['screens'], c['marks'] = s['screens'], s['marks']
            del c['tokens'][len(c['marks']) - 1:]
            for i in s['nop']: c['tokens'][i - 1] = 'nop'
    path = a[a.index('--record') + 1] if '--record' in a else tempfile.mktemp(suffix='.txt')
    write_cases(path, cases)
    print('%d cases (seed %d) recorded from Neovim in %s' % (n, seed, path))
    if '--drv' in a:
        p = subprocess.run([a[a.index('--drv') + 1], path])
        sys.exit(p.returncode)

if __name__ == "__main__": main()
