#!/usr/bin/env python3
"""A SQL Browser stand-in for wprobe.exe: browser.py PORT MODE [DELAY_MS]
MODE ok: SVR_RESP with tcp;49731   np: named pipes only   silent: reads, never answers"""
import socket, sys, time
port, mode = int(sys.argv[1]), sys.argv[2]
delay = int(sys.argv[3]) / 1000 if len(sys.argv) > 3 else 0
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
s.bind((sys.argv[4] if len(sys.argv) > 4 else "127.0.0.1", port))
while True:
    q, who = s.recvfrom(256)
    print("request", q, flush=True)
    text = b"ServerName;DB1;InstanceName;INST1;IsClustered;No;Version;16.0.1000.6;" + ((b"tcp;1433;;" if len(sys.argv) > 4 else b"tcp;49731;;") if mode == "ok" else b"np;\\\\DB1\\pipe\\x;;")
    time.sleep(delay)
    if mode != "silent":
        s.sendto(b"\x05" + len(text).to_bytes(2, "little") + text, who)
