#!/usr/bin/env python3
"""Review of PR 314: the story screen on a site's real answers, read without a
login.  real.py SHOW ORG PROJECT ID [WIDTH]: asks what show.c says the screen
asks, round by round, with curl, and prints the page.  Only public projects."""
import json, re, subprocess, sys, tempfile
show, org, proj, wid = sys.argv[1:5]
w = sys.argv[5] if len(sys.argv) > 5 else "100"
seed = b"\x80N"; done = 0
def run():
    with tempfile.NamedTemporaryFile(delete=False) as f: f.write(seed)
    return subprocess.run([show, f.name, "1", wid, w], capture_output=True).stdout.decode(errors="replace")
while True:
    out = run()
    qs = []
    for block in re.split(r"^--- round .*\n", out.split("--- page")[0], flags=re.M)[1:]:
        for m in re.finditer(r'^url = "(.*)"\n(?:header = "(.*)"\ndata = "(.*)"\n)?', block, flags=re.M):
            qs.append((m.group(1), m.group(3)))
    if len(qs) <= done: break
    for url, data in qs[done:]:
        url = url.replace("/acme/web/", f"/{org}/{proj}/").replace("/acme/", f"/{org}/")
        cmd = ["curl", "-s", "-m", "60", "-w", "\x1e%{http_code}\n", url]
        if data: cmd += ["-H", "Content-Type: application/json", "-d", data.encode().decode("unicode_escape")]
        seed += subprocess.run(cmd, capture_output=True).stdout
    done = len(qs)
print(f"{done} questions, {len(seed)} bytes of answers")
print(out[out.index("--- page"):])
