import subprocess, sys, re
ws = [w for w in open('kw.all').read().split() if w != 'rowid']
def run(cmd, text):
    return subprocess.run(cmd, input=text, capture_output=True, text=True).stdout
def parse(out):
    res, cur = {}, None
    for l in out.splitlines():
        l = l.strip()
        if l.startswith('@@'): cur = l[2:]; res[cur] = []
        elif cur and l: res[cur].append(l)
    return res
d = sys.argv[1]
if d == 'pg':
    q = lambda w: '"%s"' % w
    s = 'drop table if exists kw; create table kw (%s); insert into kw values (%s);\n' % (',\n'.join(q(w) + ' int' for w in ws), ',\n'.join(str(i + 1000) for i in range(len(ws))))
    s += ''.join('\\echo @@%s\nselect %s as v from kw;\n' % (w, w) for w in ws)
    out = run(['psql', '-h', '127.0.0.1', '-U', 'postgres', '-At'], s)
elif d == 'ms':
    s = 'use Shop;\ngo\ndrop table if exists dbo.kw;\ngo\ncreate table dbo.kw (%s);\ninsert into dbo.kw values (%s);\ngo\n' % (',\n'.join('[%s] int' % w for w in ws), ',\n'.join(str(i + 1000) for i in range(len(ws))))
    s += ''.join("print '@@%s'\ngo\nselect %s as v from dbo.kw;\ngo\n" % (w, w) for w in ws)
    out = run(['docker', 'exec', '-i', 'mssql', '/opt/mssql-tools18/bin/sqlcmd', '-C', '-S', 'localhost', '-U', 'sa', '-P', 'Homeros_Test1', '-h', '-1', '-W'], s)
else:
    s = 'set heading off feedback off pagesize 0\nbegin execute immediate \'drop table kw\'; exception when others then null; end;\n/\ncreate table kw (%s);\ninsert into kw values (%s);\ncommit;\n' % (',\n'.join('"%s" number' % w.upper() for w in ws), ',\n'.join(str(i + 1000) for i in range(len(ws))))
    s += ''.join("prompt @@%s\nselect %s as v from kw;\n" % (w, w) for w in ws) + 'exit\n'
    out = run(['docker', 'exec', '-i', 'ora', 'sqlplus', '-s', 'system/Homeros_Test1@FREEPDB1'], s)
open('kw.%s.raw' % d, 'w').write(out)
r = parse(out)
need = [w for i, w in enumerate(ws) if not (r.get(w) and r[w][0].split()[0] == str(i + 1000))]
open('kw.%s.need' % d, 'w').write('\n'.join(need) + '\n')
print(d, len(ws), 'words;', len(need), 'need quotes')
