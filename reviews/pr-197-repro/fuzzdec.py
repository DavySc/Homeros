import re,sys
src=open(sys.argv[1]).read()
tab=src[src.index('keys[] = {')+10:src.index('};',src.index('keys[] = {'))]
toks=[t.strip() for t in re.findall(r"'(?:\\.|[^'])+'|[^,\s][^,]*",tab) if t.strip()]
print(len(toks))
for hexs in ["c0c0c41709ffd2986cba0190510000","31572d0c0c0c0c0c0c0c0c","030e025701234565 51".replace(' ','')]:
    b=bytes.fromhex(hexs); out=[];i=0
    while i<len(b):
        k=toks[b[i]%len(toks)]
        if 'MOUSE' in k or 'WHEEL' in k:
            out.append('%s(%s)'%(k,b[i+1:i+3].hex())); i+=2
        else: out.append(k)
        i+=1
    print(' '.join(out))
