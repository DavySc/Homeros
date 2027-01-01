import sys, json
sys.path.insert(0, '/home/claude/x394/tools')
import conform
cases = eval(open(sys.argv[3]).read())
cs = [dict({'text': c[0], 'keys': c[1]}, **(c[2] if len(c) > 2 else {})) for c in cases]
want = conform.nvim(cs)
for c, w in zip(cs, want):
    gs = [conform.ours(d, c) for d in sys.argv[1:3]]
    f = lambda g: '%s %s %s' % (g.get('cursor', g), g.get('mc'), json.dumps(g.get('lines')))
    print(json.dumps(c['text']), json.dumps(c['keys']), '\n   nvim', f(w), '\n   head', f(gs[0]), '' if conform.same(gs[0], w) else ' <-- DIFF', '\n   base', f(gs[1]), '' if conform.same(gs[1], w) else ' <-- diff')
