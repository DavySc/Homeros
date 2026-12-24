"""Package 22's Oracle value oracle (args: DRIVER [SEED] [N]; DRIVER is
test_sql, run with -o): random values of Oracle's types, each next to the
server's own text for it (TO_CHAR, or its bytes in hex, decoded here), the
two equal; a UROWID finds its row; the same over TLS, through a proxy of
our own on 2484.  Test servers only."""
import os, random, re, socket, ssl, struct, subprocess, sys, tempfile, threading
from decimal import Decimal

drv = sys.argv[1]
rnd = random.Random(int(sys.argv[2]) if len(sys.argv) > 2 else 1)
N = int(sys.argv[3]) if len(sys.argv) > 3 else 40

def q(s): return "'" + s.replace("'", "''") + "'"
def chars(n): return ''.join(rnd.choice([chr(rnd.randint(32, 126)), rnd.choice('\t\n\r\\'), chr(rnd.randint(0xA0, 0xD7FF)), chr(rnd.randint(0x10000, 0x10FFFF))]) for _ in range(n))
def digits(n): return ''.join(rnd.choice('0123456789') for _ in range(n))
def ymd(): return '%04d-%02d-%02d' % (rnd.randint(1, 9999), rnd.randint(1, 12), rnd.randint(1, 28))
def hms(f): return '%02d:%02d:%02d' % (rnd.randint(0, 23), rnd.randint(0, 59), rnd.randint(0, 59)) + ('.' + digits(f) if f else '')
def number():
    r = rnd.random()
    m = rnd.choice(['', '-']) + digits(rnd.randint(1, 20)) + '.' + digits(rnd.randint(0, 18))
    return m if r < .6 else m + 'e%d' % rnd.randint(-100, 90) if r < .8 else rnd.choice(['0', '-1', '100', '1e125', '-1e-130', '0.01', '9.9e39', '1e40', '1e-40', '1/3', '-1/3'])
