"""Which of Neovim's commands Homeros lacks: every entry of Neovim's own
index (runtime doc/index.txt), tried in both editors after the same keys on
the same text.  An entry is lacking when Neovim's result differs from
Homeros's (text, cursor, view, windows, and what a put then gives), and
unseen when it changes nothing in Neovim there, so nothing was checked.  An
Ex command is lacking when Homeros says E492.  tests/commands-known.txt
lists both, exactly: a command that starts to work comes off it, and one
that stops working fails.

usage: commands.py DRIVER [--write]"""
import json, os, re, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
import conform

drv, KNOWN = sys.argv[1], 'tests/commands-known.txt'
TEXT = ''.join(f'foo {i} (bar, "baz {i}") [x{i}] <b>it {i}</b> \'q\'\n    if (a{i}) {{ foo.  Bar `c` 0x1f; }}\n\n' for i in range(30))
# a mark, a :s, a search, a change and its undo, a macro, a register, a Visual
# area, an insert and an f, each at another line, ending inside (bar
BEFORE = ['3', '4', 'G', 'm', 'a', ':', 's', '/', 'z', '/', 'b', 'a', 'z', '<CR>', '3', '1', 'G', '/', 'i', 't', '<CR>', 'x',
          'q', 'z', 'x', 'q', '3', '7', 'G', 'y', 'i', 'w', 'v', 'j', 'l', '<Esc>', '4', '3', 'G', 'A', 'z', '<Esc>', '4', '0', 'G', '0', 'f', 'a', 'l', 'x', 'u']
ARGS = {'char': 'a', 'char1': 'a', 'char2': ':', 'motion': 'w', 'mark': 'a', 'register': '0', 'regname': '0', 'A-Za-z': 'a', 'a-z': 'z',
        'a-zA-Z0-9': 'a', '0-9a-zA-Z"': 'y', 'pattern': 'foo\r', 'filter': 'sort\r', 'count': '2', 'height': '5\r', 'number': '3', 'expr': '1\r', 'mode': 'v'}
# an entry's mode: what goes before it and after it
MODES = {'1.': (['i', 'x', 'y'], ['z', '<Esc>']), '2.': ([], []), '2.1': (['d'], []), '2.2': ([c for k in 'vsvhsk' for c in ('<C-w>', k)], []), '2.6': (['d'], ['j']), '3.': (['v', 'j'], []),
         '4.': (list(':s/foo/b c'), ['d', '/', '<CR>'])}
conform.CODES.update({f'<C-{chr(c + 96)}>': c for c in range(1, 27)}, **{'<C-@>': 0, '<C-\\>': 28, '<C-[>': 27, '<C-]>': 29, '<C-^>': 30, '<C-_>': 31,
                     '<NL>': 10, '<Space>': 32})

# what a result shows only then: a register, the mode the command left
AFTER = [], ['<Esc>', 'G', 'p'], ['d', 'j']

def keys(s):
    """The index's notation as conform.py's keys; None: a key Homeros has no code for."""
    out = []
    s = s.replace('["x]', '"0')
    s = re.sub(r'\{([^{}]+)\}', lambda m: ARGS.get(m[1], m[0]), s)
    for t in re.findall(r'CTRL-(?:<\w+>|.)|<[A-Z][\w-]*>|\r|\S', s):
        if t.startswith('CTRL-<'): return None
        k = '<CR>' if t == '\r' else f'<C-{t[5].lower()}>' if t[:5] == 'CTRL-' else t
        if len(k) > 1 and k not in conform.CODES: return None
        out.append(k)
    return out

def entries():
    doc = subprocess.run(['nvim', '--clean', '--headless', '+lua io.write(vim.env.VIMRUNTIME)', '+q'], capture_output=True, text=True).stdout
    for part in re.split(r'^={70,}\n', open(doc + '/doc/index.txt').read(), flags=re.M)[1:]:
        n = part.split()[0]
        mode = n if n in MODES else '2.' if n[0] == '2' else n
        for tag, cmd, what in re.findall(r'^\|([^|]+|v_bar|bar)\|\s*(\S.*?)(?:\t+| {2,})(.*(?:\n\t{3,}.*)*)', part, re.M):
            yield mode, tag, cmd.strip(), ' '.join(re.sub(r'^[12, ]+ ', '', what).split())

cases, res, name = [], {}, {}
for mode, tag, cmd, what in entries():
    e = f'{tag} {cmd}'
    name[e] = what
    if mode == '6.':
        cases.append((e, list(':' + re.sub(r'[\[\]]|\{.*?\}', '', cmd)[1:]) + ['<CR>'], None))
    elif mode in MODES:
        k = keys(cmd)
        if k is None: res[e] = 'lacks'; continue
        a, z = MODES[mode]
        cases.append((e, *([a + c + z + after for after in AFTER] for c in (k, []))))

def case(k): return {'text': TEXT, 'keys': BEFORE + k, 'layout': True}
def nvim(k):
    try: return conform.nvim1([dict(case(k), feed=None)])[0]
    except (OSError, ValueError, subprocess.TimeoutExpired): return 'quit'
def seen(r): return 'quit' if r == 'quit' or r.get('quit') else (r.get('lines'), r.get('cursor'), r.get('layout'))

def probe(c):
    e, with_, without = c
    if without is None: return e, 'lacks' if conform.ours(drv, case(with_)).get('unknown') else 'has'
    r = 'unseen'
    for k, k0 in zip(with_, without):
        w, o = seen(nvim(k)), conform.ours(drv, case(k))
        if 'error' in o: return e, 'crashes'   # never a known difference
        if w != seen(o): return e, 'lacks'
        if w != base[str(k0)]: r = 'has'
    return e, r

with ThreadPoolExecutor(os.cpu_count()) as x:
    plain = {str(k): k for c in cases if c[2] for k in c[2]}
    base = dict(zip(plain, x.map(lambda k: seen(nvim(k)), plain.values())))
    off = [k for k, o in zip(plain, x.map(lambda k: seen(conform.ours(drv, case(k))), plain.values())) if o != base[k]]
    res.update(x.map(probe, cases))
got = {f'{r} {e}' for e, r in res.items() if r != 'has'}
if '--write' in sys.argv:
    head = [l for l in open(KNOWN) if l[0] == '#'] if os.path.exists(KNOWN) else []
    open(KNOWN, 'w').writelines(head + [f'{r} {e}  # {name[e]}\n' for e, r in res.items() if r in ('lacks', 'unseen')])
known = {l.split('  # ')[0] for l in open(KNOWN) if l.strip() and l[0] != '#'}
# the keys around each command must agree, or its result says nothing about it
for k in off: print('commands: FAIL the surrounding keys alone differ:', k)
for r in sorted(got - known): print('commands: FAIL not on tests/commands-known.txt:', r)
for r in sorted(known - got): print('commands: FAIL no longer so, off tests/commands-known.txt:', r)
print('commands: of Neovim\'s %d, %d lack or differ, %d change nothing here' % (len(res), *(sum(v == k for v in res.values()) for k in ('lacks', 'unseen'))))
sys.exit(bool(off) or got != known)
