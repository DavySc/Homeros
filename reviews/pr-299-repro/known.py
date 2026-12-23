# review of PR 299: the known journal's sum, worked out apart from journal.c and from the author's program
import struct
M=(1<<64)-1
def fnv(h,b):
    for c in b: h=((h^c)*16777619)&0xffffffff
    return h
def lanes(t):
    h=[0]*4
    for i in range(0,len(t),32):
        w=struct.unpack('<4Q',t[i:i+32].ljust(32,b'\0'))
        for l in range(4):
            x=(h[l]+w[l]*0xC2B2AE3D27D4EB4F)&M
            h[l]=(((x<<31)|(x>>33))&M)*0x9E3779B185EBCA87&M
    return struct.pack('<4Q',*h)
P=b"/homeros-known"; T=b"The base's text, longer than two blocks of 32 bytes, so that a rest is left.\n"
head=b"homeros\2"+struct.pack('<Q',len(P))+P+struct.pack('<4Qq',1,2,3,len(T),5)+struct.pack('<I',1)+struct.pack('<Q',len(T))
print(len(T), hex(fnv(fnv(2166136261,head),lanes(T))))
