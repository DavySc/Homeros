#!/usr/bin/env python3
# plants.py <checkout> <out>: each plant on stdin (tests/plants format) applied, test_sql_explore built and run alone
import sys, subprocess, os
tree = sys.argv[1]; out = open(sys.argv[2], "a")
line = subprocess.run("make -n test TESTS=sql_explore", shell=True, cwd=tree, capture_output=True, text=True).stdout
loop = [x for x in line.split("\n") if x.startswith("for t in sql_explore")][0]
for l in sys.stdin:
    l = l.rstrip("\n")
    if not l or l[0] == "#": continue
    name, target, prep, f, old, new = l.split("~", 5)
    old, new = old.replace("¶", "\n"), new.replace("¶", "\n")
    p = os.path.join(tree, f); s = open(p).read()
    if s.count(old) != 1: out.write("BROKEN(%d) %s\n" % (s.count(old), name)); out.flush(); continue
    open(p, "w").write(s.replace(old, new))
    try:
        b = subprocess.run("make -s build/san/homeros", shell=True, cwd=tree, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        if b.returncode: out.write("BUILD? %s | %s\n" % (name, b.stdout.decode()[-200:])); out.flush(); continue
        r = subprocess.run(loop, shell=True, cwd=tree, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=900)
        log = r.stdout.decode(errors="replace")
    finally:
        open(p, "w").write(s)
    bad = [x for x in log.split("\n") if "CHECK(" in x or "error:" in x][:1]
    out.write("%s  %s  | %s\n" % ("NOT CAUGHT" if r.returncode == 0 else "caught", name, (bad or [""])[0][:110])); out.flush()
subprocess.run("make -s build/san/homeros", shell=True, cwd=tree)
