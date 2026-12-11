# PR 235 review, final pass: pairs.py BOMBUS FIRSTS [--dialect D]
# Each line of FIRSTS, then on the next line a select with capitals in bare
# names and no spaces.  Says where the select is not formatted as it is alone,
# with and without a blank line or a comment between, at top level and in a
# begin .. end block.
import subprocess, sys
B, F = sys.argv[1:3]; A = sys.argv[3:]
P = "select Abc,B from Tbl where Abc<1"; G = "select Abc, B from Tbl where Abc < 1"
def run(t): return subprocess.run([B, "-q", *A, "-"], input=t.encode(), capture_output=True).stdout.decode()
bad = n = 0
for f in open(F).read().split("\n"):
    if not f: continue
    for name, text in (("next line", f + "\n" + P + "\n"), ("blank line", f + "\n\n" + P + "\n"), ("comment", f + "\n-- c\n" + P + "\n"),
                       ("in a block", "begin\n    " + f + "\n    " + P + "\nend\n"), ("upper", f.upper() + "\n" + P + "\n")):
        n += 1
        o = run(text)
        if G not in o:
            bad += 1; print("NOT FORMATTED (%s) | %s => %s" % (name, f, [l for l in o.split("\n") if "bc" in l.lower() and "tbl" in l.lower()][:1]))
print(n, "texts,", bad, "leave the select unformatted")
