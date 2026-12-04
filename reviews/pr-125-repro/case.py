import sys
f, k = sys.argv[1], int(sys.argv[2])
n = 0
for line in open(f):
    if n == k and line[0] in 'CLTW': print(line.rstrip()[:150])
    if n == k and line[0] == 'F': print('F', repr(bytes.fromhex(line[2:].strip()).decode())[:300])
    if line[0] == 'E': n += 1
