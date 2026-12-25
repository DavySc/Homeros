import sys, glob, os
root = sys.argv[1]; bad = 0; n = 0
for f in sorted(glob.glob(os.path.join(root, "tests/plants/*.txt"))):
    for i, line in enumerate(open(f, encoding="utf-8"), 1):
        line = line.rstrip("\n")
        if not line or line.startswith("#"): continue
        p = line.split("~", 5)
        if len(p) < 6: print("short", f, i); bad += 1; continue
        n += 1
        old = p[4].replace("¶", "\n")
        try: s = open(os.path.join(root, p[3]), encoding="utf-8", errors="surrogateescape").read()
        except OSError as e: print("nofile", f, i, p[3]); bad += 1; continue
        c = s.count(old)
        if c != 1: print("count", c, os.path.basename(f), i, p[0][:70]); bad += 1
print(n, "plants,", bad, "do not apply once")
