#!/usr/bin/env python3
# requirements (design/FEATURES.md): F1.4 F1.9 F1.11 F2.1 F2.3 F2.4 F2.5
"""Differential test of the Vim keys against Neovim (DESIGN.md, Sources of truth).
usage: conform.py DRIVER N [seed] [--record FILE | --replay FILE]
Generates N random key sequences from the supported set on random text, runs
each in nvim --headless (FEATURES.md settings, swapfile off) and in DRIVER
(tests/conform_drv), and compares the lines and the cursor.  N/5 more mix
the left button's press, drag and release at random cells of Neovim's 80 x 24
screen into them (<LeftMouse:row,col>, <LeftDrag:..>, <LeftRelease:..>):
Neovim reads a mouse key's cell from mouse_row and mouse_col when it runs
it, so a <Cmd> that sets them (nvim_input_mouse's move) goes in right after
the mouse key before (where no operator is pending, which a <Cmd> would
end), and the multi-clicks are written as check_multiclick() counts them
with no time limit (<2-LeftMouse>); the driver's clicks all come within
'mousetime'.  --record also
saves the cases with Neovim's results, so `make test` can replay them without
Neovim (--replay).  Exit 1 on any difference.

tests/conform-known.json lists known differences: each entry has a "why",
a "keys" regex (and optionally a "text" regex) matched against a case's
keys as typed (''.join) and its text, and an "example" case.  A live case
that differs and matches an entry counts as known, not as a failure; every
example must still differ from Neovim and match its own entry, so a fixed
difference fails the run until its entry is removed.  A driver that
crashes or fails is never a known difference.  --record keeps only
the cases that match Neovim; --replay takes no known differences."""
import json, os, random, re, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor

# 2-, 3- and 4-byte characters: Neovim's utf_class() calls é, λ, ა and 𐐀
# word characters and ∀ and 𝓝 (Lean) punctuation; 'iskeyword' takes µ (its
# '@'), and × and ÷ but in Racket.  No comment leaders at the start of a
# line here ('comments' changes J with 'formatoptions' j); RKT_WORDS has
# them.
WORDS = ['foo', 'bar_1', 'x', '(', ').', ',', 'é', 'λx', 'ა', '𐐀x', '--', '', '∀', 'x𝓝', '0x1f', '-3', '7',
         '"a b"', "'c'", '{', '}', '[y]', '<z>', 'Foo.', 'ẞß', 'µ×÷',
         'x\u0300\u0301', 'e\u0301a', '\U0001F1F3\U0001F1F1', '\U0001F469\u200D\U0001F4BB', '\u0301']
# the last five are grapheme clusters: combining marks, a flag, a ZWJ
# sequence, and a mark with nothing to combine with
# the characters f, t, r and the text objects look for
CHARS = list('ox(). ,"\'{}[]-é') + ['λ', '∀', '𝓝']
INS = list('abc xy,.(0^') + ['é', 'ა', '𐐀', '∀', '<CR>', '<CR>', '<BS>', '<BS>', '<Tab>', '  ',
      '<Del>', '<C-w>', '<C-u>', '<C-t>', '<C-d>', '<Left>', '<Right>', '<Up>', '<Down>']
REGS = ['a', 'b', 'A', '"', '0', '1', '2', '-', '_']
MOTIONS = ['h', 'j', 'k', 'l', '0', '^', '$', 'w', 'b', 'e', 'W', 'B', 'E', 'ge', 'gE', 'gg', 'go', 'G', '|',
           '_', '+', '-', '<CR>', '<BS>', ' ', 'gj', 'gk', 'g_', '(', ')', '{', '}', '[[', ']]', '[]', '][',
           '[(', '[{', '])', ']}', ';', ',', '%']
FIND = ['f', 'F', 't', 'T']
OBJECTS = [a + o for a in 'ia' for o in 'wWsp([{<b)B"\'`']
OPS = ['d', 'c', 'y', '<', '>', 'g~', 'gu', 'gU', 'gq']
# Normal-mode Y is Neovim's default map to y$; after a beep Neovim drops the
# next mapped key (as for go), so it is sent as y$ (recorded traces keep Y)
SIMPLE = ['x', 'X', 'D', 'C', 's', 'S', 'y$', 'J', 'gJ', '~', 'p', 'P', 'gp', 'gP', 'u', '<C-r>', '.', '.',
          '<C-a>', '<C-x>', 'dd', 'cc', 'yy', '>>', '<<', 'g~~', 'guu', 'gUU', 'gqq', 'gv', '<Del>']
