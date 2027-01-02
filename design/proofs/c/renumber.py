# renumber.py [REV [OLD=NEW ..]]: after export.py, the proofs' numbers for identifiers (idOf 31) and blocks (bl 84) as the new syntax trees count them.
# A function or a struct added to the C moves them all, though no proof changes.  The old trees are REV's (HEAD).
# OLD=NEW: a function that got another name.
# Not u16.c's (Step, Columns, Main), whose numbers are those of two linked units: those few go by hand.
# It prints each number it changed without knowing it for an identifier's: look at those.
import glob, json, os, re, subprocess, sys
here = os.path.dirname(os.path.abspath(__file__)); rev = (sys.argv[1:] or ["HEAD"])[0]; renamed = dict(x.split("=") for x in sys.argv[2:])
text = {os.path.basename(f)[:-5]: open(f).read() for f in glob.glob(here + "/HomerosProof/*.lean")}

# what takes an identifier's number, and as which argument: idOf, and what hands its own argument to one of these
takes = {"idOf": {0}, "bl": {0}}
defs = [(m[1], [x for g in re.findall(r"\(([\w ]+) : [^()]*\)", m[2]) for x in g.split()], m[3]) for t in text.values()
        for m in re.finditer(r"^(?:abbrev|def) (\w+)((?: [({][^(){}]*[)}])*) :[^\n]*?:=(.*?)(?=\n\S|\Z)", t, re.M | re.S)]
def args_at(t, p):   # where each argument from p on starts, and its text
    r = []
    while m := re.match(r" ([\w.']+|\()", t[p:]):
        q = p + 1; n = 0
        if m[1] != "(": p += m.end()
        else:
            for p in range(q, len(t)):
                n += (t[p] == "(") - (t[p] == ")")
                if not n: break
            p += 1
        r.append((q, t[q:p]))
    return r
def calls(t): return ((m[1], args_at(t, m.end())) for m in re.finditer(r"\b(\w+)(?= [\w(])", t) if m[1] in takes)
while True:
    n = sum(map(len, takes.values()))
    for name, args, body in defs:
        for f, a in calls(body): takes.setdefault(name, set()).update(args.index(a[i][1]) for i in takes[f] if i < len(a) and a[i][1] in args)
    if n == sum(map(len, takes.values())): break

# and by name, as in wp_dropT (x := 79): a theorem's numbers that it hands on
named = {}
for t in text.values():
    for m in re.finditer(r"^theorem (\S+)(.*?)(?=\n\S|\Z)", t, re.M | re.S):
        given = {a[i][1] for f, a in calls(m[2]) for i in takes[f] if i < len(a)}
        named[m[1]] = {x for g in re.findall(r"[({]([\w ]+) : Nat[)}]", m[2]) for x in g.split()} & given

def imports(x, seen):
    for y in re.findall(r"^import HomerosProof\.(\w+)", text.get(x, ""), re.M):
        if y not in seen: seen.add(y); imports(y, seen)
    return seen
unit = {}   # a file speaks of the last of these it imports
for x in text:
    for s, u in ("JSource", "jr"), ("FSource", "fl"), ("RSource", "rl"), ("QSource", "sq"), ("PSource", "sp"):
        if s in imports(x, {x}): unit[x] = u

for u in "jr", "fl", "rl", "sq", "sp":
    new = json.load(open(f"{here}/c/csyntax/{u}.json"))
    old = json.loads(subprocess.run(["git", "show", f"{rev}:./c/csyntax/{u}.json"], cwd=here, capture_output=True, check=True).stdout)
    def names(j):   # a struct without a name has a number for one, so it goes by its place among them
        k = 0; r = {}
        for i, n in j["names"]:
            if re.fullmatch(r"_\d+", n): k += 1; n = f"_{k}"
            r[int(i)] = n
        return r
    a, b = {i: renamed.get(n, n) for i, n in names(old).items()}, {n: i for i, n in names(new).items()}
    ids = {i: b.get(n, i) for i, n in a.items()}
    first, move = int(old["fresh"]), int(new["fresh"]) - int(old["fresh"])
    order = lambda j: [dict(map(tuple, j["names"]))[d[0]] for d in j["definitions"]]
    oa, ob = [renamed.get(n, n) for n in order(old)], order(new)
    def to(f, v):
        if f == "bl": return ob.index(oa[v - 1]) + 1 if v <= len(oa) and oa[v - 1] in ob else v
        return v + move if v >= first else ids.get(v, v)
    for x, t in text.items():
        if unit.get(x) != u: continue
        at = {}
        for f, a in calls(t):
            for i in takes[f]:
                if i < len(a) and a[i][1].isdigit(): at[a[i][0]] = (a[i][1], to(f, int(a[i][1])))
        for m in re.finditer(r"[\w'.]+(?= [\w(])", t):
            for q, a in args_at(t, m.end()) if m[0] in named else []:
                n = re.fullmatch(r"\((\w+) := (\d+)\)", a)
                if n and n[1] in named[m[0]]: at[q + n.start(2)] = (n[2], to("idOf", int(n[2])))
        for m in re.finditer(r"(?<![\w.`])\d+(?![\w.`])", t):
            if m.start() not in at and move and first <= int(m[0]) < first + 20:
                at[m.start()] = (m[0], int(m[0]) + move); print(f"{x}.lean: {m[0]} as an identifier in: {t[max(0, m.start() - 40):m.end() + 10]!r}")
        n = 0
        for p in sorted(at, reverse=True):
            v, w = at[p]; t = t[:p] + str(w) + t[p + len(v):]; n += int(v) != w
        if n: print(f"{x}.lean: {n}"); open(f"{here}/HomerosProof/{x}.lean", "w").write(t)
