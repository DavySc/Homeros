# The train's matrix string, parsed as GitHub does (YAML scalar, then the '...' literal as JSON):
# "check" once and planted SHARD=k/N for every k in 0..N-1 exactly once.
import sys, re, json, yaml
N = int(sys.argv[2])
y = yaml.safe_load(open(sys.argv[1]))
t = y['jobs']['check']['strategy']['matrix']['target']
lits = re.findall(r"'((?:[^']|'')*)'", t)
assert len(lits) == 3 and lits[0] == 'claude/project-thread-clivv8' and lits[2] == '["check"]', lits
m = json.loads(lits[1])
want = ['check'] + ['planted SHARD=%d/%d' % (k, N) for k in range(N)]
assert sorted(m) == sorted(want), sorted(set(m) ^ set(want)) or 'duplicate'
assert len(m) == len(set(m)) == N + 1
print('matrix ok:', len(m), 'entries')
