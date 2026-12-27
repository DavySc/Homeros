import sys
def parse(p):
    cases=[];c=None
    for l in open(p,encoding='utf-8').read().split('\n'):
        if l.startswith('C '): c={'hdr':l,'F':[],'T':[],'scr':[],'M':[]}; prev=[]
        elif l.startswith('F '): c['F'].append(l)
        elif l.startswith('T '): c['T'].append(l[2:])
        elif l=='P': cur=[]; c['scr'].append(cur)
        elif l=='R': cur.append(prev[len(cur)])
        elif l.startswith('S'): cur.append(l[2:])
        elif l.startswith('M '): c['M'].append(l[2:]); prev=cur
        elif l=='E': cases.append(c)
    return cases
if __name__=='__main__':
    o=parse(sys.argv[1]); n=parse(sys.argv[2])
    print(len(o),len(n))
    for i,(a,b) in enumerate(zip(o,n)):
        assert a['hdr']==b['hdr'] and a['F']==b['F'], i
        if a==b: continue
        print('== case',i,a['hdr'],'tokens',len(a['T']),'->',len(b['T']))
        for j in range(max(len(a['T']),len(b['T']))):
            ta=a['T'][j] if j<len(a['T']) else None; tb=b['T'][j] if j<len(b['T']) else None
            sa=a['scr'][j+1] if j+1<len(a['scr']) else None; sb=b['scr'][j+1] if j+1<len(b['scr']) else None
            flag=('' if ta==tb else ' TOKEN') + ('' if sa==sb else ' SCREEN')
            print('  %2d %-14s %-14s%s'%(j+1,ta,tb,flag))
