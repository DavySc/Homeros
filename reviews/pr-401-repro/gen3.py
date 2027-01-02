# values whose last tokens start with '-', and others around them
import random, sys
random.seed(int(sys.argv[1])); n=int(sys.argv[2])
hand=["int = -5","int = - 5","int = 7 - 2","int = 7 -","int = 7 -=","int = -","int = 5-","money = -$5","int = -(5)","int = ~-5","float = 1e-5","float = -1e-5","float = 1e-","int = 7 --","varchar(9) = '-'","varchar(9) = '--'","int = 5 /* - */","int = 7 - ","int = 7 -\t","int = 7 -- x\r","int = 7 -- x\n","int = 7 -- x\n-","int = 7 -- x\n- 1","int = 7 -- x\n-1","int = 7 +-","int = 7 -+1","int = 7 -;","int = 7;-","int = 7 - -1","int = 7 -/**/","int = 7 -/**/1","int = 7 /**/-","int = 7 -=1","int = -@b","int = 7 -\r","int = 7 -\n","int = 7 -\n1","int = -0x1","int = -.5","int = 7-.","date = '2026-01-02'","int = 7 - --x\n 1","int = 7 -- x\n --", "int = (select -1)", "int = 7 -\x0b", "int = 7 - /* x */"]
tok=["-","-","-","--","-=","7","1","e","1e",".","$","(",")"," "," ","\n","\r","\t","/*","*/","'","@b","+","=",";","0x","a","~"]
types=["int = 7","int = ","float = 1","money = ","varchar(20) = 'a'"]
def esc(s): return ''.join('\\x%02x""' % b if (b<32 or b>126 or b in (34,92,63)) else chr(b) for b in s.encode())
for v in hand: print('"%s",' % esc(v))
for i in range(n):
    v=random.choice(types)+' '+''.join(random.choice(tok) for _ in range(random.randint(1,7)))
    if random.random()<.6: v+=random.choice(["-","-=","- ","-5","-\t","--"])
    print('"%s",' % esc(v))
