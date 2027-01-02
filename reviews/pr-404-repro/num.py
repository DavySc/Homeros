# match_num against Split.lean's `num` (PGo.lean's numSpec assumes it): build num.c with src/tools/match.c as /tmp/num first
import random,subprocess
def num(l):
    n=0
    for c in l: n = 2**63-1 if n > (2**63-10)//10 else n*10+int(c)
    return n
cases=[str(2**63-1+d) for d in range(-25,25)]+[str((2**63-1)//10*10+d) for d in range(10)]+['0','00','9'*18,'9'*19,'9'*24,'1'+'0'*23,'922337203685477580','9223372036854775799','922337203685477581']
random.seed(1)
for _ in range(20000):
    k=random.choice([1,5,17,18,19,19,19,20,24]); cases.append(''.join(random.choice('0123456789') for _ in range(k)))
for _ in range(5000): cases.append(str(2**63-1 + random.randint(-2000,2000)))
out=subprocess.run(['/tmp/num'],input='\n'.join(cases)+'\n',capture_output=True,text=True).stdout.split()
bad=[(c,o,num(c)) for c,o in zip(cases,out) if int(o)!=num(c)]
print(len(cases),"numbers,",len(bad),"differ",bad[:5])
