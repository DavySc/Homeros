"""the 600 corpus texts (g0000.org ...) from the PR's own generators, seed 9001:
python3 gen_corpus.py REPO OUTDIR"""
import sys, random, os, types
src = open(sys.argv[1] + '/tools/org_conform.py').read()
oc = types.ModuleType('oc'); oc.__file__ = os.path.abspath(sys.argv[1] + '/tools/org_conform.py')
exec(compile(src[:src.rfind('\nmain()')], 'oc', 'exec'), oc.__dict__)
r = random.Random(9001)
for i in range(600):
    t = (oc.gen_struct if i % 3 else oc.gen_list)(r) if i % 5 else oc.gen_todo(r)
    open(os.path.join(sys.argv[2], 'g%04d.org' % i), 'w', encoding='utf-8', newline='').write(t)
