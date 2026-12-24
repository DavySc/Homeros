#!/usr/bin/env python3
"""PR 319 review: answers for probe.c, in tests/fuzz_forge/'s format.
usage: gen.py CASE OUT"""
import json, os, sys
RS = "\x1e"
def ans(body, code=200):
    return (body if isinstance(body, (str, bytes)) else json.dumps(body)), code
def pack(first, width, answers):
    out = bytes([first, width - 10])
    for body, code in answers:
        out += (body if isinstance(body, bytes) else body.encode()) + f"{RS}{os.environ.get('PROBE_MARK', '')}{code:03}\n".encode()
    return out
T = "2026-12-24T10:%02d:00Z"
SHA, GOOD = "0123456789abcdef0123456789abcdef01234567", "89abcdef0123456789abcdef0123456789abcdef"
def run(): return ans({"name": "ci", "head_branch": "main", "head_sha": SHA, "status": "completed", "conclusion": "failure", "workflow_id": 7,
                       "created_at": T % 20, "run_started_at": T % 20, "updated_at": T % 30})
def job(i, name, how="failure"):
    at = {"started_at": T % 21, "completed_at": T % 26}
    return dict(at, id=i, name=name, status="completed", conclusion=how, steps=[dict(at, name="Run make test", status="completed", conclusion=how)])
def good(): return ans({"workflow_runs": [{"head_sha": GOOD, "updated_at": "2026-12-21T10:00:00Z"}]})
def stamp(lines): return "".join(f"2026-12-24T10:39:00.1234567Z {l}\r\n" for l in lines)
def github(logs, tail=()):
    """a failed run with one failed job per log"""
    return pack(3, 110, [run(), ans({"jobs": [job(70 + i, f"job{i}") for i in range(len(logs))]}), good(), *[ans(l) for l in logs], *tail])
COMMITS = ans("0123456\x1fClose the month faster\x1fAnna\x1f1798100000\n")

case, out = sys.argv[1], sys.argv[2]
if case == "mark":
    # the first job's log holds the mark and a second answer of its own making
    fake = stamp(["src/git/forge.h:2:1: error: this error is not in job 2's log"])
    data = github([stamp(["all fine here"]) + RS + "200\n" + fake, stamp(["src/git/build.c:3:1: error: the real error of job 2"])], [COMMITS])
elif case == "big":
    n = int(sys.argv[3])       # MB of ordinary lines, one error at the end
    line = "  CC src/core/draw.c -O2 -Wall -Wextra -Werror -Iinclude -o build/gcc/o/src/core/draw.o"
    data = github([stamp([line] * (n * 1000000 // (len(line) + 31))) + stamp(["src/git/forge.h:4:9: error: 'totl' undeclared"])], [COMMITS])
elif case == "slashes":
    n = int(sys.argv[3])       # lines that say error and name places that are no file here, each a deep path
    path = "/".join(["node_modules"] * 300)
    data = github([stamp([f"error {path}/a.js:1:1 {path}/b.js:2:2 {path}/c.js:3:3"] * n)], [COMMITS])
elif case == "longline":
    n = int(sys.argv[3])       # one line of n places, none a file here (a minified bundle's stack, a test's dump)
    data = github([stamp(["error " + " ".join(f"x{i}.js:1:{i}" for i in range(n))])], [COMMITS])
elif case == "biglog":
    n = int(sys.argv[3])       # the log screen on n MB
    line = "  CC src/core/draw.c -O2 -Wall -Wextra -Werror -Iinclude -o build/gcc/o/src/core/draw.o"
    data = pack(4, 110, [ans(stamp([line] * (n * 1000000 // (len(line) + 31))))])
elif case == "tree":
    # the first error's path is a directory in the built commit: cat-file answers "tree"
    log = stamp(["src/git/forge.h:1:1: error: first", "src/git/build.c:2:1: error: second"])
    cat = f"{GOOD} tree 35\n100644 forge.h\0" + "\x01" * 20 + f"\n{GOOD} blob 12\nuno\ndos\ntres\n"
    data = github([log], [COMMITS, ans(cat)])
elif case == "lines":
    log = stamp(["src/git/forge.h:99999999999999999999:1: error: far", "src/git/forge.h:2147483648:4294967296: error: wide",
                 "error: \xff\xfe bad bytes src/git/forge.h:1", "FAILED src/git/forge.h(2,3): error CS1002: ; expected",
                 "   at X.Y() in D:\\a\\1\\s\\src\\git\\build.c:line 3 failed", "error in .git/config:1", "panic: ../../../../etc/passwd:1: x"])
    data = github([log], [COMMITS])
elif case == "tests":
    # Azure DevOps: one test run whose answer holds the 40 results the question's $top lets through
    build = ans({"definition": {"id": 7, "name": "nightly"}, "sourceBranch": "refs/heads/main", "sourceVersion": SHA, "status": "completed", "result": "failed",
                 "queueTime": T % 20, "startTime": T % 20, "finishTime": T % 30})
    rec = lambda i, up, kind, name, **more: dict({"id": i, "parentId": up, "type": kind, "name": name, "state": "completed", "result": "failed",
                 "startTime": T % 21, "finishTime": T % 29, "log": {"id": 12}}, **more)
    line = ans({"records": [rec("s1", None, "Stage", "All", identifier="Test"), rec("p1", "s1", "Phase", "x"), rec("j1", "p1", "Job", "Linux"), rec("t1", "j1", "Task", "Test")]})
    results = ans({"value": [{"testCaseTitle": f"Case {i}", "errorMessage": "no"} for i in range(40)]})
    data = pack(3 + 128, 110, [build, line, ans({"value": []}), ans(stamp(["nothing"])), ans({"value": [{"id": 5}]}), results])
with open(out, "wb") as f: f.write(data)
