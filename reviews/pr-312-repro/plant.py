#!/usr/bin/env python3
"""plant.py REPO check            every plant of tests/plants/*.txt applies exactly once
plant.py REPO run FILE [GREP]  each plant line of FILE (planted.sh's format), applied in REPO itself,
its make target run, the file put back; one line of verdict each"""
import glob, re, subprocess, sys
repo, mode = sys.argv[1], sys.argv[2]
def lines(path):
    for l in open(path, encoding="utf-8"):
        l = l.rstrip("\n")
        if l and not l.startswith("#"): yield l.split("~", 5)
if mode == "check":
    bad = n = 0
    for f in sorted(glob.glob(repo + "/tests/plants/*.txt")):
        for name, target, prep, file, old, new in lines(f):
            n += 1
            c = open(repo + "/" + file, encoding="utf-8").read().count(old.replace("¶", "\n"))
            if c != 1: bad += 1; print("BROKEN", c, f, name)
    print(n, "plants,", bad, "broken")
else:
    pat = sys.argv[4] if len(sys.argv) > 4 else ""
    for name, target, prep, file, old, new in lines(sys.argv[3]):
        if pat and not re.search(pat, name): continue
        p = repo + "/" + file
        s = open(p, encoding="utf-8").read()
        o, nw = old.replace("¶", "\n"), new.replace("¶", "\n")
        if s.count(o) != 1: print("BROKEN       ", name, flush=True); continue
        open(p, "w", encoding="utf-8").write(s.replace(o, nw))
        try:
            r = subprocess.run((prep + " && " if prep else "") + "timeout 900 make -s " + target, shell=True, cwd=repo, capture_output=True, text=True, errors="replace")
        finally:
            open(p, "w", encoding="utf-8").write(s)
        out = r.stdout + r.stderr
        why = [l for l in out.splitlines() if re.search(r"CHECK\(|FAIL|deadly signal|ERROR: ", l) and not re.search(r"\.[ch]:\d+(:\d+)?: (fatal )?(error|warning)", l)]
        cc = [l for l in out.splitlines() if re.search(r"\.[ch]:\d+(:\d+)?: (fatal )?(error|warning)|undefined reference", l)]
        v = "NOT CAUGHT   " if r.returncode == 0 else "BUILD BROKE  " if cc else "caught       " if why else "FAILED OTHER "
        print(v, name, "|", (cc or why or out.splitlines()[-1:] or [""])[0][:150], flush=True)