VOPS = ['d', 'c', 'y', '<', '>', '~', 'u', 'U', 'J', 'gJ', 'I', 'A', 'p', 'P', 'x', 'X', 'D', 'C', 'S', 'Y',
        'R', 's', '<C-a>', '<C-x>', 'g<C-a>', 'o', 'O', '$', 'gv', '<Esc>', 'r', 'gq']
NORM = MOTIONS + SIMPLE   # the keys whose count is generated
# A quarter of the cases are a Racket file (.rkt): Neovim's ftplugin and
# indent/racket.vim give it 'lisp' (Enter, o, O, cc, = indent by
# get_lisp_indent(), % skips ; comments and #\( characters) and its
# 'iskeyword', 'comments' with 'formatoptions' r (Enter) and j (J and gJ
# only).  Raw strings, character literals, tabs and a control character
# reach skip_string() and the indent's cell counts (PR 199's review).  No
# gq, which there runs 'formatprg' raco fmt (not built).
RKT_WORDS = ['(define', '(let', '((x', '(λ', '(for/list', '(if', '(cond', '[(=', '(f', 'x', 'foo-bar', 'a->b',
             '(', ')', '[', ']', '))', '"a b"', '"(x"', '"\\"', '#\\(', '#\\)', '#\\[', "'(1", '#:key', '; c (',
             '; ]', ';', ';;', ';;; d', ';;;;;', '"a;b"', "';'", "'c'", 'R"x(', ')x"', '#|', '|#', '#;', '\t', 'a\tb', '\x01', '日本', '(日本', 'é(', '"', '#\\;', '\\', '#t', '42', 'é', 'λ', '|a', "#'f", '`(,x', '{', '}', 'x\\(', 'µ×÷']
RKT = False   # the case being generated is a Racket one
CODES = {'<Esc>': 27, '<CR>': 13, '<BS>': 127, '<Tab>': 9, '<C-r>': 18, '<C-w>': 23, '<C-u>': 21,
         '<C-t>': 20, '<C-d>': 4, '<C-o>': 15, '<C-a>': 1, '<C-x>': 24, '<C-v>': 22, '<C-p>': 16,
         '<Up>': 0x110000, '<Down>': 0x110001, '<Left>': 0x110002, '<Right>': 0x110003, '<Del>': 0x110009}

def gen_text(r):
    lines = []
    for _ in range(r.randint(0, 6)):
        ind = r.choice(['', '', '    ', '  ', '\t'])
        w = [r.choice(RKT_WORDS if RKT else WORDS) for _ in range(r.randint(0, 5))]
        lines.append(ind + ' '.join(w))
    return '\n'.join(lines) + ('\n' if lines and r.random() < .8 else '')

def count(r, keys):
    x = r.random()
    if x < .25:   # never followed by 0, which would extend it
        keys.append(str(r.randint(1, 4)))
    elif x < .27:   # two digits, typed one by one (fuzz_keys keeps counts to one)
        keys += list(str(r.randint(10, 19)))

def motion(r, keys, objects=True):
    # text objects only after an operator or in Visual mode: in Normal
    # mode "i(" is an insert left open
    x = r.random()
    if x < .12: keys += [r.choice(FIND), r.choice(CHARS)]
    elif objects and x < .27: keys.append(r.choice(OBJECTS))
    else: keys.append(r.choice(MOTIONS))

