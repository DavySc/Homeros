#!/usr/bin/env python3
"""Every plant in tests/plants/*.txt applies exactly once: run from the checkout."""
import glob, sys
bad = n = 0
for f in sorted(glob.glob("tests/plants/*.txt")):
    for i, line in enumerate(open(f, encoding="utf-8"), 1):
        line = line.rstrip("\n")
        if not line or line.startswith("#"):
            continue
        p = line.split("~", 5)
        if len(p) < 6:
            continue
        n += 1
        try:
            text = open(p[3], encoding="utf-8", errors="surrogateescape").read()
        except OSError:
            print(f"{f}:{i}: no file {p[3]}"); bad += 1; continue
        c = text.count(p[4].replace("¶", "\n"))
        if c != 1:
            print(f"{f}:{i}: {c} times: {p[0]}"); bad += 1
print(n, "plants,", bad, "not once")
sys.exit(bad > 0)
