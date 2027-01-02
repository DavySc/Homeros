# c/csyntax/*.json: what CompCert's own front end makes of the C, which the proofs read.
# usage: export.py FRONT: what `nix-build front.nix` made (or a directory with bin/bridge, compcert.ini and runtime/ of CompCert 3.17)
import hashlib, json, os, re, subprocess, sys
here = os.path.dirname(os.path.abspath(__file__)); root = os.path.normpath(here + "/../../..")
front = sys.argv[1]; out = here + "/c/csyntax"
used = set()
for unit in "u16", "main", "jr", "fl", "rl", "sq", "sp":
    src = root + "/src/lsp/u16.c" if unit == "u16" else f"{here}/c/{unit}.c"
    ask = {"root": front, "source": src, "preprocessor": [f"-I{root}/include", f"-I{root}/src", f"-I{root}/src/file", f"-I{root}/src/sql"], "language": [], "standard": "c18",
           "configuration": {"pic": False, "pie": False, "common": False, "optimization": "O0"}, "preprocessed": f"{out}/{unit}.i", "csyntax": f"{out}/{unit}.json"}
    r = subprocess.run([front + "/bin/bridge"], input=json.dumps(ask) + "\n", text=True, capture_output=True, env={**os.environ, "COMPCERT_CONFIG": front + "/compcert.ini"})
    if '"ok":true' not in r.stdout: sys.exit(f"{unit}: {r.stdout[:500]} {r.stderr[-500:]}")
    used |= {os.path.relpath(f, root) for f in re.findall(r'^# \d+ "([^"<]+)"', open(f"{out}/{unit}.i").read(), re.M) if os.path.realpath(f).startswith(root + "/")}
    os.remove(f"{out}/{unit}.i")
# what they were made of, for check.sh
with open(here + "/c/sources.sha256", "w") as f:
    for u in sorted(used): f.write(hashlib.sha256(open(f"{root}/{u}", "rb").read()).hexdigest() + "  " + u + "\n")
