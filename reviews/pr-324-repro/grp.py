import json, sys, collections
d = json.load(open(sys.argv[1])); pre = sys.argv[2:] or None
src = open('gen.py').read()
c = collections.Counter(); ex = {}
for x in d:
    k = ''.join(x['case']['keys'])
    if 'error' in x['ours']: print('ERR', k, str(x['ours'])[:400]); continue
    key = k
    c[key] += 1
print(len(d))
import re
