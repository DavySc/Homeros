# how many random cases each changed known-difference rule covers, old and new
import json, random, re, subprocess, sys
sys.path.insert(0, '/home/claude/pr344/tools')
import conform as C
new = json.load(open('/home/claude/pr344/tests/conform-known.json'))
old = json.loads(subprocess.run(['git', '-C', '/home/claude/pr344', 'show', 'f2c80584:tests/conform-known.json'], capture_output=True, text=True).stdout)
oldk = {(k['keys'], k.get('text', '')) for k in old}
changed = [k for k in new if (k['keys'], k.get('text', '')) not in oldk]
cases = []
for seed in range(34400, 34400 + int(sys.argv[1])):
    r = random.Random(seed); n = 600
    cs = [C.gen_case(r) for _ in range(n)]
    for i, g in enumerate((C.gen_mouse, C.gen_macro, C.gen_code)):
        rm = random.Random(seed * 7919 + 1 + i); cs += [g(rm) for _ in range(n // 5)]
    cases += cs
print(len(cases), 'cases')
def m(k, c): return bool(re.search(k['keys'], ''.join(c['keys'])) and re.search(k.get('text', ''), c['text']))
anyold = sum(1 for c in cases if any(m(k, c) for k in old)); anynew = sum(1 for c in cases if any(m(k, c) for k in new))
print('covered by any rule: old %d, new %d' % (anyold, anynew))
out = {}
for k in changed:
    hit = [c for c in cases if m(k, c)]
    only = [c for c in hit if not any(m(o, c) for o in old)]
    print('%5d hit, %5d not covered by the old list: %s | %s' % (len(hit), len(only), k['keys'], k['why'][:60]))
    out[k['keys']] = only
json.dump(out, open('width.json', 'w'), ensure_ascii=False)
