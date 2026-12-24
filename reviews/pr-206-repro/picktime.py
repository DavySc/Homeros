"""review of PR 206. usage: picktime.py BINARY TREE [PATHDIR] [KEYS]: SPC ff, the prompt
keys typed at once; prints when the picker's n/m count (read off the drawn screen) first shows and last changes"""
import os, sys, time, select, pty, tempfile, signal, re, fcntl, termios, struct, pyte
binary, tree = sys.argv[1], sys.argv[2]
d = tempfile.mkdtemp(prefix="rv206p-")
os.environ["XDG_STATE_HOME"] = d + "/.state"; os.environ["XDG_DATA_HOME"] = d + "/.data"; os.environ["PATH"] = sys.argv[3] if len(sys.argv) > 3 else "/nonexistent"
keys = sys.argv[4].encode() if len(sys.argv) > 4 else b""
os.chdir(tree)
pid, fd = pty.fork()
if pid == 0: os.execv(binary, [binary, "-t"])
fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack("HHHH", 40, 120, 0, 0))
scr = pyte.Screen(120, 40); st = pyte.ByteStream(scr)
select.select([fd], [], [], 5); time.sleep(0.5)
while select.select([fd], [], [], 0.2)[0]: st.feed(os.read(fd, 65536))
t0 = time.time(); os.write(fd, b" ff" + keys)
last = None; seen = []; lastt = t0
while time.time() - t0 < float(os.environ.get("MAXT", "90")):
    if select.select([fd], [], [], 0.02)[0]:
        st.feed(os.read(fd, 65536))
        m = re.findall(r"(\d+)/(\d+)", "\n".join(scr.display))
        if m and m[0] != last: last = m[0]; seen.append((time.time() - t0, m[0])); lastt = time.time()
    elif time.time() - lastt > 4: break
print("first count %.3f s %s; last change %.3f s %s; %d changes" % (seen[0][0], seen[0][1], seen[-1][0], seen[-1][1], len(seen)) if seen else "no count seen")
if os.environ.get("SHOW"): print("\n".join(l.rstrip() for l in scr.display if l.strip()))
os.kill(pid, signal.SIGKILL); os.waitpid(pid, 0)
