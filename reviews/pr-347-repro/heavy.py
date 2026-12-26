# usage: heavy.py REPO N SEED OUT : cases heavy on sizes set by hand, splits, closes, resizes and tab pages
import sys, random, importlib.util, concurrent.futures, subprocess
repo, n, seed, out = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), sys.argv[4]
spec = importlib.util.spec_from_file_location('tcs', repo + '/tests/test_core_screens.py'); m = importlib.util.module_from_spec(spec); spec.loader.exec_module(m)
def gen_tokens(r, nfiles):
    toks = []
    for _ in range(r.randint(4, 24)):
        c = r.random(); cnt = r.choice(['', '', '', '2', '3', '7'])
        if c < .25:
            t = r.choice(['w:+', 'w:-', 'w:<', 'w:>', 'w:_', 'w:|', 'w:='])
            if cnt: t = 'w' + cnt + t[1:]
        elif c < .55: t = r.choice(['sp', 'vs', 'new', 'vnew', 'w:s', 'w:v', 'close', 'q', 'w:c', 'only', 'w:o', 'bd'])
        elif c < .7:
            t = r.choice(['w:w', 'w:W', 'w:p', 'w:t', 'w:b', 'w:h', 'w:j', 'w:k', 'w:l', 'w:x', 'w:r', 'w:R', 'w:H', 'w:J', 'w:K', 'w:L'])
            if cnt: t = 'w' + cnt + t[1:]
        elif c < .78: t = 'size:%d:%d' % (r.randint(4, 40), r.randint(12, 100))
        elif c < .9: t = r.choice(['tabsp', 'tabnew', 'tabclose', 'tabonly', 'k:gt', 'k:gT', 'w:T', 'tabm:%d' % r.randint(1, 3)])
        else: t = r.choice(['k:j', 'k:G', 'k:gg', 'C-d', 'e:f0', 'bn', 'k:ix<Esc>'])
        toks.append(t)
    return toks
m.gen_tokens = gen_tokens
r = random.Random(seed)
def case():
    c = m.gen_case(r); c['rows'] = r.choice([10, 15, 24, 30, 50]); c['cols'] = r.choice([40, 60, 80, 180]); return c
cases = [case() for _ in range(n)]
with concurrent.futures.ThreadPoolExecutor(4) as ex:
    for c, s in zip(cases, ex.map(m.run_nvim, cases)):
        c['screens'], c['marks'] = s['screens'], s['marks']
        if 'tabline' not in sys.argv: pass
        del c['tokens'][len(c['marks']) - 1:]
        for i in s['nop']: c['tokens'][i - 1] = 'nop'
m.write_cases(out, cases)
