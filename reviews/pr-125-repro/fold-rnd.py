import random, subprocess, sys, os, shutil, re
seed, n = int(sys.argv[1]), int(sys.argv[2])
R = random.Random(seed)
T = ["6G2za","3J","dj","d}","dw","2Gzc","4Gzc","9Gzc","zo","zc","j","k","dd","dd","J","J","ox~","Ox~","p","yy","u","x","3G","8G","G","ddp","2dd"]
def nv(keys, tag):
    f = f"w{tag}.h"; shutil.copy("tsu/k.h", f)
    o = subprocess.run(["nvim","--headless","--clean","-c","luafile tsu/t3.lua"], env=dict(os.environ, KEYS=keys, F=f), capture_output=True, text=True, timeout=120)
    return [re.sub(r"/-?\d+", "", m) for m in re.findall(r"\S*\+later \d+ (?:-?\d+/-?\d+ ?)*", (o.stdout + o.stderr).replace("\r", "\n"))]
def ours(b, keys, tag):
    f = f"o{tag}.h"; shutil.copy("tsu/k.h", f)
    o = subprocess.run([b, f] + keys.split(" "), capture_output=True, text=True, timeout=120)
    if o.returncode: return ["CRASH " + o.stderr[-300:]]
    return [re.sub(r"/-?\d+", "", l) for l in o.stdout.split("\n") if "+later" in l.split(" ")[0]]
norm = lambda L: [" ".join(x.split()) for x in L]
bad = {"j0": 0, "j1": 0}
for i in range(n):
    keys = " ".join(R.choice(T) for _ in range(R.randint(3, 7)))
    a = norm(nv(keys, seed))
    for d in ("j0", "j1"):
        b = norm(ours(f"/home/claude/{d}/build/san/test_zzu", keys, seed))
        # nvim prefixes junk before the step name; compare from the '+later' on
        cut = lambda L: [x[x.index("+later"):] for x in L]
        if cut(a) != cut(b):
            bad[d] += 1
            k = next((j for j in range(min(len(a), len(b))) if cut(a)[j] != cut(b)[j]), min(len(a), len(b)))
            print(f"DIFF {d} case {i} [{keys}] step {k}\n   nvim {cut(a)[k] if k < len(a) else None}\n   ours {cut(b)[k] if k < len(b) else None}", flush=True)
print(f"seed {seed}: {n} cases; differ without the commit {bad['j0']}, with it {bad['j1']}")