def flt(kind, bits):
    f = '<d' if bits == 64 else '<f'
    v = struct.unpack(f, rnd.getrandbits(bits).to_bytes(bits // 8, 'little'))[0]
    return "utl_raw.cast_to_binary_%s('%s')" % (kind, struct.pack(f.replace('<', '>'), v if v == v and abs(v) != float('inf') else 1.5).hex())
def esc(t): return t.replace('\\', '\\\\').replace('\t', '\\t').replace('\n', '\\n').replace('\r', '\\r')
def dec(g, w): return Decimal(g) == Decimal(w) and ('E' in g) == (not Decimal('1e-41') < abs(Decimal(w)) < Decimal('1e40') and Decimal(w) != 0)
def parts(g, w): return g[0] == w[0] and [int(x) for x in re.findall(r'\d+', g)] == [int(x) for x in re.findall(r'\d+', w)]
def real(f): return lambda g, w: struct.pack(f, float(g)).hex().upper() == w
def same(g, w): return g == w
def text(g, w): return g == esc(bytes.fromhex(w).decode())

# a value's expression; the server's text for x; the two compared
TYPES = [
    ('number', number, "to_char(x, 'TM9')", dec),
    ('float', lambda: flt('float', 32), 'rawtohex(utl_raw.cast_from_binary_float(x))', real('>f')),
    ('double', lambda: flt('double', 64), 'rawtohex(utl_raw.cast_from_binary_double(x))', real('>d')),
    ('date', lambda: "to_date('%s %s', 'YYYY-MM-DD HH24:MI:SS')" % (ymd(), hms(0)), "to_char(x, 'YYYY-MM-DD HH24:MI:SS')", same),
    ('date BC', lambda: "to_date('-%s', 'SYYYY-MM-DD')" % (ymd()[1:].replace('000-', '001-')), "to_char(x, 'SYYYY-MM-DD HH24:MI:SS')", same),
    ('timestamp', lambda: "timestamp '%s %s'" % (ymd(), hms(9)), "to_char(x, 'YYYY-MM-DD HH24:MI:SS.FF9')", same),
    ('timestamp(3)', lambda: "cast(timestamp '%s %s' as timestamp(3))" % (ymd(), hms(9)), "to_char(x, 'YYYY-MM-DD HH24:MI:SS.FF3')", same),
    ('timestamp(0)', lambda: "cast(timestamp '%s %s' as timestamp(0))" % (ymd(), hms(9)), "to_char(x, 'YYYY-MM-DD HH24:MI:SS')", same),
    ('timestamp tz', lambda: "timestamp '%s %s %s%02d:%02d'" % (ymd().replace('0001-01-01', '2000-01-01').replace('9999-', '9998-'), hms(9), rnd.choice('+-'), rnd.randint(0, 11), rnd.randint(0, 59)),
        "to_char(x, 'YYYY-MM-DD HH24:MI:SS.FF9 TZH:TZM')", same),
    ('interval ym', lambda: "numtoyminterval(%d, 'month')" % rnd.randint(-1100, 1100), 'to_char(x)', parts),
    ('interval ds', lambda: "cast(numtodsinterval(%d, 'second') + interval '0.%s' second as interval day(4) to second(6))" % (rnd.randint(-10**8, 10**8), digits(6)), 'to_char(x)', parts),
    ('raw', lambda: "hextoraw('%s')" % ''.join('%02X' % rnd.randint(0, 255) for _ in range(rnd.randint(1, 200))), 'rawtohex(x)', same),
    ('varchar2', lambda: q(chars(rnd.randint(1, 80))), "rawtohex(utl_raw.cast_to_raw(x))", text),
    ('nvarchar2', lambda: "to_nchar(%s)" % q(chars(rnd.randint(1, 80))), "rawtohex(utl_i18n.string_to_raw(x, 'AL32UTF8'))", text),
    ('clob', lambda: "to_clob(%s)" % q(chars(rnd.randint(1, 80))), "rawtohex(utl_raw.cast_to_raw(to_char(x)))", text),
    ('blob', lambda: "to_blob(hextoraw('%s'))" % ''.join('%02X' % rnd.randint(0, 255) for _ in range(rnd.randint(1, 200))), 'rawtohex(dbms_lob.substr(x))', same),
]

def run(sql, **env):
    p = subprocess.run([drv, 'run', '-o', '-t'], input=sql.encode(), capture_output=True, timeout=120, env={**os.environ, **env})
    if p.returncode: print('test_sql failed:', p.stderr.decode()[:300], sql[:200]); sys.exit(1)
    return p.stdout.decode().split('\n')

bad = total = 0
def check(ok, *what):
    global bad, total
    total += 1
    if not ok:
        bad += 1
        if bad <= 15: print('DIFF', *[str(w)[:200] for w in what])

for name, make, want, eq in TYPES:
    vals = [make() for _ in range(N)] + ['null']
    out = run('select x got, %s want from (%s)' % (want, ' union all '.join('select %s x from dual' % v for v in vals)))
    check(len(out) == len(vals) + 2 and out[0] == 'GOT\tWANT', name, out[:3])
    for v, l in zip(vals, out[1:]):
        g, _, w = l.partition('\t')
        check(g == w == 'NULL' if v == 'null' else g not in ('', 'NULL') and eq(g, w), name, v, repr(g), repr(w))

# a ROWID as the server writes it; an index-organized table's finds its row
out = run('create table hora_r(a number); insert into hora_r select level from dual connect by level < 2000; select rowid r, rowidtochar(rowid) t from hora_r; drop table hora_r purge')
check(len(out) == 2002 and all(l.split('\t')[0] == l.split('\t')[1] for l in out[2:-1]), 'rowid', out[:4])
run('create table hora_i(a varchar2(30) primary key) organization index; insert into hora_i select rpad(level, level, \'x\') from dual connect by level < 30')
r = [l.split('\t') for l in run('select rowid r, a from hora_i')[1:-1]]
got = run(';'.join("select a from hora_i where rowid = '%s'" % x for x, _ in r) + ';drop table hora_i purge')
check([x for x in got if x and x != 'A'] == [a for _, a in r], 'urowid', got[:6])

# TLS: a proxy with a throwaway certificate before the server
with tempfile.TemporaryDirectory() as d:
    subprocess.run(['openssl', 'req', '-x509', '-newkey', 'ec', '-pkeyopt', 'ec_paramgen_curve:P-256', '-nodes', '-keyout', d + '/k', '-out', d + '/c', '-days', '1', '-subj', '/CN=t'], check=True, capture_output=True)
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    ctx.load_cert_chain(d + '/c', d + '/k')
l = socket.create_server(('127.0.0.1', 2484))
def pipe(a, b):
    try:
        while (x := a.recv(65536)): b.sendall(x)
    except OSError: pass
    try: b.shutdown(socket.SHUT_RDWR)
    except OSError: pass
def serve():
    c, _ = l.accept()
    c = ctx.wrap_socket(c, server_side=True)
    s = socket.create_connection(('127.0.0.1', int(os.environ.get('SQL_ORA_PORT', '1521'))))
    threading.Thread(target=pipe, args=(c, s), daemon=True).start()
    pipe(s, c)
threading.Thread(target=serve, daemon=True).start()
out = run("select level n, rpad('x', 100, 'x') s from dual connect by level <= 5000", SQL_ORA_PORT='2484')
check(len(out) == 5002 and out[5000].startswith('5000\txxx'), 'TLS', out[:2])

print('%s: %d values, %d differ' % (sys.argv[0], total, bad))
sys.exit(1 if bad else 0)
