import os, sys, time, tempfile, re
sys.path.insert(0, "tests")
from ptyrun import spawn, drain
d = tempfile.mkdtemp(); path = os.path.join(d, "f.txt")
os.environ["XDG_STATE_HOME"] = os.path.join(d, "state")
open(path, "w").write("a\nb\n")
pid, fd = spawn([sys.argv[1], "-t", path]); drain(fd, 1.0)
os.write(fd, b"ix\x1b"); drain(fd, 0.3); os.unlink(path); drain(fd, 0.5)
os.write(fd, b"u"); out = drain(fd, 1.5)
print(re.findall(rb"[EW]\d+:[^\x1b]*", out))
os.kill(pid, 9)
