# a load balancer without stickiness: each new connection goes to the next of two servers
import socket, threading, sys
ports=[8123,8124]; n=[0]
def pipe(a,b):
    try:
        while True:
            d=a.recv(65536)
            if not d: break
            b.sendall(d)
    except OSError: pass
    for s in (a,b):
        try: s.shutdown(socket.SHUT_RDWR)
        except OSError: pass
l=socket.socket(); l.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR,1); l.bind(('127.0.0.1',8200)); l.listen(16)
while True:
    c,_=l.accept(); p=ports[n[0]%2]; n[0]+=1
    u=socket.create_connection(('127.0.0.1',p))
    for s in (c,u): s.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY,1)
    threading.Thread(target=pipe,args=(c,u),daemon=True).start(); threading.Thread(target=pipe,args=(u,c),daemon=True).start()