def insert(r, keys, cmd=True, sure=True):
    if cmd:
        keys.append(r.choice(['i', 'a', 'I', 'A', 'o', 'O', 'gI', 'R', 's', 'S', 'C']))
        # 3S and 3C fail past the last line
        if keys[-1] in ('S', 'C') and len(keys) > 1 and keys[-2].isdigit(): sure = False
    for _ in range(r.randint(0, 5)):
        x = r.random()
        if x < .06: keys += ['<C-r>', r.choice(['a', '"', '0', '-', '.'])]
        # CTRL-O only where the insert surely started: after a failed
        # motion its keys reach Normal mode, where CTRL-O is the jump list,
        # not built yet (src/keys/README)
        elif x < .1 and sure: keys += ['<C-o>', r.choice(['l', 'h', '$', '0', 'w', 'x', 'dd', 'p', 'u'])]
        else: keys.append(r.choice(INS + (['(', ')', '[', ']', '"', ' ; c', ';', ';; ', '<CR>', '<CR>', '<CR>', '<C-u>', '<Tab>'] if RKT else [])))
    keys.append('<Esc>')

def command(r, keys, depth=0):
    x = r.random()
    if x < .22:
        count(r, keys)
        insert(r, keys)
    elif x < .45:
        count(r, keys)
        motion(r, keys, False)
    elif x < .65:
        if r.random() < .2: keys += ['"', r.choice(REGS)]
        count(r, keys)
        op = r.choice([o for o in OPS if o != 'gq'] + ['=', '='] if RKT else OPS)
        keys.append(op)
        count(r, keys)
        if r.random() < .1: keys.append(r.choice(['v', 'V']))
        motion(r, keys)
        if op == 'c': insert(r, keys, False, False)
    elif x < .8:
        if r.random() < .15: keys += ['"', r.choice(REGS)]
        count(r, keys)
        k = r.choice([o for o in SIMPLE if o != 'gqq'] + ['==', '==', 'J', 'J', 'o', 'O', '%', 'cc'] if RKT else SIMPLE)
        keys.append(k)
        if k in ('C', 's', 'S', 'cc'): insert(r, keys, False, len(keys) < 2 or not keys[-2].isdigit())
    elif x < .9:
        keys.append(r.choice(['v', 'V', '<C-v>']))
        for _ in range(r.randint(0, 3)):
            count(r, keys)
            motion(r, keys)
        if r.random() < .15: keys += ['"', r.choice(REGS)]
        count(r, keys)
        op = r.choice([o for o in VOPS if o != 'gq'] + ['='] if RKT else VOPS)
        keys.append(op)
        if op == 'r': keys.append(r.choice(CHARS + ['<CR>']))
        if op in ('c', 'I', 'A', 's', 'S', 'C', 'R'): insert(r, keys, False)
        # these keep Visual mode, where @ and Q need :normal (not built)
        if op in ('o', 'O', '$', 'gv'): keys.append('<Esc>')
    elif x < .94:
        count(r, keys)
        keys += ['r', r.choice(CHARS + ['<CR>', '<Tab>'])]
    elif depth == 0 and x < .98:
        # a macro: recorded into q or w (appended with Q or W), never
        # running a register while recording, so nothing recurses
        reg = r.choice('qwQW')
        keys += ['q', reg]
        for _ in range(r.randint(1, 3)): command(r, keys, 1)
        keys.append('q')
    elif depth == 0:
        # not from the Visual mode gv left: Visual @ and Q need :normal
        if keys and keys[-1] == 'gv': keys.append('<Esc>')
        count(r, keys)
        keys += r.choice([['@', 'q'], ['@', 'w'], ['@', '@'], ['Q']])
    else:
        count(r, keys)
        motion(r, keys, False)

# The mouse: clicks, multi-clicks (the same cell again), drags and their
# release, with an operator before a click, Visual operators after a drag
# and clicks in Insert mode; on longer texts, so a drag past the window's
# top or bottom row scrolls, in one window or two (CTRL-W s, v).  A press
# misses the status lines, the separator and the command line below them
# (Neovim's on 80 x 24: rows 22 and 23, 10 after CTRL-W s, column 39
# after CTRL-W v), since dragging them to resize a window is not built; a
# drag goes anywhere.
MOUSE = ['<LeftMouse:%d,%d>', '<LeftDrag:%d,%d>', '<LeftRelease:%d,%d>']
# The wheel ('mousescroll' ver:3,hor:6) scrolls the window under it, a
# press or not, so it goes anywhere: down and sideways more than back, so a
# long text and line get scrolled through; with an operator before it, and
# in Insert mode.  Its cases also compare each window's view and cursor.
WHEEL = ['<ScrollWheel%s:%%d,%%d>' % d for d in ('Up', 'Down', 'Left', 'Right')]
def wheel(r, keys):
    p = cell(r)
    for _ in range(r.randint(1, 6)):
        if r.random() < .2: p = cell(r)
        keys.append(r.choice(WHEEL + WHEEL[1::2]) % p)
