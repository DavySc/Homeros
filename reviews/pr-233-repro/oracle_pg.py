#!/usr/bin/env python3
"""Review oracle for PR 233's plan_pg: plans of N queries from the test server
(docker container pg), each tree plan_pg draws against the server's JSON read by
Python: every Plan node once, in order, at its depth, with its name, and the
rows and cost share by the README's rule (times its executions).
usage: oracle_pg.py ./planpg [actual]"""
import json, subprocess, sys, re
actual = len(sys.argv) > 2
T = ['pg_class', 'pg_attribute', 'pg_type', 'pg_proc', 'pg_namespace', 'pg_index', 'pg_stats', 'pg_tables', 'pg_indexes', 'information_schema.columns', 'information_schema.tables', 'pg_settings', 'pg_roles', 'hbig', 'ho']
Q = []
for t in T:
    Q += [f"select count(*) from {t}", f"select * from {t} order by 1 desc limit 5", f"select *, row_number() over () from {t}",
          f"select * from {t} a where exists (select 1 from {t} b where b::text > a::text) limit 3"]
Q += ["select c.relname, a.attname from pg_class c join pg_attribute a on a.attrelid = c.oid",
      "select c.relname, a.attname from pg_class c left join pg_attribute a on a.attrelid = c.oid where a.attname like 'a%'",
      "select relname from pg_class union select attname from pg_attribute",
      "select relname from pg_class union all select attname from pg_attribute order by 1",
      "select relname from pg_class except select attname from pg_attribute",
      "select relname from pg_class intersect select attname from pg_attribute",
      "with recursive c as (select 1 n union all select n + 1 from c where n < 50) select * from c",
      "select relkind, count(*), max(relname) from pg_class group by relkind having count(*) > 1",
      "select distinct relkind from pg_class",
      "select c.relname, (select count(*) from pg_attribute a where a.attrelid = c.oid) from pg_class c",
      "select * from pg_class c cross join lateral (select * from pg_attribute a where a.attrelid = c.oid order by attnum limit 2) x",
      "select b, count(*) from hbig group by b", "select * from hbig where a = 5", "select * from hbig where a in (1, 2, 3) or b = 7",
      "select * from ho join hbig on hbig.a = ho.a where ho.a > (select 5)", "select * from hbig limit 10",
      "select * from ho where a in (select a from hbig where b = 1)", "select * from ho where a not in (select a from hbig where b = 1 limit 10)",
      "update ho set a = a + 1 where a in (select a from hbig where b < 3)", "delete from ho where a = 1", "insert into ho select a from hbig where b = 0",
      "select * from generate_series(1, 10) g join ho on ho.a = g", "values (1), (2)", "select 1",
      "select grouping(relkind), count(*) from pg_class group by rollup (relkind, relnamespace)",
      "select * from hbig x join hbig y on y.a = x.b where x.a < 1000"]
def psql(q):
    return subprocess.run(['docker', 'exec', 'pg', 'psql', '-U', 'postgres', '-XAtc', 'set max_parallel_workers_per_gather = 2; begin; ' + q + '; rollback'], capture_output=True, text=True)
def walk(p, depth, lp, out, parent):
    act = 'Actual Rows' in p
    if act: l = p['Actual Loops']
    elif parent is None: l = 1
    elif parent['Node Type'] == 'Nested Loop' and p.get('Parent Relationship') == 'Inner' and parent['Plans'][0] is not p: l = parent['Plans'][0]['Plan Rows'] * lp   # the README's rule: once per row of the outer side
    else: l = lp
    name = p['Node Type']
    lop = p.get('Join Type', p.get('Operation'))
    if lop and lop != name: name += f' ({lop})'
    if 'Relation Name' in p: name += '  ' + p['Relation Name'] + ('.' + p['Index Name'] if 'Index Name' in p else '')
    me = dict(depth=depth, name=name, est=p['Plan Rows'] * l, rows=p.get('Actual Rows', 0) * l, sub=p['Total Cost'] * l, kids=[])
    out.append(me)
    for c in p.get('Plans', []): me['kids'].append(walk(c, depth + 1, l, out, p))
    return me
def fmt(v): return ('%8.1f' if v < 100 and v != int(v) else '%8.0f') % v
bad = nodes = plans = over = 0; overq = set()
for q in Q:
    r = psql(('explain (analyze, buffers, format json) ' if actual else 'explain (format json) ') + q)
    js = r.stdout[r.stdout.find('['):r.stdout.rfind(']') + 1]
    if not js: print('NO PLAN', q, r.stderr.strip()[:100]); bad += 1; continue
    open('/tmp/oracle.json', 'w').write(js)
    got = subprocess.run([sys.argv[1], '/tmp/oracle.json'], capture_output=True, text=True).stdout.split('\n')
    want = []
    root = walk(json.loads(js)[0]['Plan'], 1, 1, want, None)
    plans += 1; nodes += len(want)
    lines = got[4:4 + len(want)]
    ok = len([l for l in got[4:] if l.strip()]) == len(want)
    for w, l in zip(want, lines):
        own = w['sub'] - sum(k['sub'] for k in w['kids'])
        pct = 100 * own / root['sub'] if root['sub'] > 0 and own > 0 else 0
        if pct > 100.5: over += 1; overq.add(q)
        exp = '%3.0f%%  ' % pct + fmt(w['est']) + (('  ' + fmt(w['rows'])) if actual else '') + '  ' + '  ' * w['depth']
        l2 = l.replace('! ', '', 1) if '! ' in l else l
        l2 = re.sub(r'   estimate off by \d+x$', '', l2)
        if l2 != exp + w['name']: ok = False; print('  want', repr(exp + w['name'])); print('  got ', repr(l))
    if not ok: bad += 1; print('DIFFERS', q)
print(f'in {len(overq)} plans, {len([q for q in overq if "limit" not in q])} of them without LIMIT:', *[q for q in overq if 'limit' not in q], sep='\n  ')
print(f'{plans} plans, {nodes} operators, {bad} differ; {over} operators with a cost share over 100%')
