import subprocess, sys, re
src = open('gen.py').read().split("out = subprocess.run")[0]
sys.argv = ["gen.py"] + sys.argv[1:]
exec(src)
def run(b): return subprocess.run([b], input=("\0".join(scripts) + "\0").encode(), capture_output=True).stdout.decode().split("\n")
def strip(t):
    while True:
        t = t.lstrip()
        if t.startswith("--"): t = t[t.find("\n") + 1:] if "\n" in t else ""
        elif t.startswith("/*"):
            d, i = 1, 2
            while i < len(t) and d:
                if t[i:i+2] == "*/": d -= 1; i += 2
                elif t[i:i+2] == "/*": d += 1; i += 2
                else: i += 1
            t = t[i:]
        else: return t
new, old = run("./cuts"), run("./cuts0")
ne = oe = worse = net = 0
for s, w, a, b in zip(scripts, wants, new, old):
    sb = s.encode()
    wb = [len(s[:x].encode()) for x in w]
    ga, gb = [int(x) for x in a.split()], [int(x) for x in b.split()]
    ea, eb = [x for x in ga if x not in wb and x != len(sb)], [x for x in gb if x not in wb and x != len(sb)]
    ne += bool(ea); oe += bool(eb); worse += bool(ea) and not eb
    if ea:
        starts = [0] + [x + 1 for x in ga[:-1]]
        net += any(re.match(r"(END|ELSE|ELSEIF|UNTIL|WHEN|THEN|DO)\b", strip(sb[x:].decode())) for x in starts)
print(f"{' '.join(sys.argv[3:])}: PR cuts early in {ne}, base in {oe}; PR early where base is not: {worse}; of PR's early ones, {net} have a piece that starts with END, ELSE, ELSEIF, UNTIL, WHEN, THEN or DO")