def cell(r, split=None):
    while True:
        p = (r.choice([0, 0, 21, 22, 23, r.randint(0, 23), r.randint(0, 23)]),
             r.choice([0, 79, r.randint(0, 79), r.randint(0, 20), r.randint(0, 20)]))
        if split is None or not (p[0] >= 22 or (split == 's' and p[0] == 10) or (split == 'v' and p[1] == 39)):
            return p

def gesture(r, keys, split):
    x, p = r.random(), cell(r, split)
    if x < .25: keys += [MOUSE[0] % p, MOUSE[2] % p]
    elif x < .8:
        if x < .4:
            for _ in range(r.randint(2, 4)): keys += [MOUSE[0] % p, MOUSE[2] % p]
        else:
            if r.random() < .3: keys += [MOUSE[0] % p, MOUSE[2] % p]   # a multi-click drag
            keys.append(MOUSE[0] % p)
            for _ in range(r.randint(1, 5)):
                p = cell(r)
                keys.append(MOUSE[1] % p)
            if r.random() < .9: keys.append(MOUSE[2] % p)
        if r.random() < .6: keys.append(r.choice(VOPS[:12] + ['y', 'y', 'd']))
        if keys[-1] in ('c', 'I', 'A'): insert(r, keys, False)
    elif x < .9:
        keys += [r.choice(['d', 'y', 'c', 'gU']), MOUSE[0] % p, MOUSE[2] % p]
        if keys[-3] == 'c': insert(r, keys, False)
    elif x < .96:
        keys += [r.choice(['i', 'a', 'o']), r.choice(INS), MOUSE[0] % p]
        if r.random() < .5: keys.append(MOUSE[1] % cell(r))
        keys += [MOUSE[2] % p, r.choice(INS), '<Esc>']
    else:
        keys += [r.choice(['i', 'a', 'o']), r.choice(INS)]
        wheel(r, keys)
        keys += [r.choice(INS), '<Esc>']

def gen_mouse(r):
    lines = []
    for _ in range(r.randint(1, 60)):
        lines.append(r.choice(['', '    ', '\t']) + ' '.join(r.choice(WORDS) for _ in range(r.randint(0, 8))))
    for _ in range(r.randint(0, 3)):   # lines wider than the window, to scroll sideways
        lines.insert(r.randint(0, len(lines)), ' '.join(r.choice(WORDS) for _ in range(r.randint(20, 60))))
    split = r.choice(['s', 'v']) if r.random() < .3 else ''
    keys = ['<C-w>' + split] if split else []
    for _ in range(r.randint(1, 8)):
        x = r.random()
        if x < .15:
            op = r.choice(['d', 'y', 'c', '<', 'gU', 'v', 'V', '<C-v>']) if r.random() < .3 else ''
            if op: keys.append(op)
            wheel(r, keys)
            if op == 'c': insert(r, keys, False)
        elif x < .6: gesture(r, keys, split)
        else:   # command() writes Normal mode's keys: a gesture's Visual mode ends first
            keys.append('<Esc>')
            command(r, keys, 1)
    # go is Davy's gg (FEATURES.md), which Neovim gets as gg
    return {'text': '\n'.join(lines) + '\n', 'keys': ['gg' if k == 'go' else k for k in keys]}

