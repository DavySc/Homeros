import random, sys
seed=int(sys.argv[1]); n=int(sys.argv[2])
random.seed(seed)
tok=["'", "'", '"', '[', ']', '--', '-', '/*', '*/', '/', '*', '\n', '\r', ' ', ' ', '7', 'a', 'N', 'n', 'e', ';', '+', '=', '0x', '.', '@b', '$', '(', ')', ',', '\t', '\x0b', '\x0c', '\u0085', '\u2028', '\\', '!', '<', '>', '|', ':', '%', '&', '^', '~', '1e', 'x', '#', '_', '\u00e9', '\x1a', '\x01']
types=["int = 7", "varchar(20) = 'a'", "nvarchar(20) = N'a'", "sysname = ", "float = 1"]
def esc(s):
    return ''.join('\\x%02x""' % b if (b<32 or b>126 or b in (34,92,63)) else chr(b) for b in s.encode())
for i in range(n):
    v=random.choice(types)+' '+''.join(random.choice(tok) for _ in range(random.randint(1,9)))
    print('"%s",' % esc(v))
