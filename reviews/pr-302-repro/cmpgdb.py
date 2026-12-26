#!/usr/bin/env python3
"""cmpgdb.py PROBE EXE FILE LINE...: at the first stop on each line, every local and argument that both the debugger
(probe) and gdb show as a whole number or a floating one must be equal. Prints each difference, and how many the
debugger had no place for where gdb had a value."""
import re, subprocess, sys
probe, exe, file, lines = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4:]
num = re.compile(r"^-?\d+(\.\d+)?(e[+-]?\d+)?$")
same = differ = none = 0
for line in lines:
    g = subprocess.run(["gdb", "-q", "-batch", "-ex", "break %s:%s" % (file, line), "-ex", "run", "-ex", "info args", "-ex", "info locals", exe], capture_output=True, text=True, errors="replace", stdin=subprocess.DEVNULL).stdout
    if not re.search(r"Breakpoint 1, .*\b%s:%s\b" % (re.escape(file), line), g.replace("\n", " ")) and not re.search(r"^%s\t" % line, g, re.M): continue
    h = subprocess.run([probe, exe, "/" + file, line], capture_output=True, text=True, errors="replace", stdin=subprocess.DEVNULL, env={"ASAN_OPTIONS": "detect_leaks=0"}).stdout
    ours, theirs = {}, {}
    for l in h.split("--\n")[0].splitlines():
        m = re.match(r"^(\w+) = (.*?)  \[", l)
        if m and m.group(1) not in ours: ours[m.group(1)] = m.group(2)   # the innermost first
    for l in g.splitlines():
        m = re.match(r"^(\w+) = (.*)$", l)
        if m and m.group(1) not in theirs: theirs[m.group(1)] = re.sub(r" '.*'$", "", m.group(2))
    for k, v in theirs.items():
        o = ours.get(k)
        if o is None or "optimized out" in v: continue
        o1 = re.sub(r"^'.*' \((-?\d+)\)$", r"\1", o); o1 = re.sub(r"^\w+ \((-?\d+)\)$", r"\1", o1); o1 = {"true": "1", "false": "0"}.get(o1, o1)
        v1 = {"true": "1", "false": "0"}.get(v, v)
        if o == "it has no place here": none += 1; continue
        if num.match(o1) and num.match(v1):
            if float(o1) == float(v1) or abs(float(o1) - float(v1)) <= 1e-5 * abs(float(v1)): same += 1
            else: differ += 1; print("%s:%s: %s is %s, gdb says %s" % (exe, line, k, o, v))
print("%s: %d values equal to gdb's, %d differ, %d without a place where gdb has a value" % (exe, same, differ, none))