# One line between windows dragged, once a press: a second drag of the same
# press differs on purpose (core_drag() starts from the sizes at the press,
# Neovim from the last drag's, so what was squeezed stays so), and the last
# status line stays where Neovim would raise 'cmdheight'.  80 x 24, up to
# four windows along one axis, whose lines gen_line knows where to find.
def gen_line(r):
    how, n = r.choice('sv'), r.randint(1, 3)
    keys = ['<C-w>' + how] * n
    lines = {('s', 1): [10], ('s', 2): [6, 14], ('s', 3): [4, 10, 16],
             ('v', 1): [39], ('v', 2): [26, 53], ('v', 3): [19, 39, 59]}[how, n]
    p = r.choice(lines)
    q = r.choice([x for x in range(24 if how == 's' else 80) if x != p])   # no backend sends a drag within a cell
    o = r.randint(0, 20)
    at = (lambda x: (x, o)) if how == 's' else (lambda x: (o, x))
    keys += [MOUSE[0] % at(p), MOUSE[1] % at(q), MOUSE[2] % at(q)]
    if r.random() < .5: keys += ['<C-w>' + r.choice('wx=+-<>'), 'x']
    return {'text': ''.join('%d x\n' % i for i in range(60)), 'keys': keys}

def gen_case(r):
    global RKT
    RKT = r.random() < .25
    c = {'text': gen_text(r), 'keys': gen_keys(r)}
    if RKT: c['ext'] = '.rkt'
    RKT = False
    return c

def gen_keys(r):
    keys = []
    for _ in range(r.randint(1, 14)):
        command(r, keys)
    return keys

LUA = r'''
local cases = vim.json.decode(io.open(IN):read('*a'))
local out = {}
-- each case opens its text as a file, as the editor does (an empty file is
-- then ML_EMPTY, which nvim_buf_set_lines would not give)
-- (a new file each time: rewriting one would raise W11)
for i, c in ipairs(cases) do
  local F = OUT .. '.' .. i .. (c.ext or '')
  local f = io.open(F, 'wb')
  f:write(c.text)
  f:close()
  local old = vim.api.nvim_get_current_buf()
  vim.cmd('silent edit! ' .. vim.fn.fnameescape(F))
  os.remove(F)
  local b = vim.api.nvim_get_current_buf()
  -- an empty unnamed buffer is reused by :edit
  if old ~= b then vim.api.nvim_buf_delete(old, {force = true}) end
  vim.api.nvim_win_set_cursor(0, {1, 0})   -- :edit puts it on the first non-blank
  -- go is gg (Davy, FEATURES.md): sent as gg, since after a beep Neovim
  -- drops the next mapped key, which a map would make go
  local ks = table.concat(vim.tbl_map(function(k) return k == '<' and '<lt>' or k == 'go' and 'gg' or k end, c.keys))
  -- the core always shows numbers; with the mouse they place the cells
  local mouse = c.feed ~= nil and c.feed ~= vim.NIL
  vim.wo.number, vim.wo.relativenumber = mouse, mouse
  -- a window is found under the mouse only once the screen is drawn
  -- (mouse_find_win()), as it is before a person clicks
  if mouse then vim.cmd('redraw!') end
  -- a person sees the screen drawn after each command, the core's model
  -- (normal_check()); feedkeys()'s 'x' draws nothing, so each key draws
  -- first, which also sets the w_botline a scroll uses; nvim__redraw, as
  -- :redraw would clear KeyTyped (measured: c in Visual mode begun from
  -- Insert mode then went back to Insert mode, as a key from a mapping)
  local ns = mouse and vim.on_key(function() vim.api.nvim__redraw({flush = true}) end)
  vim.api.nvim_feedkeys(vim.api.nvim_replace_termcodes(mouse and c.feed or ks, true, true, true), 'xt', false)
  if ns then vim.on_key(nil, ns) end
  local cur = vim.api.nvim_win_get_cursor(0)
  out[#out + 1] = {lines = vim.api.nvim_buf_get_lines(b, 0, -1, false), cursor = cur}
  -- the windows' sizes where a line between them may have been dragged
  local ws = vim.api.nvim_tabpage_list_wins(0)
  if mouse and #ws > 1 then
    out[#out].size = vim.tbl_map(function(w) return {vim.api.nvim_win_get_height(w), vim.api.nvim_win_get_width(w)} end, ws)
  end
  -- a wheel case: each window's first line, leftcol and cursor, as drawn
  if mouse and c.feed:find('ScrollWheel') then
    vim.api.nvim__redraw({flush = true})
    out[#out].view = vim.tbl_map(function(w)
      -- not winsaveview() through nvim_win_call(), whose check_cursor()
      -- would move another window's cursor (win_execute_before())
      local i, c = vim.fn.getwininfo(w)[1], vim.api.nvim_win_get_cursor(w)
      return {i.topline, i.leftcol, c[1], c[2]}
    end, ws)
  end
end
io.open(OUT, 'w'):write(vim.json.encode(out))
vim.cmd('qa!')
'''
SETUP = ('set noswapfile nomore expandtab shiftwidth=4 softtabstop=4 autoindent smarttab '
         'nostartofline backspace=indent,eol,start tabstop=8 virtualedit=block nowrap shortmess+=I'
         ' splitbelow splitright'
         ' scrolloff=6')   # FEATURES.md's scrolloff, which the core keeps

