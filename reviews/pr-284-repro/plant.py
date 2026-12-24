import sys
# usage: plant.py LINE -> applies plant to the file; exit 3 if text count != 1
line = sys.argv[1].rstrip('\n')
f = line.split('~', 5)
path, old, new = f[3], f[4].replace('¶', '\n'), f[5].replace('¶', '\n')
s = open(path).read()
if s.count(old) != 1: print('count', s.count(old)); sys.exit(3)
open(path, 'w').write(s.replace(old, new, 1))
