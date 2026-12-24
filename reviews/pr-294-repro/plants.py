#!/usr/bin/env python3
# run the plants given on stdin (lines of tests/plants format) in the scratch tree, one after another
import sys, subprocess, os
tree = sys.argv[1]; out = open(sys.argv[2], "a")
for l in sys.stdin:
    l = l.rstrip("\n")
    if not l or l[0] == "#": continue
    name, target, prep, f, old, new = l.split("~", 5)
    old, new = old.replace("¶", "\n"), new.replace("¶", "\n")
    p = os.path.join(tree, f); s = open(p).read()
    if s.count(old) != 1: out.write("BROKEN %s\n" % name); out.flush(); continue
    open(p, "w").write(s.replace(old, new))
    try:
        r = subprocess.run("%s make -s %s" % ((prep + ";") if prep else "", target), shell=True, cwd=tree, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=900)
        log = r.stdout.decode(errors="replace"); rc = r.returncode
    except subprocess.TimeoutExpired as e:
        log = (e.stdout or b"").decode(errors="replace"); rc = -9
    finally:
        open(p, "w").write(s)
    import re
    cc = re.search(r"\.[ch]:\d+(:\d+)?: (fatal )?(error|warning):|undefined reference|ld returned", log)
    tail = [x for x in log.split("\n") if "FAIL" in x][:1] or [x for x in log.strip().split("\n") if x.strip()][-1:] or [""]
    out.write("%s  %s  | %s\n" % ("NOT CAUGHT" if rc == 0 else "BUILD?" if cc else "caught", name, tail[0][:160])); out.flush()
