import sys, time, os
f = open(sys.argv[1], 'wb')
while True:
    b = os.read(0, 65536)
    if not b: break
    f.write(b'\n@%.3f ' % time.time() + b); f.flush()
    os.write(1, b)
