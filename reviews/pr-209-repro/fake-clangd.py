#!/usr/bin/env python3
import sys, json, os
I, O = sys.stdin.buffer, sys.stdout.buffer
log = open("/tmp/rp/fake.log", "a")
def send(o):
    b = json.dumps(o).encode(); O.write(b"Content-Length: %d\r\n\r\n" % len(b) + b); O.flush()
def rng(l, c, el, ec): return {"start": {"line": l, "character": c}, "end": {"line": el, "character": ec}}
while True:
    h = I.readline()
    if not h: break
    n = int(h.split(b":")[1]); I.readline()
    m = json.loads(I.read(n)); log.write(json.dumps(m)[:600] + "\n"); log.flush()
    me, id_, p = m.get("method"), m.get("id"), m.get("params", {})
    if me == "initialize": send({"jsonrpc": "2.0", "id": id_, "result": {"capabilities": {"textDocumentSync": 2}}})
    elif me == "textDocument/didOpen":
        td = p["textDocument"]
        ds = json.load(open(os.environ.get("DIAGS", "/tmp/rp/diags.json")))
        send({"jsonrpc": "2.0", "method": "textDocument/publishDiagnostics", "params": {"uri": td["uri"], "version": td["version"], "diagnostics": ds}})
    elif me == "shutdown": send({"jsonrpc": "2.0", "id": id_, "result": None})
    elif me == "exit": break
    elif id_ is not None and me: send({"jsonrpc": "2.0", "id": id_, "result": None})
