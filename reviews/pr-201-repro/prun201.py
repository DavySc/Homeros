"""PR 201 review: plant lines whose target is "test TESTS=<name>", each run
as make runs it (make -n test TESTS=<name>: the objects, then the test's own
line) without the pty tests that follow.  prun201.py TREE PLANTFILE NAME
[only-substring].  Catch = the test's line fails; a compile error is shown
as BUILD FAIL, never as a catch."""
import subprocess, os, sys, time
tree, pfile, want = sys.argv[1], os.path.abspath(sys.argv[2]), sys.argv[3]
only = sys.argv[4] if len(sys.argv) > 4 else ""
env = dict(os.environ, SQL_SA_PASSWORD="Homeros_Test1", SQL_PG_PASSWORD="Homeros_Test1")
os.chdir(tree)
lines = subprocess.run(["make", "-n", "test", "TESTS=" + want], capture_output=True, text=True).stdout.splitlines()
objs = [l for l in lines if l.startswith("make -s -j")][0]
test = [l for l in lines if l.startswith("for t in " + want)][0]
n = c = 0
for line in open(pfile):
    line = line.rstrip("\n")
    if not line or line.startswith("#"): continue
    name, target, prep, file, old, new = line.split("~", 5)
    if target != "test TESTS=" + want or prep or only not in name: continue
    old, new = old.replace("¶", "\n"), new.replace("¶", "\n")
    src = open(file).read()
    if src.count(old) != 1: print("BROKEN PLANT ", name, flush=True); continue
    n += 1
    time.sleep(1.1)   # make compares times by the second
    open(file, "w").write(src.replace(old, new))
    try:
        b = subprocess.run(objs, shell=True, capture_output=True, text=True)
        if b.returncode: print("BUILD FAIL   ", name, b.stderr[-300:], flush=True); continue
        try:
            r = subprocess.run(test, shell=True, capture_output=True, text=True, env=env, timeout=600)
            out = r.stdout + r.stderr
            if "error:" in out and "tests/test_" not in out.split("error:")[0][-200:] and "CHECK" not in out: pass
            ok = r.returncode != 0
            why = (out.strip().splitlines() or [""])[-1][:120]
        except subprocess.TimeoutExpired: ok = True; why = "hang"
        c += ok
        print("caught       " if ok else "NOT CAUGHT   ", name, "|", why, flush=True)
    finally:
        time.sleep(1.1); open(file, "w").write(src)
print("%d of %d caught" % (c, n))
