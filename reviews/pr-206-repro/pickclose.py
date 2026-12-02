import os, sys
from h import run
def setup(d): os.chdir("/tmp/rv206big")
r = run(setup, [b" ff", b"\x1b\x1b", 0.3, b" ff", b"g05", b"\x1b\x1b", b" ff", 3.0, "shot", b"\x1b\x1b", b" e", 0.5, "shot"], env={"PATH": "/nonexistent"}, wait=0.02, rows=30, cols=100)
print("dead", r["dead"], "san", r["san"])
import re
print(re.findall(r"\d+/\d+", r["shots"][0])[:2]); print(r["shots"][1].split("\n")[1][:40])
if r["san"]:
    raw = r["raw"].decode("utf8","replace"); i = raw.find("ERROR"); print(raw[i-200:i+800])
