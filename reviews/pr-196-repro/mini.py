#!/usr/bin/env python3
"""mini.py DRV FILE 'key key ...' (conform.py notation, space separated): removes keys while the driver still times out or fails."""
import sys, re, subprocess
C={'<Esc>':27,'<CR>':13,'<BS>':127,'<Tab>':9,'<C-r>':18,'<C-w>':23,'<C-u>':21,'<C-t>':20,'<C-d>':4,'<C-o>':15,'<C-a>':1,'<C-x>':24,'<C-v>':22,'<C-p>':16,'<Up>':0x110000,'<Down>':0x110001,'<Left>':0x110002,'<Right>':0x110003,'<Del>':0x110009}
def bad(ks):
    codes=' '.join(str(C[t]) if t in C else str(ord(t)) for k in ks for t in re.findall('<[^<>]+>|.', k))
    try: return subprocess.run([sys.argv[1], sys.argv[2], '1'], input=codes.encode(), capture_output=True, timeout=4).returncode != 0
    except subprocess.TimeoutExpired: return True
ks=[t for k in sys.argv[3:] for t in re.findall('<[^<>]+>|.', k)]
assert bad(ks)
i=0
while i < len(ks):
    t=ks[:i]+ks[i+1:]
    if bad(t): ks=t
    else: i+=1
print(' '.join(ks))
