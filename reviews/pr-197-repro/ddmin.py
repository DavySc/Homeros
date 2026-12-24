#!/usr/bin/env python3
"""ddmin over a key list: usage ddmin.py BIN keys.txt 'needle'  (needle: text the failing output holds)"""
import subprocess, sys, os
BIN, needle = sys.argv[1], sys.argv[3]
keys = open(sys.argv[2]).read().split()
def fails(ks):
    env = dict(os.environ, MREPLAY='1', MSEED0='1', MSEED1='1', MKEYS=str(len(ks) + 1), ASAN_OPTIONS='detect_leaks=0')
    try: p = subprocess.run([BIN], input=' '.join(ks).encode(), capture_output=True, env=env, timeout=30)
    except subprocess.TimeoutExpired: return needle == 'TIMEOUT'
    return needle.encode() in p.stdout + p.stderr
assert fails(keys)
n = 2
while len(keys) >= 2:
    chunk = max(1, len(keys) // n); done = False
    for i in range(0, len(keys), chunk):
        t = keys[:i] + keys[i + chunk:]
        if t and fails(t): keys, n, done = t, max(n - 1, 2), True; break
    if not done:
        if chunk == 1: break
        n = min(n * 2, len(keys))
print(' '.join(keys))