MOUSE_KEY = re.compile(r'<(LeftMouse|LeftDrag|LeftRelease|ScrollWheelUp|ScrollWheelDown|ScrollWheelLeft|ScrollWheelRight):(\d+),(\d+)>$')

MOUSE_NAMES = ['LeftMouse', 'LeftDrag', 'LeftRelease', 'ScrollWheelUp', 'ScrollWheelDown', 'ScrollWheelLeft', 'ScrollWheelRight']

def mouse_feed(keys):
    if not any(MOUSE_KEY.match(k) for k in keys): return None
    out, at, last, n = [], 0, None, 0
    while keys[0].startswith('<C-w>'):   # a window's offset on the screen is set when it is drawn (win_grid_alloc())
        out, keys = out + [keys[0], '<Cmd>redraw<CR>'], keys[1:]
        at = len(out)
    for k in keys:
        m = MOUSE_KEY.match(k)
        if not m:
            out.append('<lt>' if k == '<' else k)
            continue
        p = (int(m[2]), int(m[3]))
        out.insert(at, '<Cmd>lua vim.api.nvim_input_mouse("move", "", "", 0, %d, %d)<CR>' % p)
        if m[1].startswith('Scroll'):   # no click count: the wheel is no click (check_multiclick())
            out.append('<%s>' % m[1])
            at = len(out)
            continue
        if m[1] == 'LeftMouse': n = n + 1 if p == last and n != 4 else 1
        last = p
        # drags and releases keep the count.  do_mouse() reads the key after
        # a drag, to merge drags, and puts it back: an <Ignore> with the
        # count is that key, as no key follows at once from a person, so
        # the drag keeps its count and no key is lost when feedkeys()'s
        # 'x' stops at the put-back one
        c = '%d-' % n if n > 1 else ''
        out.append('<%s%s>' % (c, m[1]) + ('<%sIgnore>' % c if m[1] == 'LeftDrag' else ''))
        at = len(out)
    return ''.join(out)

def nvim1(cases):
  with tempfile.TemporaryDirectory() as d:   # one per case: 2,000 a run
    fi, fo, fl = d + '/in.json', d + '/out.json', d + '/t.lua'
    json.dump(cases, open(fi, 'w'))
    open(fl, 'w').write('local IN, OUT = %r, %r\n' % (fi, fo) + LUA)
    # % is Neovim's built-in one: the matchit plugin is not copied (FEATURES.md)
    subprocess.run(['nvim', '--clean', '--headless', '--cmd', 'let g:loaded_matchit=1', '-c', SETUP, '-c', 'luafile ' + fl],
                   stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=600)
    # Neovim can split a character (Visual A on a one-character multibyte
    # selection writes inside it); keep its bytes so the case shows as a
    # difference instead of stopping the run
    return json.load(open(fo, errors='surrogateescape'))

# Each case gets a fresh Neovim, as it gets a fresh driver: registers, the
# redo buffer, the last insert and the last f/t are global in Neovim.
def nvim(cases):
    with ThreadPoolExecutor(os.cpu_count()) as x:
        return [w for r in x.map(lambda c: nvim1([dict(c, feed=mouse_feed(c['keys']))]), cases) for w in r]

def code(t):
    m = MOUSE_KEY.match(t)
    if m:   # conform_drv.c packs it with key_mouse()
        return '%d %s %s' % (-1 - MOUSE_NAMES.index(m[1]), m[2], m[3])
    return str(CODES[t]) if t in CODES else str(ord(t))

