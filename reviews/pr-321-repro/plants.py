#!/usr/bin/env python3
# plants.py <checkout> <out>: each plant on stdin (tests/plants format; target "test TESTS=name") applied, that test built and run alone
import sys, subprocess, os, re
tree = sys.argv[1]; out = open(sys.argv[2], "a")
for l in sys.stdin:
    l = l.rstrip("\n")
    if not l or l[0] == "#": continue
    name, target, prep, f, old, new = l.split("~", 5)
    old, new = old.replace("¶", "\n"), new.replace("¶", "\n")
    t = re.search(r"TESTS=(\S+)", target).group(1)
    line = subprocess.run("make -n test TESTS=" + t, shell=True, cwd=tree, capture_output=True, text=True).stdout
    loop = [x for x in line.split("\n") if x.startswith("for t in " + t)][0]
    p = os.path.join(tree, f); s = open(p).read()
    if s.count(old) != 1: out.write("BROKEN(%d) %s\n" % (s.count(old), name)); out.flush(); continue
    open(p, "w").write(s.replace(old, new))
    try:
        b = subprocess.run("make -s build/san/homeros", shell=True, cwd=tree, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        if b.returncode: out.write("BUILD? %s | %s\n" % (name, b.stdout.decode()[-200:])); out.flush(); continue
        try:
            r = subprocess.run(loop, shell=True, cwd=tree, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=900)
            log = r.stdout.decode(errors="replace"); rc = r.returncode
        except subprocess.TimeoutExpired:
            log = "CHECK(timeout)"; rc = 1
    finally:
        open(p, "w").write(s)
    bad = [x for x in log.split("\n") if "CHECK(" in x or "error:" in x or "differ" in x and " 0 differ" not in x][:1]
    out.write("%s  %s  | %s\n" % ("NOT CAUGHT" if rc == 0 else "caught", name, (bad or [""])[0][:130])); out.flush()
subprocess.run("make -s build/san/homeros", shell=True, cwd=tree)
out.write("END\n")
