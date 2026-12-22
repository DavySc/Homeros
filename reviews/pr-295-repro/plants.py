# Runs plants in place in a built work tree: plants.py TREE FILE [name-filter]
# each line: name~make args~?~file~old~new (¶ is a newline); caught = make fails
import subprocess, sys, time, os
tree, pf = sys.argv[1], sys.argv[2]
flt = sys.argv[3] if len(sys.argv) > 3 else ""
env = dict(os.environ)
n = c = 0
for l in open(pf, encoding="utf-8").read().split("\n"):
    if not l.strip() or l.startswith("#") or flt not in l: continue
    f = l.split("~", 5)
    p = os.path.join(tree, f[3]); src = open(p, encoding="utf-8").read()
    old, new = f[4].replace("¶", "\n"), f[5].replace("¶", "\n")
    assert src.count(old) == 1, l
    open(p, "w", encoding="utf-8").write(src.replace(old, new))
    t = time.time()
    r = subprocess.run("nice -n 10 make -s " + f[1], shell=True, cwd=tree, capture_output=True, text=True, env=env)
    open(p, "w", encoding="utf-8").write(src)
    n += 1; c += r.returncode != 0
    out = (r.stdout + r.stderr).strip().split("\n")
    why = "did not compile" if any("error:" in x for x in out) and not any("FAIL" in x for x in out) else ""
    print(("CAUGHT " if r.returncode else "MISSED ") + f[0][:90], "%.0fs" % (time.time() - t), why, flush=True)
print(n, "plants,", c, "caught")
