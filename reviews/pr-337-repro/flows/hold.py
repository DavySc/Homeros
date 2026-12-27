import socket, sys, time
s = socket.socket(); s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1); s.bind(("127.0.0.1", 5999)); s.listen(50)
keep = []
while True:
    c, _ = s.accept(); keep.append(c)
