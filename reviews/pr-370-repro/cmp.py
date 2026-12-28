import subprocess,sys
def load(t):
    L=t.split('\n')
    if L[-1]=='': L.pop()
    assert len(L)%4==0,len(L)
    return [tuple(L[i:i+4]) for i in range(0,len(L),4)]
old=load(subprocess.run(['git','show','origin/claude/project-thread-kaibpn:src/snip/conform/recorded.txt'],capture_output=True,text=True).stdout)
new=load(open('src/snip/conform/recorded.txt').read())
print(len(old),len(new))
ko={c[:3]:c[3] for c in old}; kn={c[:3]:c[3] for c in new}
print('dup keys old',len(old)-len(ko),'new',len(new)-len(kn))
print('removed',[k for k in ko if k not in kn]); print('added',[k for k in kn if k not in ko])
ch=[k for k in kn if k in ko and ko[k]!=kn[k]]
print('changed',len(ch),'of which without BS/Del:',[k for k in ch if '<BS>' not in k[2] and '<Del>' not in k[2]])
print('order same:',[c[:3] for c in old if c[:3] in kn]==[c[:3] for c in new])
import collections
print('cases with BS/Del unchanged:',sum(1 for k in kn if k in ko and ko[k]==kn[k] and ('<BS>' in k[2] or '<Del>' in k[2])))
for k in ch[:4]: print(k,'\n  old',ko[k],'\n  new',kn[k])
