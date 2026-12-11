#!/usr/bin/env python3
# a scripted language server for the review: behaviour chosen by $FAKE (comma-separated words)
import sys, json, os, time, threading
mode = set(os.environ.get("FAKE", "").split(","))
log = open("/tmp/rv/fake.log", "a")
I, O = sys.stdin.buffer, sys.stdout.buffer
lock = threading.Lock()
def send(o):
    b = json.dumps(o).encode()
    with lock:
        O.write(b"Content-Length: %d\r\n\r\n" % len(b) + b); O.flush()
    log.write("> " + json.dumps(o) + "\n"); log.flush()
def later(sec, o): threading.Timer(sec, send, [o]).start()
def rng(l, c, el, ec): return {"start": {"line": l, "character": c}, "end": {"line": el, "character": ec}}
def uri_of(name, base): return base.rsplit("/", 1)[0] + "/" + name
ver = {}
while True:
    h = I.readline()
    if not h: break
    n = int(h.split(b":")[1]); I.readline()
    raw = I.read(n)
    try: m = json.loads(raw)
    except Exception as e:
        log.write("BAD JSON %r\n" % raw); log.flush(); continue
    log.write("< " + json.dumps(m) + "\n"); log.flush()
    me, id_, p = m.get("method"), m.get("id"), m.get("params", {})
    if me == "initialize":
        send({"jsonrpc": "2.0", "id": id_, "result": {"capabilities": {"textDocumentSync": 2, "completionProvider": {"triggerCharacters": [".", ">", ":"]},
              "signatureHelpProvider": {"triggerCharacters": ["(", ","]}, "renameProvider": True, "codeActionProvider": True, "executeCommandProvider": {"commands": ["tweak"]}, "hoverProvider": True}}})
    elif me in ("textDocument/didOpen", "textDocument/didChange"):
        ver[p["textDocument"]["uri"]] = p["textDocument"].get("version")
    elif me == "textDocument/rename":
        u = p["textDocument"]["uri"]; nn = p["newName"]
        if "err" in mode: send({"jsonrpc": "2.0", "id": id_, "error": {"code": -32602, "message": "no rename here"}}); continue
        if "null" in mode: send({"jsonrpc": "2.0", "id": id_, "result": None}); continue
        e_here = [{"range": rng(0, 4, 0, 10), "newText": nn}, {"range": rng(2, 23, 2, 29), "newText": nn}]
        e_b = [{"range": rng(0, 4, 0, 10), "newText": nn}, {"range": rng(1, 24, 1, 30), "newText": nn}, {"range": rng(1, 36, 1, 42), "newText": nn}]
        if "changes" in mode: res = {"changes": {u: e_here, uri_of("b.c", u): e_b}}
        else: res = {"documentChanges": [{"textDocument": {"uri": u, "version": ver.get(u)}, "edits": e_here},
                                          {"textDocument": {"uri": uri_of("b.c", u), "version": None}, "edits": e_b}]}
        o = {"jsonrpc": "2.0", "id": id_, "result": res}
        later(float(os.environ.get("DELAY", "0")), o)
    elif me == "textDocument/codeAction":
        u = p["textDocument"]["uri"]
        acts = [{"title": "Edit only", "kind": "quickfix", "edit": {"changes": {u: [{"range": rng(0, 0, 0, 0), "newText": "/* one */\n"}]}}},
                {"title": "Edit then command", "kind": "refactor", "edit": {"changes": {u: [{"range": rng(0, 0, 0, 0), "newText": "/* two */\n"}]}},
                 "command": {"title": "t", "command": "tweak", "arguments": [{"file": u, "sel": "x"}]}},
                {"title": "Command only", "command": "tweak", "arguments": [{"file": u}]},
                {"title": "Zeta action"}, {"title": "Alpha action"}]
        if "many" in mode: acts += [{"title": "Action %d" % i} for i in range(40)]
        send({"jsonrpc": "2.0", "id": id_, "result": acts})
    elif me == "workspace/executeCommand":
        u = p["arguments"][0]["file"]
        send({"jsonrpc": "2.0", "id": 9000, "method": "workspace/applyEdit", "params": {"edit": {"changes": {u: [{"range": rng(0, 0, 0, 0), "newText": "/* cmd */\n"}]}}}})
        send({"jsonrpc": "2.0", "id": id_, "result": None})
    elif me == "textDocument/completion":
        l, c = p["position"]["line"], p["position"]["character"]
        items = [{"label": " alpha(int v)", "filterText": "alpha", "kind": 3, "detail": "int", "insertTextFormat": 2, "sortText": "b",
                  "textEdit": {"range": rng(l, int(os.environ.get("TESTART", "0")), l, c), "newText": "alpha(${1:int v})"},
                  "additionalTextEdits": [{"range": rng(int(os.environ.get("ADDL", "0")), 0, int(os.environ.get("ADDL", "0")), 0), "newText": "#include <alpha.h>\n"}]},
                 {"label": "alpine", "kind": 6, "sortText": "a"}]
        later(float(os.environ.get("DELAY", "0")), {"jsonrpc": "2.0", "id": id_, "result": {"isIncomplete": "inc" in mode, "items": items}})
    elif me == "textDocument/signatureHelp":
        send({"jsonrpc": "2.0", "id": id_, "result": {"signatures": [{"label": "f(int a)", "documentation": "first doc", "parameters": [{"label": "int a", "documentation": "param a doc"}]},
              {"label": "f(int a, char b)", "documentation": {"kind": "markdown", "value": "second **doc**"}, "parameters": [{"label": [2, 7], "documentation": "pa"}, {"label": [9, 15], "documentation": "param b doc"}]}],
              "activeSignature": 1, "activeParameter": 1}})
    elif me == "textDocument/hover":
        send({"jsonrpc": "2.0", "id": id_, "result": {"contents": {"kind": "markdown", "value": "```c\nf(int a, char b)\n```\nsecond **doc**\nparam b doc"}}})
    elif me == "shutdown": send({"jsonrpc": "2.0", "id": id_, "result": None})
    elif me == "exit": break
    elif id_ is not None and me: send({"jsonrpc": "2.0", "id": id_, "result": None})