def ours(drv, c):
    with tempfile.NamedTemporaryFile('w', suffix=c.get('ext', '.txt'), delete=False) as f:
        f.write(c['text'])
    keys = ' '.join(code(t) for k in c['keys'] for t in re.findall('<[^<>]+>|.', k))
    try: p = subprocess.run([drv, f.name], input=keys.encode(), capture_output=True, timeout=20)
    except subprocess.TimeoutExpired: return {'error': 'timeout after 20 s'}   # a hang differs too
    finally: os.unlink(f.name)
    # a split character must show as a difference, not stop the run
    if p.returncode: return {'error': p.returncode, 'stderr': p.stderr[-2000:].decode(errors='backslashreplace')}
    return json.loads(p.stdout.decode(errors='surrogateescape'))

def known_rule(known, c):
    ks = ''.join(c['keys'])
    for k in known:
        if re.search(k['keys'], ks) and re.search(k.get('text', ''), c['text']):
            return k
    return None

def same(g, w):
    # (cases recorded before lines could be dragged have no size)
    return g.get('lines') == w['lines'] and g.get('cursor') == w['cursor'] and g.get('view') == w.get('view') and w.get('size') in (None, g.get('size'))

def main():
    a = sys.argv[1:]
    drv, mode, path = a[0], None, None
    if '--record' in a: mode, path = 'record', a[a.index('--record') + 1]
    if '--replay' in a: mode, path = 'replay', a[a.index('--replay') + 1]
    seed = None
    kp = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'tests', 'conform-known.json')
    known = json.load(open(kp)) if mode != 'replay' and os.path.exists(kp) else []
    if mode == 'replay':
        cases = json.load(open(path))
        want, kwant = [c.pop('nvim') for c in cases], []
    else:
        n, seed = int(a[1]), int(a[2]) if len(a) > 2 and a[2][0] != '-' else 1
        r = random.Random(seed)
        cases = [gen_case(r) for _ in range(n)]
        rm = random.Random(seed * 7919 + 1)   # its own stream: the cases above stay as they were
        cases += [gen_mouse(rm) for _ in range(n // 5)]
        rl = random.Random(seed * 7919 + 4)   # +2 and +3: gen_macro and gen_code
        cases += [gen_line(rl) for _ in range(n // 10)]
        n = len(cases)
        want = nvim(cases + [k['example'] for k in known])
        want, kwant = want[:n], want[n:]
    bad = nknown = 0
    with ThreadPoolExecutor(os.cpu_count()) as x:
        got = list(x.map(lambda c: ours(drv, c), cases + [k['example'] for k in known]))
    got, kgot = got[:len(cases)], got[len(cases):]
    for k, w, g in zip(known, kwant, kgot):
        if known_rule([k], k['example']) is not k or same(g, w) or 'error' in g:
            bad += 1
            print('KNOWN ENTRY STALE (its example now matches Neovim, not its rule, or the driver failed): %s' % k['why'])
    keep = []
    for c, w, g in zip(cases, want, got):
        if same(g, w):
            keep.append(dict(c, nvim=w))
        elif 'error' not in g and known_rule(known, c):
            nknown += 1
        else:
            bad += 1
            if bad <= 5:
                print('DIFF text=%s keys=%s\n  nvim  %r %r %r\n  ours  %r %r %r' % (
                    json.dumps(c['text'], ensure_ascii=False), json.dumps(c['keys'], ensure_ascii=False), w['lines'], w['cursor'], w.get('view'),
                    g.get('lines'), g.get('cursor') or g, g.get('view')))
    split = sum(1 for w in want if any('\udc80' <= ch <= '\udcff' for l in w['lines'] for ch in l))
    print('%d sequences%s: %d differ from Neovim%s%s' % (len(cases), '' if seed is None else ' (seed %d)' % seed, bad,
          ' (%d where Neovim wrote a split character)' % split if split else '',
          ', %d more are known differences (tests/conform-known.json)' % nknown if nknown else ''))
    if mode == 'record':
        json.dump(keep, open(path, 'w'), ensure_ascii=False, indent=0)
    sys.exit(1 if bad else 0)

main()
