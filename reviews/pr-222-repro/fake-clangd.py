#!/usr/bin/env python3
# scripted server for the PR 222 review: FAKE=words, DELAY=sec for workspace/symbol answers
import sys, json, os, threading
mode = os.environ.get("FAKE", "")
log = open("/tmp/rv/fake.log", "a")
I, O = sys.stdin.buffer, sys.stdout.buffer
lock = threading.Lock()
def send(o):
    b = json.dumps(o).encode()
    with lock:
        O.write(b"Content-Length: %d\r\n\r\n" % len(b) + b); O.flush()
    log.write("> " + json.dumps(o) + "\n"); log.flush()
def later(sec, o): threading.Timer(sec, send, [o]).start() if sec else send(o)
def rng(l, c, el, ec): return {"start": {"line": l, "character": c}, "end": {"line": el, "character": ec}}
last = None
BAD = {
 "nofrom": [{"fromRanges": [rng(1, 2, 1, 3)]}],
 "noranges": [{"from": {"name": "f", "uri": "URI", "range": rng(0,0,0,1)}}],
 "nouri": [{"from": {"name": "f"}, "fromRanges": [rng(1, 2, 1, 3)]}],
 "noname": [{"from": {"uri": "URI"}, "fromRanges": [rng(1, 2, 1, 3)]}],
 "fromnull": [{"from": None, "fromRanges": [rng(1, 2, 1, 3)]}],
 "strs": ["a", 1, None, [], {}],
 "rangesobj": [{"from": {"name": "f", "uri": "URI"}, "fromRanges": {"a": 1}}],
 "rangestr": [{"from": {"name": "f", "uri": "URI"}, "fromRanges": ["x", 3, None, {}, {"start": 1}, {"start": {"line": "q"}}]}],
 "obj": {"from": 1},
 "str": "calls",
 "num": 7,
 "numuri": [{"from": {"name": 5, "uri": 9}, "fromRanges": [rng(1, 2, 1, 3)]}],
}
while True:
    h = I.readline()
    if not h: break
    n = int(h.split(b":")[1]); I.readline()
    m = json.loads(I.read(n))
    log.write("< " + json.dumps(m) + "\n"); log.flush()
    me, id_, p = m.get("method"), m.get("id"), m.get("params", {})
    if me == "initialize":
        send({"jsonrpc": "2.0", "id": id_, "result": {"capabilities": {"textDocumentSync": 2, "workspaceSymbolProvider": True, "callHierarchyProvider": True, "hoverProvider": True}}})
    elif me == "textDocument/didOpen": last = p["textDocument"]["uri"]
    elif me == "workspace/symbol":
        q = p["query"]
        res = [{"name": "sym_%s_%s" % (q, id_), "kind": 12, "location": {"uri": last, "range": rng(0, 0, 0, 1)}}]
        if mode == "wsnull": res = None
        if mode == "wserr": send({"jsonrpc": "2.0", "id": id_, "error": {"code": -32603, "message": "index not ready"}}); continue
        if mode == "wsbad": res = [{"name": "x"}, "s", None, {"name": "y", "kind": "k", "location": 3}, {"kind": 12, "location": {"uri": last, "range": rng(0,0,0,1)}}, {"name": "]", "kind": 9999, "location": {"uri": last, "range": rng(0,0,0,1)}}]
        later(float(os.environ.get("DELAY", "0")), {"jsonrpc": "2.0", "id": id_, "result": res})
    elif me == "textDocument/prepareCallHierarchy":
        u = p["textDocument"]["uri"]
        it = {"name": "f", "kind": 12, "uri": u, "range": rng(0, 0, 0, 1), "selectionRange": rng(0, 0, 0, 1)}
        res = {"prepobj": it, "prepstr": "x", "prepstrs": ["x"], "prepnum": [3], "prepnull": [None]}.get(mode, [it])
        send({"jsonrpc": "2.0", "id": id_, "result": res})
    elif me and me.startswith("callHierarchy/"):
        u = (p.get("item") or {}).get("uri", last) if isinstance(p.get("item"), dict) else last
        res = json.loads(json.dumps(BAD.get(mode, [])).replace("URI", u or ""))
        if me.endswith("outgoingCalls"): res = json.loads(json.dumps(res).replace('"from"', '"to"'))
        send({"jsonrpc": "2.0", "id": id_, "result": res})
    elif me == "shutdown": send({"jsonrpc": "2.0", "id": id_, "result": None})
    elif me == "exit": break
    elif id_ is not None and me: send({"jsonrpc": "2.0", "id": id_, "result": None})
