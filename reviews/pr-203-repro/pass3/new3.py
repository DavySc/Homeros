import subprocess, os, sys, re
sys.path.insert(0, '/home/claude/w203/pl')
import cmp
X = '/home/claude/p203'
env = dict(os.environ, PATH='/home/claude/Homeros/tools-env/bin:' + os.environ['PATH'])
def sh(c, t=2400, cwd=X): return subprocess.run(c, shell=True, cwd=cwd, capture_output=True, timeout=t, env=env, stdin=subprocess.DEVNULL)
A, G = 'src/org/agenda.c', 'src/org/org.c'
P = [
 (G, 'any object counts as a stamp', 'c = c && OB[c - 1].t == O_TS;', 'c = c > 0;'),
 (G, 'the stamp never asked one character back', "ts_obj(e, k, h, q - (S[q - 1] == '>' || S[q - 1] == ']'));", 'ts_obj(e, k, h, q);'),
 (G, "no step back after ']'", "(S[q - 1] == '>' || S[q - 1] == ']')", "(S[q - 1] == '>')"),
 (G, 'ts_obj does not fold case', 'PE = e, PK = k, LO = 0, X = NULL, RN = 0, FOLD = 1;', 'PE = e, PK = k, LO = 0, X = NULL, RN = 0;'),
 (G, 'a property line is no agenda stamp', 't = t == ORG_PLANNING || t == ORG_NODE_PROPERTY || ts_obj', 't = t == ORG_PLANNING || ts_obj'),
 (G, 'a planning line is no agenda stamp', 't = t == ORG_PLANNING || t == ORG_NODE_PROPERTY || ts_obj', 't = t == ORG_NODE_PROPERTY || ts_obj'),
 (G, 'ts_obj leaves the entry parse in PE', 'S = s, N = n, NN = nn, PE = pe, PK = pk, FOLD = 0;\n\treturn c;', 'S = s, N = n, NN = nn, FOLD = 0; (void)pe; (void)pk;\n\treturn c;'),
 (G, 'ts_obj leaves NN at the entry length', 'S = s, N = n, NN = nn, PE = pe, PK = pk, FOLD = 0;\n\treturn c;', 'S = s, N = n, PE = pe, PK = pk, FOLD = 0; (void)nn;\n\treturn c;'),
 (G, 'ts_obj leaves FOLD on', 'S = s, N = n, NN = nn, PE = pe, PK = pk, FOLD = 0;\n\treturn c;', 'S = s, N = n, NN = nn, PE = pe, PK = pk;\n\treturn c;'),
 (A, 'the tab before the tags stays', "		O.s[LS + x] = ' ', O.n -= g - x - 1;", "		O.n -= g - x - 1;"),
 (A, 'tags not aligned', "	if (x != ORG_NONE) {\n		memmove(O.s + LS + x + 1", "	if (0) {\n		memmove(O.s + LS + x + 1"),
 (A, 'LS not reset per call', 'O.n = 0, LS = 0, ATN = 0', 'O.n = 0, ATN = 0'),
 (A, 'LS stale after a habit graph', '			out("\\n", 1);\n			LS = O.n;\n		}', '			out("\\n", 1);\n		}'),
 (A, 'FILETAGS split at blank and tab only', 'memchr(" \\t\\f\\v\\r", S[wz], 5)', 'memchr(" \\t", S[wz], 2)'),
 (A, 'a last empty file tag kept', '(p > w && q < wz)) tag_push', '(p > w)) tag_push'),
 (A, 'a first empty file tag kept', '(p > w && q < wz)) tag_push', '(q < wz)) tag_push'),
 (A, 'an empty headline tag dropped', 'if (q > p || !ft || ', 'if (q > p || '),
 (A, 'an empty tag shown as inherited', '(Tag){ p, q, inh && q > p }', '(Tag){ p, q, inh }'),
 (A, 'a clock note before a lone colon', 'if (x < g && z - g >= 2 && txt.s[g]', 'if (x < g && z - g >= 1 && txt.s[g]'),
 (A, 'a clock note: blanks after the tags kept', 'str_add(&t2, txt.s + g, z - g);', 'str_add(&t2, txt.s + g, txt.n - g);'),
 (A, 'a clock note before tags that start the heading', 'if (x < g && z - g >= 2', 'if (z - g >= 2'),
 (A, 'a clock note: a word ending in a colon is tags', "txt.s[g] == ':' && txt.s[z - 1] == ':') {", "txt.s[z - 1] == ':') {"),
 (A, 'the graph deletes 28 characters', 'r < O.n && del < 29;', 'r < O.n && del < 28;'),
 (A, 'file tags pushed as not inherited', 'tag_push(&TG, FT.v[i]);', 'tag_push(&TG, (Tag){ FT.v[i].a, FT.v[i].z, 0 });'),
 (A, 'described link: description ends at the first ]', "if (s[r] == ']' && s[r + 1] == ']') { *va = q + 2, *vz = r; return r + 2; }", "if (s[r] == ']') { *va = q + 2, *vz = r; return r + 2; }"),
]
only = sys.argv[1:]
base = set(cmp.diff('/home/claude/w203/drv'))
for i, (f, name, old, new) in enumerate(P):
    if only and str(i + 1) not in only: continue
    s = open(X + '/' + f).read()
    if s.count(old) != 1: print(i + 1, 'BROKEN', s.count(old), name, flush=True); continue
    open(X + '/' + f, 'w').write(s.replace(old, new))
    try:
        r = sh('make -s -j2 san-objs 2>&1 | grep -c " error"')
        if r.stdout.strip() != b'0': print(i + 1, 'NOBUILD', name, flush=True); continue
        res = []
        for t in ['org_agenda', 'org_view'] + (['org'] if f == G else []):
            if sh('make -s test TESTS=' + t).returncode: res.append(t)
        if not res:
            sh('bash /tmp/oadrv.sh')
            os.makedirs('/home/claude/w203/pl/c/build', exist_ok=True)
            if sh('python3 ' + X + '/tools/org_agenda.py ' + X + '/build/san/org_agenda_drv 500 1', cwd='/home/claude/w203/pl/c').returncode: res.append('agenda-conform')
            if f == G and not res:
                sh('bash /tmp/odrv.sh')
                if sh('python3 ' + X + '/tools/org_conform.py -t ' + X + '/build/san/org_drv 1000 1', cwd='/home/claude/w203/pl/c').returncode: res.append('todo-conform')
        extra = ''
        if not res:
            d = set(cmp.diff(X + '/build/san/org_agenda_drv')) ^ base
            extra = ' | my cases that change: %d %s' % (len(d), sorted(d)[:6])
        print(i + 1, 'caught by ' + ','.join(res) if res else 'SURVIVES', name, extra, flush=True)
    finally:
        open(X + '/' + f, 'w').write(s)
sh('make -s -j2 san-objs; bash /tmp/oadrv.sh; bash /tmp/odrv.sh')
print('DONE', flush=True)
