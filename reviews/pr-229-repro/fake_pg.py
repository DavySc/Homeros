#!/usr/bin/env python3
"""PR 229 review: a PostgreSQL server that keeps the client computing.
fake_pg.py PORT ITER COUNT: answers SSLRequest with N, offers SCRAM-SHA-256,
then sends COUNT "server first" messages, each asking ITER rounds."""
import socket, struct, sys
port, it, count = int(sys.argv[1]), int(sys.argv[2]), int(sys.argv[3])
l = socket.socket(); l.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1); l.bind(('127.0.0.1', port)); l.listen(1)
print('ready', flush=True)
c, _ = l.accept()
c.recv(8); c.sendall(b'N')
c.recv(4096)                                   # the startup message
def R(code, body): return b'R' + struct.pack('>II', len(body) + 8, code) + body
c.sendall(R(10, b'SCRAM-SHA-256\0\0'))
first = c.recv(4096)                           # p: SCRAM-SHA-256, n,,n=,r=nonce
nonce = first.split(b'r=')[1]
c.sendall(R(11, b'r=' + nonce + b'x,s=W22ZaJ0SNY7soEsUEjb6gQ==,i=%d' % it) * count)
try:
    while c.recv(65536): pass
except OSError: pass
