#!/usr/bin/env python3
"""PR 201 review: a machine in the path.  mitm.py relay LISTEN SERVERPORT
answers the client's SSLRequest with 'N' and relays plain bytes to the real
server (which has TLS), printing every query it reads.  mitm.py fake LISTEN
plays a server alone: 'N', then SCRAM with its own salt and 1 iteration, and
tries a word list against the client's proof offline."""
import base64, hashlib, hmac, socket, struct, sys, threading

def recvn(s, n):
    b = b''
    while len(b) < n:
        c = s.recv(n - len(b))
        if not c: raise EOFError
        b += c
    return b

def msg(s):
    t = recvn(s, 1); l = struct.unpack('>I', recvn(s, 4))[0]
    return t, recvn(s, l - 4)

def accept(port):
    l = socket.socket(); l.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    l.bind(('127.0.0.1', port)); l.listen(1)
    print('listening', flush=True)
    c, _ = l.accept()
    req = recvn(c, 8)
    assert req[4:] == b'\x04\xd2\x16\x2f', req
    c.sendall(b'N')
    print('answered SSLRequest with N', flush=True)
    return c

def relay(listen, server):
    c = accept(listen)
    u = socket.create_connection(('127.0.0.1', server))
    def up():
        try:
            n = struct.unpack('>I', recvn(c, 4))[0]; body = recvn(c, n - 4)
            print('READ startup:', body[4:].replace(b'\0', b' ').decode(), flush=True)
            u.sendall(struct.pack('>I', n) + body)
            while True:
                t, b = msg(c)
                if t == b'Q': print('READ query:', b[:-1].decode(), flush=True)
                u.sendall(t + struct.pack('>I', len(b) + 4) + b)
        except EOFError: u.shutdown(socket.SHUT_RDWR)
    threading.Thread(target=up, daemon=True).start()
    try:
        while True:
            t, b = msg(u)
            if t == b'D': print('READ row:', b[6:].decode(errors='replace'), flush=True)
            c.sendall(t + struct.pack('>I', len(b) + 4) + b)
    except (EOFError, OSError): pass

def fake(listen, words):
    c = accept(listen)
    n = struct.unpack('>I', recvn(c, 4))[0]; recvn(c, n - 4)
    def send(t, b): c.sendall(t + struct.pack('>I', len(b) + 4) + b)
    send(b'R', struct.pack('>I', 10) + b'SCRAM-SHA-256\0\0')
    _, b = msg(c)
    first = b[b.index(b'\0') + 5:]            # after the mechanism and length
    bare = first[3:]                          # without "n,,"
    nonce = bare.split(b'r=')[1]
    salt = b'reviewer-salt123'
    sf = b'r=' + nonce + b'srv,s=' + base64.b64encode(salt) + b',i=1'
    send(b'R', struct.pack('>I', 11) + sf)
    _, fin = msg(c)
    wo, proof = fin.rsplit(b',p=', 1)
    proof = base64.b64decode(proof)
    auth = bare + b',' + sf + b',' + wo
    for w in words:
        sp = hashlib.pbkdf2_hmac('sha256', w.encode(), salt, 1)
        ck = hmac.new(sp, b'Client Key', 'sha256').digest()
        sig = hmac.new(hashlib.sha256(ck).digest(), auth, 'sha256').digest()
        if bytes(a ^ b for a, b in zip(ck, sig)) == proof:
            print('PASSWORD FOUND offline, 1 iteration a guess:', w, flush=True); return
    print('password not in the list', flush=True)

if sys.argv[1] == 'relay': relay(int(sys.argv[2]), int(sys.argv[3]))
else: fake(int(sys.argv[2]), ['hunter2', 'postgres', 'Homeros_Test1', 'secret'])
