import sys, json
sys.path.insert(0, '/home/claude/rv')
import conform_mod as c
d = json.load(open('tests/conform-recorded.json'))
go = [x for x in d if x.get('ext') == '.go']
want = c.nvim([{k: v for k, v in x.items() if k != 'nvim'} for x in go])
bad = [i for i, (x, w) in enumerate(zip(go, want)) if x['nvim'] != w]
print(len(go), 'recorded Go cases,', len(bad), 'answered differently by live nvim')
for i in bad[:5]: print(json.dumps(go[i], ensure_ascii=False)[:300], '\n  now:', json.dumps(want[i], ensure_ascii=False)[:200])
