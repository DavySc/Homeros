#!/usr/bin/env python3
# probe.py DRV: hand-written cases against live nvim, through tools/conform.py's own nvim() and ours()
import sys, json
sys.path.insert(0, '/home/claude/x394/tools')
import conform
drv = sys.argv[1]
L = 'x' * 253
cases = [
 # name, text, keys
 ('# on a text with ?',      'b ab a?b zz a?b\n', ['$', 'b', 'h','h','h', 'v', 'l', 'l', '#']),
 ('* on a text with /',      'a/b x a/b ab\n', ['v', 'l', 'l', '*']),
 ('* on a text with ~ . *',  'a~b a.b* axb a~b a.b*\n', ['v', '7', 'l', '*']),
 ('254 bytes, last differs', L + 'a\n' + L + 'b\n' + L + 'a\n', ['v', '$', 'h', '*']),
 ('253 bytes',               L + '\n' + L + 'b\n', ['v', '$', 'h', '*']),
 ('255 bytes',               L + 'ab\n' + L + 'ac\n'+ L + 'ab\n', ['v', '$', 'h', '*']),
 ('300 bytes',               'y' * 300 + '\n' + 'y' * 300 + '\n', ['v', '$', 'h', '*']),
 ('long with backslashes',   '\\' * 130 + '\nq\n' + '\\' * 130 + '\n', ['v', '$', 'h', '*']),
 ('V # same line col>0',     'ab\ncd\nab\ncd\n', ['G', 'k', 'l', 'V', '#']),
 ('V # col 0',               'ab\ncd\nab\ncd\n', ['G', 'k', 'V', '#']),
 ('V # up',                  'ab\ncd\nab\ncd\nab\ncd\n', ['G', 'V', 'k', '#']),
 ('v # on one char',         'a b a b a\n', ['$', 'v', '#']),
 ('v o #',                   'ab ab ab ab\n', ['w', 'w', 'v', 'l', 'o', '#']),
 ('count 2 *',               'ab ab ab ab\n', ['v', 'l', '2', '*']),
 ('* then dot n',            'ab cd ab cd ab\n', ['v', 'l', '*', 'x', 'n', '.']),
 ('* then cgn',              'ab cd ab cd ab\n', ['v', 'l', '*', 'c', 'g', 'n', 'Q', '<Esc>', 'n', '.']),
 ('block *',                 'ab cd ab cd ab\nab\n', ['<C-v>', 'l', '*']),
 ('v$ *',                    'ab\nab\nab\n', ['v', '$', '*']),
 ('v$ j *',                  'ab\ncd\nab\ncd\nzz\n', ['v', 'j', '$', '*']),
 ('empty line v *',          'ab\n\nab\n\n', ['j', 'v', '*']),
 ('empty lines V j *',       'ab\n\n\nab\n\n\n', ['j', 'V', 'j', '*']),
 ('* in macro',              'ab cd ab cd ab\n', ['q', 'a', 'v', 'l', '*', 'q', '@', 'a', 'x']),
 ('* NUL-ish tab',           'a\tb a\tb\n', ['v', 'l', 'l', '*']),
 ('* then ? direction',      'ab ab ab ab\n', ['w', 'w', 'v', 'l', '#', 'n', 'N', 'N']),
 ('* sets hist / then //',   'ab cd ab cd ab\n', ['v', 'l', '*', '/', '<CR>']),
 ('v * on é decomposed',     'e\u0301a e\u0301a ea e\u0301a\n', ['v', 'l', '*']),
 ('v * on e before accent',  'ea e\u0301a ea\n', ['v', '*', 'n']),
 ('gv after *',              'ab cd ab cd ab\n', ['v', 'l', '*', 'g', 'v', 'x']),
 ('* last char multibyte cut','x' * 252 + 'é\n' + 'x' * 252 + 'é\n', ['v', '$', 'h', '*']),
 # the / fixes
 ('/ flag',                  'a 🇳🇱 b 🇳🇱\n', ['/', '🇳🇱', '<CR>']),
 ('/ half flag',             'a 🇳🇱 b 🇱\n', ['/', '🇱', '<CR>']),
 ('/ first half flag',       'a 🇳🇱 b 🇳\n', ['/', '🇳', '<CR>']),
 ('/ zwj family',            'a 👨\u200d👩\u200d👧 b 👨\u200d👩\u200d👧\n', ['/', '👨\u200d👩\u200d👧', '<CR>']),
 ('/ man in family',         'a 👨\u200d👩\u200d👧 b 👨\n', ['/', '👨', '<CR>']),
 ('/ woman in family',       'a 👨\u200d👩\u200d👧 b 👩\n', ['/', '👩', '<CR>']),
 ('/ thumbs in skin tone',   'a 👍🏽 b 👍 c\n', ['/', '👍', '<CR>']),
 ('/ skin tone alone',       'a 👍🏽 b 🏽 c\n', ['/', '🏽', '<CR>']),
 ('/ thumbs + tone',         'a 👍 👍🏽 b 👍🏽 c\n', ['/', '👍🏽', '<CR>']),
 ('/ prepend star',          'a \u0600\u0600\u0600b \u0600* c\n', ['/', '\u0600*b', '<CR>']),
 ('/ hangul jamo',           'a \u1100\u1161\u11a8 b \u1100\u1161\u11a8\n', ['/', '\u1100\u1161\u11a8', '<CR>']),
 ('/ hangul L alone',        'a \u1100\u1161\u11a8 b \u1100 c\n', ['/', '\u1100', '<CR>']),
 ('/ hangul V alone',        'a \u1100\u1161\u11a8 b \u1161 c\n', ['/', '\u1161', '<CR>']),
 ('/ 7 marks, ask the 7th',  'a e\u0300\u0301\u0302\u0303\u0304\u0305\u0306 b\n', ['/', 'e\u0306', '<CR>']),
 ('/ ZWJ alone',             'a 👨\u200d👩 b\n', ['/', '\u200d', '<CR>']),
 ('/ VS16',                  'a ❤\ufe0f b ❤ c ❤\ufe0f\n', ['$', '/', '❤', '<CR>']),
 ('/ devanagari',            'a कि b क c\n', ['/', 'क', '<CR>']),
 ('/ devanagari sign alone', 'a कि b क c\n', ['/', 'ि', '<CR>']),
 ('/ accent star',           'a e\u0301\u0301 b\n', ['/', 'e\u0301*', '<CR>']),
 ('/ accent \\{2}',          'a e\u0301e\u0301 b e\u0301e\u0301\n', ['/', 'e\u0301\\{2}', '<CR>']),
 ('/ ic E accent',           'a E\u0301 b e\u0301 c\n', ['/', '\\ce\u0301', '<CR>']),
 ('/ [] with accent',        'a e\u0301 b e c\n', ['/', '[e\u0301]', '<CR>', 'n']),
 ('/ \\%[ ] accent',         'a e\u0301 b e c\n', ['/', 'ae\\%[\u0301]', '<CR>']),
 ('/ space accent',          'a \u0301 b  \u0301x\n', ['/', ' \u0301', '<CR>', 'n']),
 ('/ dot then accent',       'a e\u0301 b o\u0301 c\n', ['/', '.\u0301', '<CR>', 'n']),
 ('/ \\Z',                   'a e\u0301 b e c\n', ['/', '\\Ze', '<CR>', 'n']),
 ('/ backslash accent',      'a \\\u0301 b\n', ['/', '\\\\\u0301', '<CR>']),
 ('/ \\. accent',            'a .\u0301 b\n', ['/', '\\.\u0301', '<CR>']),
 (':s accent',               'a e\u0301 b e\u0301\n', [':', 's', '/', 'e\u0301', '/', 'X', '/', 'g', '<CR>']),
 ('/ crlf',                  'a\r\nb\r\n', ['/', '\\r', '<CR>']),
 ('/ tab accent end',        '\t\u0301x\n\t\n', ['/', '\\t', '<CR>']),
 ('/ ctrl char accent',      'a\x01\u0301b \x01\n', ['/', '<C-v>', '<C-a>', '<CR>']),
 ('/ hl * flag',             '🇳🇱🇳🇱 🇳🇱\n', ['v', '*']),
]
cs = [{'text': t, 'keys': k} for _, t, k in cases]
want = conform.nvim(cs)
def sh(x): return json.dumps(x, ensure_ascii=True) if len(json.dumps(x)) < 90 else '(%d bytes)' % len(x.encode())
n = [0, 0]
print('head base  case')
for (name, t, k), c, w in zip(cases, cs, want):
    gs = [conform.ours(d, c) for d in sys.argv[1:3]]
    oks = ['error' not in g and conform.same(g, w) for g in gs]
    for i, o in enumerate(oks): n[i] += not o
    print('%-4s %-4s  %s' % tuple(['same' if o else 'DIFF' for o in oks] + [name]))
    if not all(oks): print('       text=%s keys=%s\n       nvim %s   head %s   base %s' % (sh(t), json.dumps(k), w.get('cursor'), gs[0].get('cursor', gs[0]), gs[1].get('cursor', gs[1])) + ('' if gs[0].get('lines') == w.get('lines') else '\n       lines: nvim %s head %s' % (sh(w.get('lines')), sh(gs[0].get('lines')))))
print(len(cases), 'cases; differ from Neovim: head %d, base %d' % tuple(n))
