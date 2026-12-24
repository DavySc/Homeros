#!/usr/bin/env python3
"""A stand-in for the IBM i database host server, for tests/flow_sql_db2.txt
(no Db2 for i can run in CI): TLS, the login (it checks the password
substitute), prepare, open, execute and a cancel from a second connection,
in the layouts src/sql/db2.c was checked with against a 7.5.  It knows no
SQL: a statement gets the first of the answers whose text it holds, and
each statement is written down, a line each, for the flow to check.
usage: db2host.py ANSWERS DIR PASSWORD &; DIR/port once it listens, DIR/sql
its statements.  ANSWERS has a line an answer: the text, then its rows, all
split by ' | ', a row's fields by ' ~ ', the first row the names; no rows:
executed (one number: the rows it changed); !STATE CODE message: an error; ... : nothing until a cancel.  It ends
when DIR goes, or after ten minutes."""
import hashlib, os, socket, ssl, struct, subprocess, sys, threading, time

answers, home, password = sys.argv[1:]
rules = [l.rstrip("\n").split(" | ") for l in open(answers) if l.strip() and l[0] != "#"]
JOB, stop = "QZDASSINITQUSER     123456".encode("cp037"), threading.Event()
lock = threading.Lock()

def cp(code, data=b""):
    return struct.pack(">IH", 6 + len(data), code) + data

def reply(params=b"", cls=0, rc=0):   # 20 bytes of header, 20 of template
    return struct.pack(">IHHIIHHII6xHi", 40 + len(params), 0, 0xE004, 0, 0, 20, 0x2800, 0, 0, cls, rc) + params

def sqlca(state, code, count=0):
    ca = bytearray(136)
    ca[12:16], ca[104:108], ca[131:136] = struct.pack(">i", code), struct.pack(">i", count), state.encode("cp037")
    return cp(0x3807, bytes(ca))

def error(state, code, text):
    t = text.encode("cp037")
    return reply(sqlca(state, code) + cp(0x3802, struct.pack(">HH", 37, len(t)) + t), 1, code)

def described(names, width):   # VARCHAR(width) in UTF-8 that may be NULL
    head, var = b"", b""
    for i, n in enumerate(names):
        v = struct.pack(">IHH", 8 + len(n.encode()), 0x3840, 1208) + n.encode()
        head += struct.pack(">HHIHHH", 48, 449, 2 + width, 0, 0, 1208).ljust(32, b"\0") + struct.pack(">II", 48 * (len(names) - i) + len(var), len(v)) + bytes(8)
        var += v
    return cp(0x3812, struct.pack(">II", 0, len(names)) + bytes(8) + head + var)

def data(rows, nc, width):
    ind = b"".join(struct.pack(">h", -(f == "NULL")) for r in rows for f in r)
    body = b"".join(struct.pack(">H", len(f.encode())) + f.encode().ljust(width, b"\0") for r in rows for f in r)
    return cp(0x380E, struct.pack(">IIHHII", 0, len(rows), nc, 2, 0, nc * (2 + width)) + ind + body)

def substitute(user, seed_c, seed_s):   # QPWDLVL 2 and 3's
    u = user.ljust(10).encode("utf-16-be")
    return hashlib.sha1(hashlib.sha1(u + password.encode("utf-16-be")).digest() + seed_s + seed_c + u + bytes(7) + b"\1").digest()

def serve(c):
    def take(n):
        b = b""
        while len(b) < n:
            d = c.recv(n - len(b))
            if not d: raise EOFError
            b += d
        return b
    def request():
        n = struct.unpack(">I", take(4))[0]
        return struct.pack(">I", n) + take(n - 4)
    seed_s, rows, names = os.urandom(8), [], []
    seed_c = request()[20:28]
    c.sendall(struct.pack(">IHHIIHHI", 32, 0, 0xE004, 0, 0, 12, 0xF001, 0) + seed_s)
    r = request()
    ok = r[28:48] == substitute(r[54:64].decode("cp037").strip(), seed_c, seed_s)
    c.sendall(struct.pack(">IHHIIHHI", 24, 0, 0xE004, 0, 0, 4, 0xF002, 0 if ok else 0x0003000B))
    while ok:
        r = request()
        op, p, o = struct.unpack(">H", r[18:20])[0], {}, 40
        while o < len(r):
            n, code = struct.unpack(">IH", r[o:o + 6])
            p[code], o = r[o + 6:o + n], o + n
        if op == 0x1F80:   # the attributes: SQL naming, CCSID 37, the level, the job, the schema asked for
            s = p.get(0x380F, bytes(4))[4:]
            a = bytearray(116)
            a[19:21], a[50:60], a[88:114], a[114:116] = struct.pack(">H", 37), "V7R5M00010".encode("cp037"), JOB, struct.pack(">H", len(s))
            c.sendall(reply(cp(0x3804, struct.pack(">H", 37) + bytes(a) + s)))
        elif op == 0x1818:
            assert p[0x3826][4:] == JOB
            stop.set()
            c.sendall(reply())
        elif op in (0x1803, 0x1806):
            q = p[0x3831][6:].decode("utf-16-be")
            with lock, open(home + "/sql", "a") as f: f.write(q.replace("\n", "\\n") + "\n")
            a = next((a for a in rules if a[0] in q), [q, "!42704 -204 no answer for this"])[1:]
            if a and a[0][0] == "!":
                state, code, text = a[0][1:].split(" ", 2)
                c.sendall(error(state, int(code), text))
            elif a == ["..."]:
                stop.wait()
                stop.clear()
                c.sendall(error("57014", -952, "Processing of the SQL statement ended."))
            elif op == 0x1806: c.sendall(reply(sqlca("00000", 0, int(a[0]) if a else 0)))
            else:
                names, *rows = [f.split(" ~ ") for f in a]
                width = max(len(f.encode()) for r in rows + [names] for f in r)
                c.sendall(reply(described(names, width)))
        elif op == 0x180E: c.sendall(reply(data(rows, len(names), width) if rows else b"", 2, 700))
        elif op == 0x1FFF: break   # the job's end: no reply, as for 0x1D00 (a request block) and 0x180A (a cursor's close)

def client(s):
    try:
        with ctx.wrap_socket(s, server_side=True) as c: serve(c)
    except (EOFError, OSError): pass

subprocess.run(["openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-days", "2", "-subj", "/CN=stand-in", "-keyout", home + "/key", "-out", home + "/cert"], check=True, stderr=subprocess.DEVNULL)
ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
ctx.load_cert_chain(home + "/cert", home + "/key")
l = socket.create_server(("127.0.0.1", 0))
l.settimeout(1)
last = time.monotonic() + 600
with open(home + "/port.new", "w") as f: f.write(str(l.getsockname()[1]))
os.rename(home + "/port.new", home + "/port")
while os.path.exists(home) and time.monotonic() < last:   # the flow's folder goes when it ends
    try: s, _ = l.accept()
    except TimeoutError: continue
    s.settimeout(None)
    threading.Thread(target=client, args=(s,), daemon=True).start()
