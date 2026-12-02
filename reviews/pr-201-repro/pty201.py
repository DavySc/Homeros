"""PR 201 review: the editor itself against the server without TLS (port
5433).  pty201.py HOMEROS-BINARY WORD name=keys...: WORD is the line's
optional word ("" or trust); each step's screen is printed."""
import os, pty, sys, time, select, pyte, tempfile, fcntl, termios, struct
d = tempfile.mkdtemp(prefix="sqlpty")
os.makedirs(d + "/homeros"); os.makedirs(d + "/w")
open(d + "/homeros/sql", "w").write("plainsrv pg 127.0.0.1:5433 postgres - %s pass=Homeros_Test1\n" % sys.argv[2])
os.chmod(d + "/homeros/sql", 0o600)
open(d + "/w/q.sql", "w").write("select 42 as answer, current_database() as db\n")
env = dict(os.environ, XDG_CONFIG_HOME=d, XDG_STATE_HOME=d, TERM="xterm-256color", HOME=d)
pid, fd = pty.fork()
if pid == 0:
    os.chdir(d + "/w")
    fcntl.ioctl(0, termios.TIOCSWINSZ, struct.pack("HHHH", 30, 100, 0, 0))
    os.execve(sys.argv[1], [sys.argv[1], "q.sql"], env)
fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack("HHHH", 30, 100, 0, 0))
scr = pyte.Screen(100, 30); st = pyte.ByteStream(scr)
def pump(t):
    end = time.time() + t
    while time.time() < end:
        r, _, _ = select.select([fd], [], [], 0.05)
        if r:
            try: st.feed(os.read(fd, 65536))
            except OSError: return
pump(1.5)
for step in sys.argv[3:]:
    name, keys = step.split("=", 1)
    os.write(fd, keys.encode().decode("unicode_escape").encode("latin1"))
    pump(2.0)
    print("=" * 30, name)
    for l in scr.display:
        if l.strip(): print(l.rstrip())
