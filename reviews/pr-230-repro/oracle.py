#!/usr/bin/env python3
"""Review oracle for PR 230's plan.c: estimated plans of N queries from the test
server, each tree plan_ms draws against the server's XML read by ElementTree:
every RelOp once, in order, at its depth, with its name, rows and cost share.
usage: oracle.py ./planms [actual]"""
import os, subprocess, sys, re, xml.etree.ElementTree as ET
NS = '{http://schemas.microsoft.com/sqlserver/2004/07/showplan}'
actual = len(sys.argv) > 2
T = ['sys.objects', 'sys.columns', 'sys.all_objects', 'sys.types', 'sys.indexes', 'sys.schemas', 'hns.dbo.nst']
Q = []
for t in T:
    Q += [f"select count(*) from {t}", f"select top 5 * from {t} order by 1 desc",
          f"select * from {t} a where exists (select 1 from {t} b where b.name = a.name and b.object_id > a.object_id)" if 'nst' not in t and 'types' not in t and 'schemas' not in t else f"select 1 from {t}",
          f"select *, row_number() over (order by (select 1)) from {t}"]
Q += ["select o.name, c.name from sys.objects o join sys.columns c on c.object_id = o.object_id",
      "select o.name, c.name from sys.objects o left join sys.columns c on c.object_id = o.object_id where c.name like 'a%'",
      "select o.name, c.name from sys.objects o cross join sys.schemas c",
      "select name from sys.objects union select name from sys.columns",
      "select name from sys.objects union all select name from sys.columns order by 1",
      "select name from sys.objects except select name from sys.columns",
      "select name from sys.objects intersect select name from sys.columns",
      "with c as (select 1 n union all select n + 1 from c where n < 50) select * from c",
      "select type, count(*), max(name) from sys.objects group by type having count(*) > 1",
      "select distinct type from sys.all_objects",
      "select o.name, (select count(*) from sys.columns c where c.object_id = o.object_id) from sys.objects o",
      "select * from sys.objects o cross apply (select top 2 * from sys.columns c where c.object_id = o.object_id order by c.column_id) x",
      "select a from hns.dbo.nst where b = 3; select b from hns.dbo.nst where a = 3",
      "if exists (select 1 from sys.objects where name = 'x') select 1 from sys.columns else select 2 from sys.types",
      "declare @t table (a int); insert @t select object_id from sys.objects; select * from @t t join sys.columns c on c.object_id = t.a",
      "select x.a from hns.dbo.nst x join hns.dbo.nst y on x.b = y.b where x.a = 5",
      "select x.a from hns.dbo.nst x join hns.dbo.nst y on x.b = y.b where x.a = 5 option (hash join)",
      "select x.a from hns.dbo.nst x join hns.dbo.nst y on x.b = y.b where x.a = 5 option (loop join)",
      "select x.a from hns.dbo.nst x, hns.dbo.nst y option (maxdop 4)",
      "select a, sum(b) from hns.dbo.nst group by a with rollup",
      "select a, count(*) over (partition by b) from hns.dbo.nst",
      "select top 10 percent * from hns.dbo.nst order by b",
      "update hns.dbo.nst set b = b where a = 3",
      "delete hns.dbo.nst where a = -1",
      "insert hns.dbo.nst select a, b from hns.dbo.nst where a = -1",
      "select * from hns.dbo.nst where a in (select object_id from sys.objects) and b not in (select column_id from sys.columns)",
      "select * from sys.dm_exec_sessions s join sys.dm_exec_connections c on c.session_id = s.session_id",
      "select * from information_schema.columns where table_name like 'n%'",
      "select cast(a as varchar(10)) + 'x' from hns.dbo.nst where cast(a as varchar(10)) = '3'",
      "select a from hns.dbo.nst order by a offset 5 rows fetch next 5 rows only",
      "select * from hns.dbo.nst a full join hns.dbo.nst b on a.a = b.b",
      "merge hns.dbo.nst t using (select 1 a, 2 b) s on t.a = s.a when matched then update set b = s.b when not matched then insert values (s.a, s.b);"]
def sqlcmd(q):
    pre = "set statistics xml on" if actual else "set showplan_xml on"
    wrap = f"begin tran\n{q}\nrollback" if actual else q
    out = subprocess.run(['docker', 'exec', 'mssql', '/opt/mssql-tools18/bin/sqlcmd', '-C', '-S', 'localhost', '-U', 'sa', '-P', os.environ['SQL_SA_PASSWORD'], '-y', '0', '-Q', f"{pre};\ngo\n{wrap}"], capture_output=True, text=True).stdout
    return [l for l in out.split('\n') if l.startswith('<ShowPlanXML')]
def rows(v): return f"{v:8.1f}" if v < 100 and v != int(v) else f"{v:8.0f}"
bad = nodes = plans = 0
for q in Q:
    for x in sqlcmd(q):
        plans += 1
        open('/tmp/pr230-oracle.xml', 'w').write(x)
        got = subprocess.run([sys.argv[1], '/tmp/pr230-oracle.xml'], capture_output=True, text=True, env={'ASAN_OPTIONS': 'detect_leaks=0'}).stdout.split('\n')
        want = []
        for st in ET.fromstring(x).iter(NS + 'StmtSimple'):
            cost = float(st.get('StatementSubTreeCost', 0))
            def walk(el, depth, st=st, cost=cost):
                for ch in el:
                    if ch.tag == NS + 'StmtSimple' and ch is not st: continue
                    if ch.tag == NS + 'RelOp':
                        kids = []
                        def direct(e):
                            for c in e:
                                if c.tag == NS + 'RelOp': kids.append(c)
                                else: direct(c)
                        direct(ch)
                        own = float(ch.get('EstimatedTotalSubtreeCost')) - sum(float(k.get('EstimatedTotalSubtreeCost')) for k in kids)
                        est = float(ch.get('EstimateRows')) * (1 + float(ch.get('EstimateRebinds', 0)) + float(ch.get('EstimateRewinds', 0)))
                        pct = 100 * own / cost if cost > 0 and own > 0 else 0
                        op, lop = ch.get('PhysicalOp'), ch.get('LogicalOp')
                        want.append((f"{pct:3.0f}%  {rows(est)}", '  ' * depth, op + ('' if lop == op else f" ({lop})")))
                        walk(ch, depth + 1)
                    else: walk(ch, depth)
            walk(st, 1)
        ops, skip = [], 0
        for l in got:
            if l.startswith('Cost  Est rows'): skip = 1
            elif skip: skip = 0   # the statement's own line
            elif re.match(r'^ *\d+%  ', l): ops.append(l)
        nodes += len(want)
        ok = len(ops) == len(want)
        for l, (a, ind, name) in zip(ops, want):
            body = l[len(a):]
            if actual: body = body[10:]
            body = body[2:]
            if not (l.startswith(a) and body.startswith(ind) and body[len(ind):].lstrip('! ').startswith(name) and (body[len(ind)] != ' ')): ok = False; print('  differs:', repr(l), 'want', a, repr(ind + name))
        if not ok: bad += 1; print('DIFFERS:', q, len(ops), 'lines for', len(want), 'RelOps')
print(f"{plans} plans from {len(Q)} queries, {nodes} operators, {bad} plans differ")
