# cmp.py OLD NEW LIST DIALECT: run both CLIs (format, then --lint) on each file; count differences
import subprocess, sys
from concurrent.futures import ThreadPoolExecutor
old, new, lst, d = sys.argv[1:5]
da = [] if d == "tsql" else ["--dialect", d]
def run(exe, data, *a):
    try: r = subprocess.run([exe, *a, *da, "-"], input=data, capture_output=True, timeout=120); return r.returncode, r.stdout, r.stderr
    except subprocess.TimeoutExpired: return "timeout", b"", b""
def one(f):
    data = open(f, "rb").read()
    out = []
    for a in ([], ["--lint"]):
        o, n = run(old, data, *a), run(new, data, *a)
        out.append((o != n, o[0], n[0]))
    return f, out
diff, crash = [], []
with ThreadPoolExecutor(4) as ex:
    for f, out in ex.map(one, [l.strip() for l in open(lst)]):
        if any(x[0] for x in out): diff.append((f, out))
        if any(not isinstance(c, int) or c < 0 or c > 2 for x in out for c in x[1:]): crash.append((f, out))
print(lst, d, "files", sum(1 for _ in open(lst)), "differ", len(diff), "crash/timeout", len(crash))
for f, out in diff[:20] + crash[:20]: print(" ", f, out)
