# the same halts with netcoredbg (its MI): how long -exec-interrupt takes
import subprocess, sys, time, os, select
mode, n = sys.argv[1], int(sys.argv[2])
p = subprocess.Popen(['/tmp/ncdbg/bin/netcoredbg', '--interpreter=mi', '--', 'dotnet', __import__('os').path.abspath('app/bin/Debug/net8.0/App.dll'), mode], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, cwd='app')  # netcoredbg from nixpkgs (nix build of netcoredbg to /tmp/ncdbg)
buf = b''
def until(word, t):
    global buf
    end = time.time() + t
    while True:
        i = buf.find(word)
        if i >= 0:
            line = buf[i:buf.find(b'\n', i)]; buf = buf[i + len(word):]; return line.decode(errors='replace')
        left = end - time.time()
        if left <= 0: return None
        if select.select([p.stdout], [], [], left)[0]:
            d = os.read(p.stdout.fileno(), 65536)
            if not d: return 'eof'
            buf += d
def cmd(s): p.stdin.write(s.encode() + b'\n'); p.stdin.flush()
cmd('-exec-run'); until(b'^running', 20); until(b'*stopped', 30); cmd('-exec-continue'); until(b'^running', 10); time.sleep(1.5); ts = []; lines = {}
for i in range(n):
    t0 = time.time(); cmd('-exec-interrupt'); r = until(b'*stopped', 60); dt = time.time() - t0
    if r is None or r == 'eof': print(i, 'no stop in 60 s', r); break
    import re; m = re.search(r'line="(\d+)"', r); lines[m.group(1) if m else 'none'] = lines.get(m.group(1) if m else 'none', 0) + 1
    ts.append(dt); cmd('-exec-continue'); until(b'^running', 10); time.sleep(0.02)
ts.sort()
print('top frame lines', lines)
if ts: print(mode, 'netcoredbg interrupts', len(ts), 'median %.3f max %.3f s' % (ts[len(ts) // 2], ts[-1]))
cmd('-gdb-exit'); time.sleep(1); p.kill()
