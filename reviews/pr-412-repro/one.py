# one.py: cases "text | keys [| ext]" on stdin (text with \n, \t escapes), against Neovim, PR and base
import sys, json, re
sys.path.insert(0, '/tmp/l4/tools')
import conform as C
for ch in 'abcdefghijklmnopqrstuvwxyz': C.CODES.setdefault('<C-%s>' % ch, ord(ch) - 96)
known = json.load(open('/tmp/l4/tests/conform-known.json'))
for line in sys.stdin:
    if not line.strip() or line[0] == '#': continue
    p = line.rstrip('\n').split(' | ')
    c = {'text': p[0].encode().decode('unicode_escape').encode('latin1').decode('utf8'), 'keys': re.findall('<C-w>[svw]|<PasteStart>.*?<PasteEnd>|<[^<>]+>|.', p[1].encode().decode('unicode_escape').encode('latin1').decode('utf8'), re.S)}
    if len(p) > 2: c['ext'] = p[2]
    w = C.nvim([c])[0]
    out = [line.strip(), '   nvim %s %s %s' % (ascii(w['lines'])[:150], w['cursor'], 'split' if C.split(w) else '')]
    for n, d in (('PR  ', '/tmp/l4/build/san/conform_drv'), ('base', '/tmp/lb/build/san/conform_drv')) + tuple(('x' + str(i), a) for i, a in enumerate(sys.argv[1:])):
        g = C.ours(d, c)
        out.append('   %s %s %s %s' % (n, ascii(g.get('lines'))[:150], g.get('cursor') or 'ERROR ' + str(g)[:0] + (re.search('SUMMARY[^\\]*', str(g)) or ['?'])[0], 'SAME' if C.same(g, w) else 'DIFF'))
    k = C.known_rule(known, c, w=w)
    if k: out.append('   known: ' + k['why'][:90])
    print('\n'.join(out))
