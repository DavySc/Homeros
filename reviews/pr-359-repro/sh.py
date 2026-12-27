# What the action's input does when the agent pane shows a shell (Claude killed,
# its status record left): typed question, bracketed paste of the context, Enter.
import os, pty, select, time, sys
pid, fd = pty.fork()
if not pid:
    os.chdir('/tmp/r/shell'); os.execvpe('bash', ['bash', '--norc', '-i'], dict(os.environ, PS1='$ ', TERM='xterm'))
def run(t):
    e = time.time() + t; out = b''
    while time.time() < e:
        if select.select([fd], [], [], .05)[0]:
            try: out += os.read(fd, 65536)
            except OSError: break
    return out
run(1)
ctx = 'clean.sh:2\ntouch ran\n'
bp = sys.argv[1] == 'bracketed'
os.write(fd, b' why does this fail? ' + (b'\x1b[200~' if bp else b'') + ctx.encode().replace(b'\n', b'\r') + (b'\x1b[201~' if bp else b'') + b'\r')
print(run(2).decode(errors='replace'))
os.kill(pid, 9)
