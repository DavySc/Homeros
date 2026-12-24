import subprocess, sys, random, re
path, N, seed = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
# .text's file offset, address and size
for l in subprocess.run(['objdump','-h',path],capture_output=True,text=True).stdout.splitlines():
    f = l.split()
    if len(f) > 5 and f[1] == '.text': size, vma, off = int(f[2],16), int(f[3],16), int(f[5],16)
open('/tmp/rv/dm/text.bin','wb').write(open(path,'rb').read()[off:off+size])
starts = []
for l in subprocess.run(['objdump','-d','-j','.text','--no-show-raw-insn',path],capture_output=True,text=True).stdout.splitlines():
    m = re.match(r'^\s*([0-9a-f]+):\t(\S+)', l)
    if m and m.group(2) != '(bad)': starts.append(int(m.group(1),16) - vma)
idx = {s:i for i,s in enumerate(starts)}
random.seed(seed)
pick = random.sample([s for i,s in enumerate(starts) if i >= 8 and s >= 128 and s + 128 <= size], N)
out = subprocess.run(['/tmp/rv/dm/back','/tmp/rv/dm/text.bin'],input='\n'.join(map(str,pick)),capture_output=True,text=True).stdout
ok = bad = short = 0
for l in out.splitlines():
    f = l.split()
    pc = int(f[0]); got = list(map(int, f[1:])); i = idx[pc]
    if got == starts[i-8:i]: ok += 1
    elif len(got) < 8 and got == starts[i-len(got):i]: short += 1
    else: bad += 1
print(path, 'places', N, 'all 8 right', ok, 'fewer but right', short, 'wrong', bad)
