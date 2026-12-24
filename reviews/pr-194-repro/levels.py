"""The stack bound when an indirectly called function may itself make an
indirect call, k levels deep (tools/stack.py counts one level).
usage: sed 's/^for b in bad: print/import pickle; pickle.dump((frame,graph,sccs,scc_of,known),open("st.pkl","wb"))\\nfor b in bad: print/' tools/stack.py > dump.py
       python3 dump.py $(find build/stack/o -name '*.ci'); python3 levels.py"""
import pickle, sys, functools
sys.setrecursionlimit(100000)
frame, graph, sccs, scc_of, known = pickle.load(open('st.pkl', 'rb'))
base = lambda v: v.split(':')[-1].split('.')[0]
ses = [v for v in frame if base(v) == 'session'][0]
def level(a):
    @functools.cache
    def total(i):
        c = sccs[i]; d = next((known[base(v)] for v in c if base(v) in known), 1)
        ind = any('__indirect_call' in graph.get(v, []) for v in c)
        out = max([total(scc_of[w]) for v in c for w in graph.get(v, []) if w != '__indirect_call' and scc_of[w] != i] + [a if ind else 0])
        return d * sum(frame[v] for v in c) + out
    return max(total(i) for i in range(len(sccs))), total(scc_of['main']), total(scc_of[ses])
a = 0
for k in range(5):
    a, m, s = level(a); print('indirect calls nested', k, 'main', m, 'engine', s)
