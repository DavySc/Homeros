#!/usr/bin/env python3
"""review of PR 299: every plant of tests/plants/file.txt whose check is
test_file_journal, run against the test built directly (the same sanitizer
flags as make test, without its pty tail).  plants.py REPO [extra plants file]"""
import os, shutil, subprocess, sys, tempfile
repo = sys.argv[1]
lines = [l.rstrip("\n") for f in [repo + "/tests/plants/file.txt"] + sys.argv[2:] for l in open(f)]
SRC = "src/file/journal.c src/file/state.c src/file/file.c src/file/eol.c src/loop/loop.c src/loop/timer.c src/str/str.c src/text/text.c".split()
n = bad = 0
for l in lines:
    if not l or l[0] == "#": continue
    name, target, prep, file, old, new = l.split("~", 5)
    if "TESTS=file_journal" not in target or file not in SRC + ["tests/test_file_journal.c"]: continue
    n += 1
    d = tempfile.mkdtemp()
    for x in ("include", "src", "tests"): shutil.copytree(f"{repo}/{x}", f"{d}/{x}", ignore=shutil.ignore_patterns("debug", "fuzz_*", "*.json"))
    s = open(f"{d}/{file}").read(); o = old.replace("¶", "\n")
    assert s.count(o) == 1, name
    open(f"{d}/{file}", "w").write(s.replace(o, new.replace("¶", "\n")))
    c = subprocess.run(["gcc", "-std=c17", "-D_DEFAULT_SOURCE", "-Wall", "-Wextra", "-Iinclude", "-O1", "-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-o", "t", "tests/test_file_journal.c"] + SRC, cwd=d, capture_output=True, text=True)
    if c.returncode: print("BUILD FAILS  ", name, c.stderr[:200]); bad += 1; continue
    try: r = subprocess.run(["./t"], cwd=d, capture_output=True, text=True, timeout=300, env=dict(os.environ, XDG_STATE_HOME=d + "/state")); out = r.stdout + r.stderr; rc = r.returncode
    except subprocess.TimeoutExpired: out, rc = "CHECK( timeout", 1
    why = [x for x in out.splitlines() if "CHECK(" in x or "ERROR" in x or "runtime error" in x]
    if rc and why: print("caught       ", name, "|", why[0][:90])
    else: print("NOT CAUGHT   ", name, rc); bad += 1
    shutil.rmtree(d)
print(n, "plants,", bad, "not caught")
