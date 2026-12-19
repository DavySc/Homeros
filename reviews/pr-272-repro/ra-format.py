# time rust-analyzer's textDocument/formatting on FILE in ROOT: N requests after it is ready
import json, subprocess, sys, time, os
root, f, n = sys.argv[1], sys.argv[2], int(sys.argv[3])
p = subprocess.Popen(['rust-analyzer'], cwd=root, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
def send(m):
    b = json.dumps(m).encode()
    p.stdin.write(b'Content-Length: %d\r\n\r\n' % len(b) + b); p.stdin.flush()
def recv():
    h = b''
    while not h.endswith(b'\r\n\r\n'): h += p.stdout.read(1)
    n = int(h.split(b'Content-Length: ')[1].split(b'\r\n')[0])
    return json.loads(p.stdout.read(n))
def wait(i):
    while True:
        m = recv()
        if m.get('id') == i and 'method' not in m: return m
        if 'method' in m and 'id' in m: send({'jsonrpc': '2.0', 'id': m['id'], 'result': None})
uri = 'file://' + f
send({'jsonrpc': '2.0', 'id': 1, 'method': 'initialize', 'params': {'processId': os.getpid(), 'rootUri': 'file://' + root, 'capabilities': {}, 'initializationOptions': {'check': {'command': 'clippy'}}}})
wait(1)
send({'jsonrpc': '2.0', 'method': 'initialized', 'params': {}})
send({'jsonrpc': '2.0', 'method': 'textDocument/didOpen', 'params': {'textDocument': {'uri': uri, 'languageId': 'rust', 'version': 1, 'text': open(f).read()}}})
time.sleep(float(sys.argv[4]) if len(sys.argv) > 4 else 15)
ts = []
for k in range(n):
    t = time.time()
    send({'jsonrpc': '2.0', 'id': 10 + k, 'method': 'textDocument/formatting', 'params': {'textDocument': {'uri': uri}, 'options': {'tabSize': 4, 'insertSpaces': True}}})
    m = wait(10 + k)
    ts.append((time.time() - t) * 1000)
    if k == 0: print('edits', len(m.get('result') or []), 'error', m.get('error'))
    time.sleep(0.5)
print('ms', ' '.join('%.0f' % x for x in ts))
p.kill()
