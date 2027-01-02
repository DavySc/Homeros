import random, sys
seed=int(sys.argv[1]); n=int(sys.argv[2])
random.seed(seed)
junk=["'", "''", '"', '""', '[', ']', ']]', '--', '-', '/*', '*/', '/', '*', ' ', '7', 'a', 'N', ';', '\t', '\x0b', '\x0c', '\u0085', '\u2028', '\\', '\u00e9', '\x1a', 'select 9']
nl=['\n','\r','\r\n']
def j(ex=()):
    return ''.join(random.choice([t for t in junk if t not in ex]) for _ in range(random.randint(0,6)))
def cmt():   # a comment, closed (nesting balanced)
    k=random.random()
    if k<.4:
        return '--'+j()+random.choice(nl)
    def blk(d):
        s='/*'
        for _ in range(random.randint(0,3)):
            s+=j(('/*','*/','/','*')) if random.random()<.7 or d>2 else blk(d+1)
        return s+'*/'
    return blk(0)
def strn():
    q=random.choice(["'", "N'"])
    return q+j(("'",))+"'"
def ident():
    k=random.random()
    return '['+j((']',))+']' if k<.5 else '"'+j(('"',))+'"'
def esc(s):
    return ''.join('\\x%02x""' % b if (b<32 or b>126 or b in (34,92,63)) else chr(b) for b in s.encode())
for i in range(n):
    v='varchar(90) = '+strn()
    for _ in range(random.randint(0,4)):
        k=random.random()
        v+=' '+(cmt() if k<.5 else '+ '+strn() if k<.85 else '+ len('+strn()+')' )
        if random.random()<.1: v+=' '+cmt()
    if random.random()<.1: v=v.replace("= '", "= len("+ident()+")+ '",1)  # names an unknown column: an error, unless open
    if random.random()<.35: v=v[:random.randint(14,len(v))]
    if len(v.encode())>230: v=v.encode()[:230].decode(errors='ignore')
    print('"%s",' % esc(v))
