"""The deepest stack each thread reaches with one call through a pointer
on a path, from gcc's -fcallgraph-info=su call graph (DO-178C's stack usage
objective, Davy 2026-12-01).

A path's cost is the sum of its frames.  A call through a pointer costs the
deepest function there is, but that function's own calls through pointers
cost nothing: the number is not a bound (hypothesis that it is close), as a
real path nests them (main, loop_once, the LSP reader, located, keys.c's
found, org's search: four, review of PR 194) and found reaches loop_once
again through loop_breakcheck, a recursion through a pointer the graph
cannot see; nor does it see library callbacks (qsort, Wayland listeners,
tree-sitter's reader) or library frames (Bombus formats SQL on the main
thread with its own recursion).  Frames are gcc's at -O2 on Linux,
the limit Windows', whose build is zig cc's (hypothesis that they are
close).  Recursion must be listed in tests/stack-known.txt by gcc's title
(src/text/text.c:del, an extern function by its bare name) with its depth
bound and why; each listed cycle counts its frames that many times, an
"input" one (no bound but its input's) once, and is reported.  Fails on
unlisted recursion, on a frame gcc cannot bound, and on a thread past LIMIT.

usage: stack.py <.ci files>"""
import functools, re, sys
sys.setrecursionlimit(100000)

LIMIT = 1024 * 1024   # Windows' main thread stack; Linux gives 8 MB
ENTRIES = {'main': 'main', 'session': 'the debugger engine thread'}

node = re.compile(r'node: \{ title: "([^"]+)" label: "[^\\]*\\n[^\\]*\\n(\d+) bytes \(([a-z,]+)\)')
edge = re.compile(r'edge: \{ sourcename: "([^"]+)" targetname: "([^"]+)"')
frame, kind, calls = {}, {}, {}
for f in sys.argv[1:]:
    for line in open(f):
        if m := node.match(line):
            frame[m[1]], kind[m[1]] = int(m[2]), m[3]
        elif m := edge.match(line):
            calls.setdefault(m[1], []).append(m[2])
bare = {}   # an extern function is called by its bare name
for t in frame:
    bare.setdefault(t.split(':')[-1], []).append(t)
def resolve(t):
    return t if t in frame or t == '__indirect_call' else (bare.get(t, [None])[0] if len(bare.get(t, [])) == 1 else None)
graph = {f: sorted({r for c in cs if (r := resolve(c))}) for f, cs in calls.items() if f in frame}

known, sized, unbounded = {}, {}, 0
def base(v):   # gcc's clones (lmatch.c:match.part.0, has_win.isra.0) by their source title
    f, _, n = v.rpartition(':')
    return (f + ':' if f else '') + n.split('.')[0]
for line in open('tests/stack-known.txt'):
    if line.strip() and not line.startswith('#'):
        name, depth = line.split()[:2]
        if depth.endswith('B'): sized[name] = int(depth[:-1])   # a frame gcc cannot bound (a VLA): the bound read from the code
        else: known[name] = 1 if depth == 'input' else int(depth)
        unbounded += depth == 'input'
bad = [f'{t}: {kind[t]} frame' for t in frame if kind[t] == 'dynamic' and base(t) not in sized]
bad += [f'tests/stack-known.txt sizes {n}, whose frame is not dynamic' for n in sized if not any(base(t) == n and kind[t] == 'dynamic' for t in frame)]
for t in frame:
    if kind[t] == 'dynamic' and base(t) in sized: frame[t] += sized[base(t)]

# cycles (Tarjan), each one costed once as depth x its frames
index, low, stack, on, sccs = {}, {}, [], set(), []
def tarjan(v):
    work = [(v, 0)]
    while work:
        v, i = work.pop()
        if i == 0:
            index[v] = low[v] = len(index); stack.append(v); on.add(v)
        kids = [w for w in graph.get(v, []) if w != '__indirect_call']
        if i < len(kids):
            work.append((v, i + 1))
            w = kids[i]
            if w not in index: work.append((w, 0))
            elif w in on: low[v] = min(low[v], index[w])
            continue
        if low[v] == index[v]:
            c = []
            while True:
                w = stack.pop(); on.discard(w); c.append(w)
                if w == v: break
            sccs.append(c)
        if work: low[work[-1][0]] = min(low[work[-1][0]], low[v])
for v in frame:
    if v not in index: tarjan(v)
scc_of = {v: i for i, c in enumerate(sccs) for v in c}
listed = set()
for c in sccs:
    if len(c) == 1 and c[0] not in graph.get(c[0], []): continue
    names = [base(v) for v in c]
    depth = next((known[n] for n in names if n in known), None)
    if depth is None: bad.append('unlisted recursion: ' + ' '.join(sorted(c)))
    else: listed.update(n for n in names if n in known)
bad += [f'tests/stack-known.txt lists {n}, which no longer recurses' for n in known if n not in listed]

@functools.cache
def total(i, ind):   # the deepest stack from entering cycle i (or function), a call through a pointer costing ind
    c = sccs[i]
    depth = next((known[base(v)] for v in c if base(v) in known), 1)
    out = [total(scc_of[w], ind) if w != '__indirect_call' else ind for v in c for w in graph.get(v, []) if scc_of.get(w) != i]
    return depth * sum(frame[v] for v in c) + max(out + [0])
anyfn = max(total(i, 0) for i in range(len(sccs)))
for e, what in ENTRIES.items():
    t = resolve(e)
    if not t: bad.append(f'no {e} ({what})'); continue
    n = total(scc_of[t], anyfn)
    print(f'stack: {what}: {n} bytes counting one call through a pointer a path (limit {LIMIT}), past {unbounded} recursions bounded only by input')
    if n > LIMIT: bad.append(f'{what}: {n} bytes passes {LIMIT}')
for b in bad: print('stack: FAIL ' + b)
sys.exit(1 if bad else 0)
