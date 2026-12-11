# PR 235 review: cmp2.py REPO OLD NEW OLDREV NEWREV (the recording at two commits)
# REPO: a Homeros checkout holding f5d992c5 and 73f9757b; OLD, NEW: bombus
# commands built from 5f9d4e7 and fa03794.  Replays tests/test_sqlfmt.txt.
import re, subprocess, sys
repo, OLD, NEW = sys.argv[1:4]
def load(b):
    p, cs = b.index(b"\n") + 1, []
    while p < len(b):
        e = b.index(b"\n", p); i, o = map(int, b[p:e].split())
        cs.append((b[e+1:e+1+i], b[e+1+i:e+1+i+o])); p = e+1+i+o
    return cs
def git(rev): return subprocess.run(["git", "-C", repo, "show", rev + ":tests/test_sqlfmt.txt"], capture_output=True, check=True).stdout
def run(exe, text, *a):
    r = subprocess.run([exe, *a, "-"], input=text, capture_output=True); return r.stdout, r.stderr
old, new = load(git(sys.argv[4])), load(git(sys.argv[5]))
sq = lambda b: re.sub(rb"\s+", b"", b).lower()
n = dict(rerecord=0, oldrecord=0, changed=0, again=0, tokens=0, check=0)
for k, (i, o) in enumerate(new):
    n["rerecord"] += run(NEW, i, "-q")[0] != o
    n["again"] += run(NEW, o, "-q")[0] != o
    n["tokens"] += sq(i) != sq(o)
    err = run(NEW, o, "--check")[1].decode(errors="replace")
    n["check"] += any(l.strip() and not re.search(r"parse|unclosed|format|depth|encoding|kept", l) for l in err.splitlines())
    if k < len(old):
        assert old[k][0] == i, k
        n["oldrecord"] += run(OLD, i, "-q")[0] != old[k][1]
        n["changed"] += old[k][1] != o
print(len(old), "old cases,", len(new), "new;", n)
