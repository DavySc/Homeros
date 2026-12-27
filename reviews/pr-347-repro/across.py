# usage: across.py REPO N SEED OUT : splits on one axis only, the frame resized on the other only (REPO's recorder, which must not skip resizes)
import sys, random, importlib.util, concurrent.futures
repo, n, seed, out = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), sys.argv[4]
spec = importlib.util.spec_from_file_location('tcs', repo + '/tests/test_core_screens.py'); m = importlib.util.module_from_spec(spec); spec.loader.exec_module(m)
r = random.Random(seed)
def case():
    c = m.gen_case(r); v = r.random() < .5
    c['rows'] = r.choice([10, 15, 24, 30, 50]); c['cols'] = r.choice([40, 60, 80, 180]); toks = []
    rows, cols = c['rows'], c['cols']
    for _ in range(r.randint(4, 20)):
        x = r.random()
        if x < .25: toks.append(r.choice(['vs', 'vnew', 'w:v'] if v else ['sp', 'new', 'w:s']))
        elif x < .35: toks.append(r.choice(['close', 'w:c', 'w:w', 'w:W', 'w:p', 'w:x', 'w:r']))
        elif x < .6:
            if v: rows = r.randint(4, 40)
            else: cols = r.randint(12, 100)
            toks.append('size:%d:%d' % (rows, cols))
        elif x < .7: toks.append(r.choice(['wrap', 'nowrap']))
        elif x < .85: toks.append(r.choice(['C-e', 'C-y', 'C-d', 'C-u', 'zt', 'zz', 'H', 'M', 'L', 'k:G', 'k:gg', 'k:30G', 'k:12G', 'k:$', 'k:0']))
        else: toks.append(r.choice(['e:f0', 'bn', 'k:ix<Esc>', 'k:Onew line<Esc>', 'k:dd']))
    c['tokens'] = toks; return c
cases = [case() for _ in range(n)]
with concurrent.futures.ThreadPoolExecutor(4) as ex:
    for c, s in zip(cases, ex.map(m.run_nvim, cases)):
        c['screens'], c['marks'] = s['screens'], s['marks']
        for i in s['nop']: c['tokens'][i - 1] = 'nop'
m.write_cases(out, cases)
