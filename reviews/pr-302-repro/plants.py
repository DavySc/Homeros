#!/usr/bin/env python3
"""plants.py LIST [PATTERN]: in a copy of the repository (the current folder), applies each plant of LIST whose target
is `test TESTS=debug_...` (and whose name matches PATTERN), builds those tests against the engine's sources alone with
the check's flags, runs them, and puts the file back. A plant is caught when a test fails; one that does not compile
is reported as such."""
import glob, os, re, subprocess, sys
E = [f for f in glob.glob("src/debug/engine/*.c") if os.path.basename(f) not in ("ask.c", "queue.c", "session.c")]
flags = "-std=c17 -D_DEFAULT_SOURCE -Wall -Wextra -Werror -Iinclude -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all".split()
pattern = sys.argv[2] if len(sys.argv) > 2 else ""
for line in open(sys.argv[1], encoding="utf-8"):
    if line.startswith("#") or not line.strip(): continue
    name, target, prep, file, old, new = line.rstrip("\n").split("~", 5)
    m = re.match(r"test TESTS=(.*)$", target)
    if not m or not re.search(pattern, name) or not all(t.startswith("debug_") for t in m.group(1).split()): continue
    s = open(file).read(); old = old.replace("¶", "\n"); new = new.replace("¶", "\n")
    if s.count(old) != 1: print("BROKEN        " + name, flush=True); continue
    open(file, "w").write(s.replace(old, new))
    try:
        verdict = "NOT CAUGHT   "
        for t in m.group(1).split():
            c = subprocess.run(["gcc"] + flags + ["-o", "/tmp/plant_" + t, "tests/test_%s.c" % t] + E, capture_output=True, text=True)
            if c.returncode: verdict = "no build     "; why = c.stderr.splitlines()[0]; break
            try: r = subprocess.run(["/tmp/plant_" + t], capture_output=True, text=True, errors="replace", timeout=600, stdin=subprocess.DEVNULL)
            except subprocess.TimeoutExpired: verdict = "caught       "; why = "ran 600 s"; break
            if r.returncode:
                out = (r.stdout + r.stderr).splitlines()
                why = next((l for l in reversed(out) if re.search(r"CHECK|FAIL|ERROR|runtime error| is .*, not |differ|agree", l)), out[-1] if out else "?")
                verdict = "caught       "; break
        print(verdict + name + ("" if verdict.startswith("NOT") else "   : " + why[:130]), flush=True)
    finally:
        open(file, "w").write(s)
