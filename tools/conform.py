#!/usr/bin/env python3
# requirements (design/FEATURES.md): F1.4 F1.9 F1.11 F2.1 F2.3 F2.4 F2.5 F2.6
"""Differential test of the Vim keys against Neovim (DESIGN.md, Sources of truth).
usage: conform.py DRIVER N [seed] [--mc] [--record FILE | --replay FILE]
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
'mousetime'.  Another
N/5 paste text (gen_paste()).  --record also
saves the cases with Neovim's results, so `make test` can replay them without
Neovim (--replay).  Exit 1 on any difference.

tests/conform-known.json lists known differences: each entry has a "why",
a "keys" regex (and optionally a "text" regex) matched against a case's
keys as typed (''.join) and its text, and an "example" case; with "split" 1
it holds only where Neovim wrote a part of a character, as its example
must, and no other's may.  A live case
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
# line here ('comments' changes J with 'formatoptions' j); RKT_WORDS and
# GO_WORDS have them.
WORDS = ['foo', 'bar_1', 'x', '(', ').', ',', 'é', 'λx', 'ა', '𐐀x', '--', '', '∀', 'x𝓝', '0x1f', '-3', '7',
         '"a b"', "'c'", '{', '}', '[y]', '<z>', 'Foo.', 'ẞß', 'µ×÷',
         'x\u0300\u0301', 'e\u0301a', '\U0001F1F3\U0001F1F1', '\U0001F469\u200D\U0001F4BB', '\u0301']
# the last five are grapheme clusters: combining marks, a flag, a ZWJ
# sequence, and a mark with nothing to combine with
# the characters f, t, r and the text objects look for
CHARS = list('ox(). ,"\'{}[]-é') + ['λ', '∀', '𝓝']
INS = list('abc xy,.(0^') + ['é', 'ა', '𐐀', '∀', '<CR>', '<CR>', '<BS>', '<BS>', '<Tab>', '  ',
      '<Del>', '<C-w>', '<C-u>', '<C-t>', '<C-d>', '<Left>', '<Right>', '<Up>', '<Down>', '<Home>', '<End>', '<PageUp>', '<PageDown>']
REGS = ['a', 'b', 'A', '"', '0', '1', '2', '-', '_']
MOTIONS = ['h', 'j', 'k', 'l', '0', '^', '$', 'w', 'b', 'e', 'W', 'B', 'E', 'ge', 'gE', 'gg', 'go', 'G', '|',
           '_', '+', '-', '<CR>', '<BS>', ' ', 'gj', 'gk', 'g_', '(', ')', '{', '}', '[[', ']]', '[]', '][',
           '[(', '[{', '])', ']}', ';', ',', '%', '<Home>', '<End>']
FIND = ['f', 'F', 't', 'T']
OBJECTS = [a + o for a in 'ia' for o in 'wWsp([{<b)B"\'`'] + ['gn', 'gN']
OPS = ['d', 'c', 'y', '<', '>', 'g~', 'gu', 'gU', 'gq']
# Normal-mode Y is Neovim's default map to y$; after a beep Neovim drops the
# next mapped key (as for go), so it is sent as y$ (recorded traces keep Y)
SIMPLE = ['x', 'X', 'D', 'C', 's', 'S', 'y$', 'J', 'gJ', '~', 'p', 'P', 'gp', 'gP', 'u', '<C-r>', 'g-', 'g+', '.', '.',
          '<C-a>', '<C-x>', 'dd', 'cc', 'yy', '>>', '<<', 'g~~', 'guu', 'gUU', 'gqq', 'gv', '<Del>',
          'g;', 'g;', 'g,', ']p', '[p', ']P', 'gn', 'gN', '<PageUp>', '<PageDown>']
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
# n/10 more cases are a Go file, whose ftplugin and indent/go.vim give it
# real tabs ('shiftwidth' and 'softtabstop' 0), 'indentexpr' GoIndent with
# its 'indentkeys', and the leader // that J and gJ drop.  No gq either
# ('formatprg' gofmt).
GO_WORDS = ['func f() {', 'if x {', '} else {', 'else', '}', '{', ')', '(', 'f(', '})', 'case 1:', 'case', 'default:', 'default', 'switch x {',
            'x', 'y := 1', '// c', '//', '//x {', '"a//b"', 'l:', ':', '\t', 'a\tb', 'é(', '日本', '#', '[', ']', '`', ',', '"a b"', 'caseé:', '42', 'type T', 'typed', 'funcs']
LANG = {   # a language's words, and what is typed and what operates more often in it
    '.rkt': (RKT_WORDS, ['(', ')', '[', ']', '"', ' ; c', ';', ';; ', '<CR>', '<CR>', '<CR>', '<C-u>', '<Tab>']),
    '.go': (GO_WORDS, GO_WORDS + ['<CR>', '<CR>', '<CR>', '<CR>', '<Tab>', '<Tab>', '<BS>', '<C-u>'])}
EXT = ''   # the language of the case being generated
CODES = {'<Esc>': 27, '<CR>': 13, '<BS>': 127, '<Tab>': 9, '<C-r>': 18, '<C-w>': 23, '<C-u>': 21,
         '<C-t>': 20, '<C-d>': 4, '<C-o>': 15, '<C-a>': 1, '<C-l>': 12, '<C-x>': 24, '<C-v>': 22, '<C-q>': 17, '<C-p>': 16,
         '<Up>': 0x110000, '<Down>': 0x110001, '<Left>': 0x110002, '<Right>': 0x110003, '<Del>': 0x110009,
         '<Home>': 0x110016, '<End>': 0x110017, '<PageUp>': 0x110018, '<PageDown>': 0x110019,
         '<S-Tab>': 0x11000a}

def gen_text(r):
    lines = []
    for _ in range(r.randint(0, 6)):
        ind = r.choice(['', '', '    ', '  ', '\t'])
        w = [r.choice(LANG[EXT][0] if EXT else WORDS) for _ in range(r.randint(0, 5))]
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
    else:
        k = r.choice(MOTIONS)
        keys.append('^' if k == '0' and keys and keys[-1].isdigit() else k)   # 0 would extend the count

# typed text: with cursors, Neovim cascades the command that starts
# Insert mode at once and then the text as it is typed (mc_ins_*); until
# that is built the cascade replays the whole insert at <Esc>, which is the
# same for an insert of typed text, not for one that moves (arrows, CTRL-O),
# reads a register its cursor has its own of, or types nothing.  No
# spaces either: typed one by one, Neovim's <BS> after a space typed with
# 'softtabstop' takes only that space (inserted_space), the core's and
# feedkeys()'s back to the stop (hypothesis: a difference without cursors,
# measured on 2 cases, not the cascade's)
TYPED = [k for k in INS if k not in ('<Left>', '<Right>', '<Up>', '<Down>', ' ', '  ')]

def insert(r, keys, cmd=True, sure=True, typed=False):
    if cmd:
        keys.append(r.choice(['i', 'a', 'I', 'A', 'o', 'O', 'gI', 'gi', 'R', 's', 'S', 'C']))
        # 3S and 3C fail past the last line
        if typed and keys[-1] == 'gi': keys[-1] = 'i'
        if keys[-1] in ('S', 'C') and len(keys) > 1 and keys[-2].isdigit(): sure = False
    if typed:
        keys += [r.choice(TYPED) for _ in range(r.randint(1, 5))] + ['<Esc>']
        return
    for _ in range(r.randint(0, 5)):
        x = r.random()
        if x < .06: keys += ['<C-r>', r.choice(['a', '"', '0', '-', '.'])]
        # CTRL-O only where the insert surely started: after a failed
        # motion its keys reach Normal mode, where CTRL-O is the jump list,
        # not built yet (src/keys/README)
        elif x < .1 and sure: keys += ['<C-o>', r.choice(['l', 'h', '$', '0', 'w', 'x', 'dd', 'p', 'u'])]
        else: keys.append(r.choice(INS + (LANG[EXT][1] if EXT else [])))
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
        op = r.choice([o for o in OPS if o != 'gq'] + ['=', '='] if EXT else OPS)
        keys.append(op)
        count(r, keys)
        if r.random() < .1: keys.append(r.choice(['v', 'V']))
        motion(r, keys)
        if op == 'c': insert(r, keys, False, False)
    elif x < .8:
        if r.random() < .15: keys += ['"', r.choice(REGS)]
        count(r, keys)
        k = r.choice([o for o in SIMPLE if o != 'gqq'] + ['==', '==', 'J', 'J', 'o', 'O', '%', 'cc'] if EXT else SIMPLE)
        keys.append(k)
        if k in ('C', 's', 'S', 'cc'): insert(r, keys, False, len(keys) < 2 or not keys[-2].isdigit())
    elif x < .9:
        keys.append(r.choice(['v', 'V', '<C-v>']))
        for _ in range(r.randint(0, 3)):
            count(r, keys)
            motion(r, keys)
        if r.random() < .15: keys += ['"', r.choice(REGS)]
        count(r, keys)
        op = r.choice([o for o in VOPS if o != 'gq'] + ['='] if EXT else VOPS)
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
        # not from the Visual mode gv left: Visual @ needs :normal
        if keys and keys[-1] == 'gv': keys.append('<Esc>')
        count(r, keys)
        # Q replayed q here until Neovim 0.13 made it the multicursor toggle
        # (mc.c): @q in its place keeps the random stream of every seed
        keys += r.choice([['@', 'q'], ['@', 'w'], ['@', '@'], ['@', 'q']])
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

# Pastes (keys.h KEY_PASTE, one entry <PasteStart>text<PasteEnd>), literal
# text with what a typed key would act on: Esc, line breaks, Tab, CR, NUL's
# neighbours.  In Normal, Visual, Insert and Replace mode Neovim gets the
# same keys (paste_repeat()); its command line reads no such key, so there
# it gets what vim.paste() types: the first line, control characters after
# CTRL-V.
PASTE = ['a', 'foo', 'x y', 'dd', 'ggdG', ' ', '    ', '(', '0', '\n', '\n', '\n', '\n    ', '\t', '\x1b', '\r', '\r\n', 'é', 'À', 'ÀPE', '∀', '𝓝', 'e\u0301', '\x01', '\x16']
def paste(r): return '<PasteStart>' + ''.join(r.choice(PASTE) for _ in range(r.randint(0, 6))) + '<PasteEnd>'

def gen_paste(r):
    keys = []
    for _ in range(r.randint(1, 6)):
        x = r.random()
        if x < .3: keys.append(paste(r))
        elif x < .5:
            count(r, keys)
            keys.append(r.choice(['i', 'a', 'I', 'A', 'o', 'O', 'R', 'cw', 'cc']))
            for _ in range(r.randint(1, 4)): keys.append(paste(r) if r.random() < .5 else r.choice(INS))
            keys.append('<Esc>')
        elif x < .65:
            keys.append(r.choice(['v', 'V', '<C-v>']))
            for _ in range(r.randint(0, 3)): motion(r, keys)
            keys.append(paste(r))
        elif x < .75:   # the first line only; / and ? find it or say they do not
            keys += r.choice([[':', '<PasteStart>%d\nggdG<PasteEnd>' % r.randint(1, 6), '<CR>'],
                              ['/', '<PasteStart>%s\nx<PasteEnd>' % r.choice(['0x1f', 'x', 'é', '\t', 'Foo.', '(']), '<CR>']])
        elif x < .85:   # recorded, then run
            keys += ['q', 'q'] + r.choice([[], ['i'], ['A']]) + [paste(r), '<Esc>', 'q']
            count(r, keys)
            keys += ['@', 'q']
        elif x < .95:
            count(r, keys)
            keys.append(r.choice(['.', '.', 'u', '<C-r>', 'p', 'gp']))
        else: command(r, keys, 1)
        if r.random() < .15:   # the marks it left ('[ and '] need a change); not d, which waits for a motion if gv fails
            keys += r.choice([['gv'], ['v', '`' + r.choice('<>[]' if x < .3 else '<>')]]) + [r.choice(['x', 'r#', paste(r)])]
    return {'text': gen_text(r), 'keys': ['gg' if k == 'go' else k for k in keys]}

def nvim_keys(keys):
    out = []
    for i, k in enumerate(keys):
        if k.startswith('<Paste') and keys[i - 1] in (':', '/'):
            k = re.sub('([\0-\x1f])', '\x16\\1', k[12:-10].split('\n')[0])
        out.append(k.replace('\x16', '<C-v>').replace('<PasteStart>', '<t_PS>').replace('<PasteEnd>', '<t_PE>'))
    return out
# A macro that meets an error message (emsg()), which ends it as a beep does:
# recorded with the error or before the text that brings it, run with a count.
ERRS = ['/zz<CR>', '?zz<CR>', 'n', ':s/zz/y/<CR>', ':s/o/0/<CR>', '/foo<CR>', "'z", '`z', ':zz<CR>', '"zp', 'zo', ':99<CR>']
STEPS = ['dd', 'j', 'k', 'x', 'w', 'p', 'ox<Esc>', 'Iy<Esc>', '~', 'J', 'G', '0', 'i<S-Tab>x<Esc>']
def gen_macro(r):
    c = [r.choice(ERRS) if r.random() < .4 else r.choice(STEPS) for _ in range(r.randint(1, 5))]
    text = ''.join(' '.join(r.choice(WORDS) for _ in range(r.randint(1, 3))) + '\n' for _ in range(r.randint(1, 8)))
    return {'text': text, 'keys': ['q', 'q'] + c + ['q', r.choice('2345'), '@', 'q'] + r.choice([[], ['x'], ['.'], ['@', '@']])}

# CTRL-V's codes, ended by their length or by the next key, in Insert mode
# and after r (Normal and Visual), and CTRL-A and CTRL-X on numbers a selection cuts.  Not here: a NUL and a code past
# U+10FFFF, which a buffer of UTF-8 lines cannot hold, and $, after which
# Neovim's . adds to MAXCOL past an int and starts at column 0.
NUMS = ['7', '-3', '-12', '0', '99', 'a-1', 'x9', '0x1f', '-0xff', '007', '18446744073709551615', '-1x2', 'é-5', '0b101', '08']
CODE = ['065', '65', '300', 'x41', 'x4', 'XfF', 'x', 'o101', 'o8', 'o47', 'O7', 'u00e9', 'u41', 'U1f600g', 'U0001F600', 'u', 'u12345',
        '256', '003', '013', '127', '<Tab>', '<Esc>', 'é', '-']
def gen_code(r):
    x = r.random()
    if x < .25:
        keys = r.choice([[], ['w'], ['3'], ['v', 'l'], ['v', 'j'], ['V'], ['<C-v>', 'j', 'l']]) + ['r', r.choice(['<C-v>', '<C-v>', '<C-q>']), r.choice(CODE)]
        keys += ['l'] + r.choice([['x'], ['.'], ['j', '.'], ['u'], ['i', '<C-a>', '<Esc>']])
    elif x < .6:
        keys = [r.choice(['i', 'A', 'R', 'o', '3i', '2A'])]
        for _ in range(r.randint(1, 3)): keys += ['<C-v>', r.choice(CODE)] + r.choice([[], ['g'], ['1'], ['8'], [' '], ['<CR>']])
        keys += ['<Esc>'] + r.choice([[], ['.'], ['u'], ['2.']])
    else:
        keys = ['w'] * r.randint(0, 2) + [r.choice(['v', 'V', '<C-v>'])] + [r.choice('jjlew') for _ in range(r.randint(0, 4))]
        keys += r.choice([[], ['2'], ['15']]) + [r.choice(['<C-a>', '<C-x>', 'g<C-a>', 'g<C-x>'])] + r.choice([[], ['.'], ['gv', '<C-x>'], ['u']])
    return {'text': ''.join(' '.join(r.choice(NUMS) for _ in range(r.randint(1, 3))) + '\n' for _ in range(r.randint(1, 4))), 'keys': keys}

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
    o = r.randint(0, 20) + 40 * (how == 's')   # past the name, which moves the window (core_carry())
    at = (lambda x: (x, o)) if how == 's' else (lambda x: (o, x))
    keys += [MOUSE[0] % at(p), MOUSE[1] % at(q), MOUSE[2] % at(q)]
    if r.random() < .5: keys += ['<C-w>' + r.choice('wx=+-<>'), 'x']
    return {'text': ''.join('%d x\n' % i for i in range(60)), 'keys': keys}

# --mc: Neovim 0.13's multiple cursors (src/keys/mc.c), against the nvim in
# $NVIM (0.13): cursors placed, cleared, restored and jumped among, with
# commands that change the text, which then run at every cursor; the
# cursors are compared too; zq{motion} places them too.  Not built yet,
# so not sent: Visual mode at the cursors (so no v_zq: the cursors move
# with a Visual motion) and v_Q (its 'follow' mode),
# yanks and puts (each cursor's own registers), gi (its own '^), : and macros at the cursors,
# g- and g+ (they take the cursors back too: Q j Q j g- leaves none).
MC = ['Q', 'Q', 'Q', '1Q', '2Q', ']C', '[C', 'gQ', '<C-l>', 'zq', 'zq']
MC_SIMPLE = [k for k in SIMPLE if k not in ('y$', 'p', 'P', 'gp', 'gP', 'yy', 'gv', 'g-', 'g+', '.', ']p', '[p', ']P')]
def mc_command(r, keys):
    x = r.random()
    if x < .3:
        k = r.choice(MC)
        if k[0] in '[]' or k == 'zq': count(r, keys)
        keys.append(k)
        # zq{motion}: a cursor at each step of it, or each match of a search
        if k == 'zq' and r.random() < .3: keys.append(r.choice(['*', '#', 'g*', 'n', 'N', 'gn']))
        elif k == 'zq': count(r, keys), motion(r, keys, False)
    elif x < .55:
        count(r, keys)
        motion(r, keys, False)
    elif x < .7:
        count(r, keys)
        insert(r, keys, True, False, True)
    elif x < .85:
        count(r, keys)
        op = r.choice([o for o in OPS if o not in ('y', 'gq')])
        keys.append(op)
        motion(r, keys)
        if op == 'c': insert(r, keys, False, False, True)
    else:
        count(r, keys)
        k = r.choice(MC_SIMPLE)
        keys.append(k)
        if k in ('C', 's', 'S', 'cc'): insert(r, keys, False, False, True)

# Neovim's default maps of * and # in Visual mode, by themselves: the seeds
# chosen for the cases above would change.  Only motions that cannot fail:
# after a beep Neovim drops the next mapped key
def gen_star(r):
    at = lambda: r.choice([[], [str(r.randint(1, 4)), 'G'], [str(r.randint(1, 12)), '|'], [str(r.randint(1, 4)), 'G', str(r.randint(1, 12)), '|'], ['$']])
    keys = at() + [r.choice('vvV')] + at() + r.choice([[], ['o']])
    count(r, keys)
    keys.append(r.choice('*#'))
    keys += r.choice([[], ['n'], ['N'], ['d', 'w'], ['g', 'v', 'x'], ['i', 'x', '<Esc>', 'n']])
    # no character both with a mark and without: Neovim's NFA engine misses a
    # pattern whose first character comes again with a mark on it; nor two
    # cases of one letter that do not fold together there (src/keys/README)
    t = gen_text(r).replace('\u1e9e', '\u00df')
    bare = set(re.sub('.[\u0300\u0301]+', '', t).lower())
    return {'text': re.sub('(.)[\u0300\u0301]+', lambda m: m[0] if m[1].lower() not in bare else m[1], t), 'keys': keys}

def gen_mc(r):
    keys = []
    for _ in range(r.randint(2, 16)): mc_command(r, keys)
    # registers are each cursor's in Neovim (not built): nothing reads one
    # (MC_SIMPLE, TYPED)
    return {'text': gen_text(r), 'keys': keys, 'mc': 1}

def gen_case(r, ext=None):
    global EXT
    EXT = ext or ('.rkt' if r.random() < .25 else '')
    c = {'text': gen_text(r), 'keys': gen_keys(r)}
    if EXT: c['ext'] = EXT
    EXT = ''
    return c

def gen_keys(r):
    keys = ['/', r.choice(['o', 'x', 'fo*', '^', '\\s\\+', '$']), '<CR>'] if r.random() < .3 else []   # for gn
    for _ in range(r.randint(1, 14)):
        command(r, keys)
    # both sides end a half typed command with Esc (feedkeys()'s 'x',
    # conform_drv.c), but "b is a whole one to Neovim, so its block stays
    if len(keys) > 1 and keys[-2] == '"': keys.append('<Esc>')
    return keys

LUA = r'''
-- an error on the screen makes Neovim wait 1 to 4 s before it draws the mode
-- over it (os_delay(), from insert_enter() and normal_execute()); not when a
-- UI shows the messages (ext_messages), which sets 'cmdheight' to 0
vim.ui_attach(vim.api.nvim_create_namespace('conform'), {ext_messages = true}, function() end)
vim.o.cmdheight = 1
local cases = vim.json.decode(io.open(IN):read('*a'))
local out = {}
-- each case opens its text as a file, as the editor does (an empty file is
-- then ML_EMPTY, which nvim_buf_set_lines would not give)
-- (a new file each time: rewriting one would raise W11)
local function run(i)
  local c = cases[i]
  if not c then
    io.open(OUT, 'w'):write(vim.json.encode(out))
    return vim.cmd('qa!')
  end
  local F = OUT .. '.' .. i .. (c.ext or '')
  local f = io.open(F, 'wb')
  f:write(c.text)
  f:close()
  local old = vim.api.nvim_get_current_buf()
  -- keepalt: :edit reusing the empty buffer would make it its own
  -- alternate file, where `nvim file` has none (CTRL-W ^ then splits).
  -- No plant: since main's generator of train 81, 1 case of about
  -- 210,000 (seeds 1 to 119) reaches it, and a known entry covers it
  vim.cmd('silent keepalt edit! ' .. vim.fn.fnameescape(F))
  os.remove(F)
  local b = vim.api.nvim_get_current_buf()
  -- an empty unnamed buffer is reused by :edit
  if old ~= b then vim.api.nvim_buf_delete(old, {force = true}) end
  vim.api.nvim_win_set_cursor(0, {1, 0})   -- :edit puts it on the first non-blank
  vim.cmd('clearjumps')                    -- and left a jump, which a file named at the start has not
  -- a part of a character that Neovim writes: looked for at each change, as
  -- later keys may delete or replace it (iconv() writes ?? for a byte that is
  -- no character, and a typed ? as ?\0\0\0)
  local split
  vim.api.nvim_buf_attach(b, false, {on_lines = function(_, _, _, from, _, to)
    for _, l in ipairs(vim.api.nvim_buf_get_lines(b, from, to, false)) do
      split = split or vim.iconv(l, 'utf-8', 'ucs-4le'):find('??', 1, true)
    end
  end})
  -- go is gg (Davy, FEATURES.md): sent as gg, since after a beep Neovim
  -- drops the next mapped key, which a map would make go; Go's ]] [[ ][ []
  -- are its file type's maps, so a key that does nothing goes first
  local go = c.ext == '.go' and '<Ignore>' or ''
  local ks = table.concat(vim.tbl_map(function(k) return k == '<' and '<lt>' or k == 'go' and 'gg' or k:match('^[][][][]$') and go .. k or k end, c.keys))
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
  -- Insert mode then went back to Insert mode, as a key from a mapping).
  -- Not before the keys a count or . stuffs: no one sees a screen there
  local ns = mouse and vim.on_key(function(_, typed) if typed ~= '' then vim.api.nvim__redraw({flush = true}) end end)
  local function done()
    if ns then vim.on_key(nil, ns) end
    out[#out + 1] = {split = split, lines = vim.api.nvim_buf_get_lines(b, 0, -1, false), cursor = vim.api.nvim_win_get_cursor(0)}
    if c.layout then   -- tools/commands.py's
      vim.cmd('redraw')
      out[#out].layout = {vim.fn.line('w0'), vim.fn.winsaveview().leftcol, vim.fn.winnr('$'), vim.fn.winnr(), vim.fn.tabpagenr('$')}
    end
    local ws = vim.api.nvim_tabpage_list_wins(0)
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
    -- the windows' sizes where a line between them may have been dragged
    if mouse and #ws > 1 then
      out[#out].size = vim.tbl_map(function(w) return {vim.api.nvim_win_get_height(w), vim.api.nvim_win_get_width(w)} end, ws)
    end
    if c.mc then
      local mc = {}
      for _, m in ipairs(vim.api.nvim_buf_get_extmarks(b, vim.api.nvim_create_namespace('nvim.multicursor'), 0, -1, {})) do
        mc[#mc + 1] = {m[2] + 1, m[3]}
      end
      out[#out].mc = mc
      vim.api.nvim_buf_clear_namespace(b, vim.api.nvim_create_namespace('nvim.multicursor'), 0, -1)
    end
  end
  if not c.mc then
    vim.api.nvim_feedkeys(vim.api.nvim_replace_termcodes(mouse and c.feed or ks, true, true, true), 'xt', false)
    done()
  else
    -- cursors cascade at the end of a command typed at the main loop
    -- (atom_cmd_end()), which feedkeys()'s 'x' never reaches: the keys go
    -- in as typed ('t') for the main loop to run, all at once as the 'x'
    -- cases have them (no redraw between them: Insert mode's keys then
    -- work as there); the case ends out of Insert mode and pending
    -- commands, as feedkeys() leaves them: a libuv timer, which runs at
    -- every poll, also while a command waits for a character (F), when
    -- nothing scheduled runs
    -- CTRL-L's default mapping as typed keys: after a beep, a mapped key
    -- waiting in typeahead is dropped, as a typed one is not
    local cl = '<Cmd>nohlsearch<Bar>call nvim_buf_clear_namespace(0, nvim_create_namespace("nvim.multicursor"), 0, -1)<CR>'
    ks = table.concat(vim.tbl_map(function(k) return k == '<' and '<lt>' or k == 'go' and 'gg' or k == '<C-l>' and cl or k end, c.keys))
    vim.api.nvim_feedkeys(vim.api.nvim_replace_termcodes(ks, true, true, true), 't', false)
    local t, idle, asked, tries = vim.uv.new_timer(), 0, false, 0
    local function check()
      asked = false
      local m = vim.api.nvim_get_mode()
      if (m.mode == 'n' and not m.blocking) or tries > 5 then
        t:stop()
        t:close()
        done()
        return run(i + 1)
      end
      tries = tries + 1
      vim.api.nvim_input('<Esc>')
    end
    t:start(1, 2, function()
      if not asked then asked = true; vim.schedule(check) end
      idle = idle + 1
      if idle % 25 == 0 then tries = tries + 1; vim.api.nvim_input('<Esc>') end
    end)
    return
  end
  return run(i + 1)
end
run(1)
'''
SETUP = ('set noswapfile nomore expandtab shiftwidth=4 softtabstop=4 autoindent smarttab '
         'nostartofline backspace=indent,eol,start tabstop=8 virtualedit=block nowrap shortmess+=I'
         ' splitbelow splitright'
         ' ignorecase smartcase'   # for tools/commands.py; no random case searches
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
            # . runs its mouse key again at mouse_row and mouse_col
            # (nv_dot()), where the last mouse key was, since no terminal
            # tells Neovim where an idle pointer is ('mousemoveevent' off):
            # so the move goes after it.  A . typed in Insert mode then cuts
            # Neovim's typeahead batch (insertchar()), as no person's typing
            # is a batch: S . and two spaces then <BS> (2 in 40,000 cases)
            if k == '.': at = len(out)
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
    # matchparen's search scrolls a window as a side effect (a cursor put on a
    # bracket by a drag past the bottom); its colours are not compared here
    subprocess.run([os.environ.get('NVIM', 'nvim'), '--clean', '--headless', '--cmd', 'let g:loaded_matchit=1 | let g:loaded_matchparen=1', '-c', SETUP, '-c', 'luafile ' + fl],
                   stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=600)
    # Neovim 0.13 can crash with cursors (["A", "<CR>", "𐐀", "<Esc>", "Q",
    # "d", "iw", "b", "3", "cc", "."] on "\t--  [y]\n", measured): no
    # answer, so the case is not compared
    if not os.path.exists(fo): return [{'crashed': 1}]
    # Neovim can split a character (Visual A on a one-character multibyte
    # selection writes inside it); keep its bytes so the case shows as a
    # difference instead of stopping the run
    return json.load(open(fo, errors='surrogateescape'))

# Each case gets a fresh Neovim, as it gets a fresh driver: registers, the
# redo buffer, the last insert and the last f/t are global in Neovim.
def nvim(cases):
    with ThreadPoolExecutor(os.cpu_count()) as x:
        return [w for r in x.map(lambda c: nvim1([dict(c, keys=nvim_keys(c['keys']), feed=mouse_feed(c['keys']))]), cases) for w in r]

def code(t):
    m = MOUSE_KEY.match(t)
    if m:   # conform_drv.c packs it with key_mouse()
        return '%d %s %s' % (-1 - MOUSE_NAMES.index(m[1]), m[2], m[3])
    return str(CODES[t]) if t in CODES else str(ord(t))

def codes(k):
    if k.startswith('<Paste'):   # KEY_PASTE_START, KEY_PASTE + each byte, KEY_PASTE_END + the length
        b = k[12:-10].encode()
        return ' '.join(str((1 << 30) + x) for x in [256, *b, 257 + len(b)])
    return ' '.join(code(t) for t in re.findall('<[^<>]+>|.', k))

def ours(drv, c):
    with tempfile.NamedTemporaryFile('w', suffix=c.get('ext', '.txt'), delete=False) as f:
        f.write(c['text'])
    keys = ' '.join(codes(k) for k in c['keys'])
    # no gopls for each .go case: it is on PATH only in tools-env
    try: p = subprocess.run([drv, f.name], input=keys.encode(), capture_output=True, timeout=20, env=dict(os.environ, PATH='/usr/bin:/bin'))
    except subprocess.TimeoutExpired: return {'error': 'timeout after 20 s'}   # a hang differs too
    finally: os.unlink(f.name)
    # a split character must show as a difference, not stop the run
    if p.returncode: return {'error': p.returncode, 'stderr': p.stderr[-2000:].decode(errors='backslashreplace')}
    g = json.loads(p.stdout.decode(errors='surrogateescape'))
    g['mc'].sort()
    return g

def split(w): return 'split' in w   # Neovim wrote a part of a character

# a known entry with "crash" names a case where Neovim itself dies; any
# other case Neovim gives no answer to fails the run
def known_rule(known, c, crash=False, w={}):
    ks = ''.join(c['keys'])
    for k in known:
        if bool(k.get('crash')) == crash and re.search(k['keys'], ks) and re.search(k.get('text', ''), c['text']) and split(w) >= k.get('split', 0):
            return k
    return None

def same(g, w):
    # (cases recorded before lines could be dragged have no size)
    return g.get('lines') == w['lines'] and g.get('cursor') == w['cursor'] and g.get('view') == w.get('view') and g.get('mc') == w.get('mc', g.get('mc')) and w.get('size') in (None, g.get('size'))

def main():
    a = sys.argv[1:]
    drv, mode, path = a[0], None, None
    if '--record' in a: mode, path = 'record', a[a.index('--record') + 1]
    if '--replay' in a: mode, path = 'replay', a[a.index('--replay') + 1]
    seed = None
    mc = '--mc' in a
    kp = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'tests', 'conform-mc-known.json' if mc else 'conform-known.json')
    known = json.load(open(kp)) if mode != 'replay' and os.path.exists(kp) else []
    if mode == 'replay':
        cases = json.load(open(path))
        want, kwant = [c.pop('nvim') for c in cases], []
    else:
        n, seed = int(a[1]), int(a[2]) if len(a) > 2 and a[2][0] != '-' else 1
        r = random.Random(seed)
        cases = [(gen_mc if mc else gen_case)(r) for _ in range(n)]
        rm = random.Random(seed * 7919 + 1)   # its own stream: the cases above stay as they were
        if not mc:
            cases += [gen_mouse(rm) for _ in range(n // 5)]
            rm = random.Random(seed * 7919 + 2)
            cases += [gen_macro(rm) for _ in range(n // 5)]
            rm = random.Random(seed * 7919 + 3)
            cases += [gen_code(rm) for _ in range(n // 5)]
            rm = random.Random(seed * 7919 + 4)
            cases += [gen_line(rm) for _ in range(n // 10)]
            rm = random.Random(seed * 7919 + 5)
            cases += [gen_case(rm, '.go') for _ in range(n // 10)]
            rm = random.Random(seed * 7919 + 6)
            cases += [gen_paste(rm) for _ in range(n // 5)]
            rm = random.Random(seed * 7919 + 7)
            cases += [gen_star(rm) for _ in range(n // 10)]
        n = len(cases)
        want = nvim(cases + [k['example'] for k in known])
        want, kwant = want[:n], want[n:]
    bad = nknown = 0
    with ThreadPoolExecutor(os.cpu_count()) as x:
        got = list(x.map(lambda c: ours(drv, c), cases + [k['example'] for k in known]))
    got, kgot = got[:len(cases)], got[len(cases):]
    for k, w, g in zip(known, kwant, kgot):
        crash = bool(k.get('crash'))
        if known_rule([k], k['example'], crash, w) is not k or (k.get('split') and known_rule([k], k['example'])) or split(w) != ('split' in k) or crash != ('crashed' in w) or (not crash and (same(g, w) or 'error' in g)):
            bad += 1
            print('KNOWN ENTRY STALE (its example now matches Neovim, not its rule, or the driver failed): %s' % k['why'])
    keep, crashed, noans = [], 0, 0
    for c, w, g in zip(cases, want, got):
        if 'crashed' in w and known_rule(known, c, True):
            crashed += 1
        elif 'crashed' in w:
            bad, noans = bad + 1, noans + 1
            print('NEOVIM GAVE NO ANSWER text=%s keys=%s' % (json.dumps(c['text'], ensure_ascii=False), json.dumps(c['keys'], ensure_ascii=False)))
        elif same(g, w):
            keep.append(dict(c, nvim=w))
        elif 'error' not in g and known_rule(known, c, w=w):
            nknown += 1
        else:
            bad += 1
            if bad <= int(os.environ.get('SHOW', 5)):
                print('DIFF text=%s keys=%s%s\n  nvim  %r %r%s %r\n  ours  %r %r%s %r' % (
                    json.dumps(c['text'], ensure_ascii=False), json.dumps(c['keys'], ensure_ascii=False), ' ' + c['ext'] if 'ext' in c else '', w['lines'], w['cursor'],
                    ' %r' % w['mc'] if 'mc' in w else '', w.get('view'), g.get('lines'), g.get('cursor') or g,
                    ' %r' % g.get('mc') if 'mc' in w else '', g.get('view')))
    nsplit = sum(map(split, want))
    print('%d sequences%s: %d differ from Neovim%s%s%s' % (len(cases), '' if seed is None else ' (seed %d)' % seed, bad,
          ' (%d crashed Neovim, a known crash, not compared)' % crashed if crashed else '',
          ' (%d where Neovim wrote a split character)' % nsplit if nsplit else '',
          ', %d more are known differences (tests/conform-known.json)' % nknown if nknown else ''))
    if mode == 'record' and not noans:   # a Neovim that never answers records nothing
        json.dump(keep, open(path, 'w'), ensure_ascii=False, indent=0)
    sys.exit(1 if bad else 0)

if __name__ == '__main__': main()
