"""Package 22's row counts (src/sql/flow.c) against the servers (args:
DRIVER [SEED] [N]; DRIVER is test_sql): N random queries a server, half of
them following one row (:Why).  The generator writes, beside each query, the
SELECT that counts each of its steps, from the parts it was made of; what
flow() makes of the query's text alone must give the same numbers.  The
queries have joins of every kind (nested, APPLY and LATERAL, a comma), ON and
WHERE with AND, OR, BETWEEN and CASE, clause words in comments and strings,
GROUP BY and HAVING, UNION and EXCEPT, and WITH, recursive or behind an
INSERT.  Then N random UPDATEs and DELETEs: what preview()'s SELECT shows of
each (its rows, how often each is matched, each column's new value) against
the rows the statement itself returns, rolled back.  Tables of the session's
own.  Last, a statement behind another with no ; between, which SQL Server
would run with it: with the counts', the preview's and flow_over()'s text it
runs none.
Test servers only."""
import random, subprocess, sys

drv = sys.argv[1]
seed = int(sys.argv[2]) if len(sys.argv) > 2 else 1
N = int(sys.argv[3]) if len(sys.argv) > 3 else 300

# alias: (table, columns, rows); a column but id is id * its prime % its range, NULL for one row in 5
TABLES = {'o': ('orders', {'customer_id': (7919, 70), 'shipper_id': (104729, 8)}, 90),
          'c': ('customers', {'credit': (6007, 400)}, 60),
          'l': ('lines', {'order_id': (3571, 90), 'product_id': (1299709, 40), 'qty': (17, 9)}, 200),
          'p': ('products', {'discontinued': (13, 2)}, 40),
          's': ('shippers', {}, 8)}
LINKS = [('o', 'c', 'c.id=o.customer_id'), ('l', 'o', 'l.order_id=o.id'), ('l', 'p', 'p.id=l.product_id'), ('o', 's', 's.id=o.shipper_id')]

class Gen:
    def __init__(self, rnd, ms):
        self.r, self.ms = rnd, ms
        self.t = {k: ('#' if ms else '') + v[0] for k, v in TABLES.items()}

    def nl(self): return self.r.choice([' ', '\n', '\n  ', ' /* and ( where */ ', ' -- or from group by\n'])

    def setup(self):
        out = []
        for a, (_, cols, n) in TABLES.items():
            made = ''.join(', case when i %% 5 = %d then null else cast(i as bigint) * %d %% %d + 1 end' % (k + 1, *v) for k, v in enumerate(cols.values()))
            rows = '(select value i from generate_series(1, %d)) g' if self.ms else 'generate_series(1, %d) i'
            out.append('create %stable %s (id int not null%s);' % ('' if self.ms else 'temp ', self.t[a], ''.join(', %s int' % c for c in cols)))
            out.append('insert into %s select i%s from %s;' % (self.t[a], made, rows % n))
        # what an INSERT fills, and a table a recursive WITH is named as (SQL Server's # is not in a WITH's name)
        out.append('create table #sink (x int);' if self.ms else 'create temp table sink (x int); create temp table r as select i n from generate_series(1, 7) i;')
        # PostgreSQL's JIT took 36 of these queries' 37 s (measured)
        return '\n'.join(out + ([] if self.ms else ['set jit = off;']))

    def pred(self, have):
        r, t = self.r, self.r.choice(have)
        c = t + '.' + r.choice(['id', *TABLES[t][1]])
        return r.choice([c + ' is null', c + ' is not null', '%s > %d' % (c, r.randint(0, 90)), '(%s < %d or %s.id < 50)' % (c, r.randint(0, 200), t),
                         'not %s = 3' % c, '%s in (select id from %s where id > 1 and id < 7)' % (c, self.t['s']), '%s between %d and %d' % (c, r.randint(0, 40), r.randint(40, 300)),
                         'case when %s > 9 and %s.id > 3 or %s.id = 1 then 1 else 0 end = 1' % (c, t, t), c + ' is distinct from 5', "'x and y' <> 'where'"])

    def select(self, why):
        """a SELECT, its steps' counts, and the condition :Why gets ('' none)"""
        r, nl = self.r, self.nl
        a = r.choice('ol')
        have, small = [a], '(select * from %s where id < %d) %s' % (self.t[a], r.randint(20, 220), a)
        fr = 'from ' + small
        steps, wa = [([a], fr)], r.choice('ol')
        row = '%s.id = %d' % (wa, r.randint(1, 120)) if why else ''
        for _ in range(r.randint(0, 4)):
            links = [x for x in LINKS if (x[0] in have) != (x[1] in have)]
            if not links: break
            x, y, on = r.choice(links)
            n = y if x in have else x
            on += r.choice([''] * 3 + [' and %s.id > %d' % (n, r.randint(1, 60)), ' or %s.id = 7' % n])
            k = r.random()
            if k < .08:
                fr += '%s%s%s s%s' % (r.choice([' cross join', ',']), nl(), self.t['s'], n)
                steps.append((list(have), fr))
                break
            have.append(n)
            if k < .2: fr += '%sleft join %s %s%sjoin %s z%s on z%s.id < 4%son %s' % (nl(), self.t[n], n, nl(), self.t['s'], n, n, nl(), on)
            elif k < .3: fr += '%s%s (select * from %s %s where %s) %s' % (nl(), 'cross apply' if self.ms else 'cross join lateral', self.t[n], n, on, n)
            else:   # PostgreSQL's FULL JOIN takes an equality alone
                full = 'full outer join' if self.ms or on.count(' ') == 0 else 'join'
                fr += '%s%s%s%s %s%s%son %s' % (nl(), r.choice(['join', 'inner join', 'left join', 'left outer join', 'right join', full]), nl(), self.t[n], r.choice(['', 'as ']), n, nl(), on)
            steps.append((list(have), fr))
        want = ['select count(*) ' + s + (' where ' + row if why else '') for h, s in steps if not why or wa in h]
        ok = not why or wa in have
        ps = [self.pred(have) for _ in range(r.randint(0, 4))]
        if len(ps) > 1 and r.random() < .2:   # an OR: one condition, whole
            j = r.randrange(1, len(ps))
            ps = [' and '.join(ps[:j]) + nl() + 'or ' + ' and '.join(ps[j:])]
        body, q = fr, fr
        for i in range(len(ps)):
            body = '%s where (%s)' % (fr, ' and '.join(ps[:i + 1]))
            if ok: want.append('select count(*) %s%s' % (body, ' and ' + row if why else ''))
        if ps: q += nl() + 'where ' + (nl() + 'and ').join(ps)
        items = a + '.id i, 1 k'
        if r.random() < .35:
            g = r.choice(have) + '.id'
            of = 'select count(*) from (select %s g %s group by %s having (%%s)%s) q' % (g, body.replace('%', '%%'), g, ' and max(case when %s then 1 else 0 end) = 1' % row if why else '')
            items = g + ' i, count(*) k'
            q += '%sgroup by%s%s' % (nl(), nl(), g if self.ms or r.random() < .7 else '1')
            if ok: want.append(of % '1=1')
            if r.random() < .5:
                h = r.choice(['count(*) > 1', 'count(*) > 3 or max(1) = 2'])
                q += nl() + 'having ' + h
                if ok: want.append(of % h)
        return 'select %s%s%s' % (items, nl(), q), want, row

    def query(self, why):
        r, nl = self.r, self.nl
        if not why and r.random() < .1:   # rows of its own, no counts inside
            w = 'with%s%s r as%s(select 1 n union all select n + 1 from r where n < %d)' % (nl(), '' if self.ms else 'recursive', nl(), r.randint(3, 60))
            end = r.choice(['', ' option (maxrecursion 70)']) if self.ms else ''
            return '%s%sselect n from r where n > 2%s' % (w, nl(), end), [w + ' select count(*) from r', w + ' select count(*) from r where n > 2'], ''
        q, want, row = self.select(why)
        k = 1 if why else r.random()
        if k < .2:
            q2, w2, _ = self.select(0)
            q, want = q + nl() + r.choice(['union all', 'union', 'except']) + nl() + q2, want + w2
        elif k < .4:   # PostgreSQL's may be named as a table it reads
            n = r.choice(['x'] if self.ms else ['orders', 'lines', 'x'])
            named = r.random() < .5
            w, col, last = 'with %s%s as%s(%s%s)' % (n, '(id, k)' if named else '', nl(), q, nl()), 'id' if named else 'i', n
            if r.random() < .5:
                w += ',%sb as (select %s from %s where %s > 5)' % (nl(), col, n, col)
                want += ['%s select count(*) from %s' % (w, n), '%s select count(*) from b' % w]
                last = 'b'
            want += ['%s select count(*) from %s' % (w, last), '%s select count(*) from %s where %s > 9' % (w, last, col)]
            into = r.choice(['', 'insert into %ssink%s' % ('#' if self.ms else '', nl())])
            return '%s%s%sselect %s from %s where %s > 9' % (into, w, nl(), col, last, col), want, ''
        return q + r.choice(['', '\norder by 1']), want, row

    def change(self):
        """an UPDATE or DELETE that returns its rows' ids and new values, and how many columns it sets"""
        r, nl, ms = self.r, self.nl, self.ms
        a = r.choice('ol')
        cols = r.sample(list(TABLES[a][1]), r.randint(0, 2))
        links = [((set(x[:2]) - {a}).pop(), x[2]) for x in LINKS if a in x[:2]]
        b, on = r.choice(links) if r.random() < .6 else ('', '')
        have = [a] + ([b] if b else [])
        val = lambda c: r.choice(['%s + 1' % r.choice([a + '.' + c, have[-1] + '.id']), 'null', str(r.randint(0, 99)), have[-1] + '.' + r.choice(['id', *TABLES[have[-1]][1]]),
                                  "case when %s.id in (1, 2, 3) then 4 else 5 end" % a, 'default', '(select max(id) from %s where id < 5)' % self.t['s']])
        sets = []
        for c in cols:
            v = val(c)
            if ms and v != 'default' and r.random() < .2: sets.append('%s += %s' % (c, v))
            else: sets.append('%s%s = %s' % (r.choice([a + '.', '']) if ms else '', r.choice([c, ('[%s]' if ms else '"%s"') % c]), v))
        ps = [self.pred(have) for _ in range(r.randint(0, 2))]
        t, named = self.t[a], r.random() < .8 or not ms or b
        out = ', '.join('%s.%s' % ('inserted' if cols else 'deleted', c) if ms else '%s.%s' % (a, c) for c in ['id'] + cols)
        verb = 'update' if cols else 'delete' + r.choice([' from', ''] if ms else [' from'])
        if ms:
            to = r.choice([a, t]) if named else t
            fr = nl() + 'from %s %s' % (t, a) + (nl() + 'join %s %s on %s' % (self.t[b], b, on) if b else '') if named else ''
            if not named: ps, sets = [p.replace(a + '.', t + '.') for p in ps], [s.replace(a + '.', t + '.') for s in sets]
            elif to == t: sets = [s[2:] if s.startswith(a + '.') else s for s in sets]   # SET's own column has no alias there
            s = verb + ' ' + to + nl() + ('set ' + (',' + nl()).join(sets) + nl() if sets else '') + 'output ' + out + fr
        else:
            if b: ps.insert(0, on)
            s = '%s %s%s%s%s' % (verb, t, r.choice([' as ', ' ']), a, nl()) + ('set ' + (',' + nl()).join(sets) + nl() if sets else '') + (('from ' if cols else 'using ') + self.t[b] + ' ' + b if b else '')
        s += nl() + 'where ' + (nl() + 'and ').join(ps) if ps else ''
        return s + ('' if ms else nl() + 'returning ' + out), len(cols)

def call(args, text):
    p = subprocess.run([drv, *args], input=text.encode(), capture_output=True, timeout=300)
    if p.returncode: sys.exit('test_sql %s failed: %s' % (args, p.stderr.decode()[:600]))
    return p.stdout.decode()

rc = 0
for ms in (1, 0):
    g = Gen(random.Random(seed), ms)
    cases = [g.query(i % 2) for i in range(N)]
    made = [m.split(' ', 1) for m in call(['flow', '0' if ms else 'p'], ''.join('%s\0%s\0' % (q, why) for q, _, why in cases)).split('\0')[:-1]]
    batch = ("set nocount on;\n" if ms else '') + g.setup()
    for i, ((_, want, _), (_, q)) in enumerate(zip(cases, made)):
        batch += "\nselect 'case %d';\n%s" % (i, q) + ''.join("\nselect 'want', (%s);" % w if not w.startswith('with') else "\n%s;" % w.replace(' select count(*)', " select 'want', count(*)", 1) for w in want)
    if len(batch) >= 1 << 20: sys.exit('test_sql takes 1 MB: a smaller N')
    out = call(['run', '-t'] + ([] if ms else ['-p']), batch)
    got, exp = [{} for _ in cases], [[] for _ in cases]
    i = -1
    for l in out.split('\n'):
        f = l.split('\t')
        if l.startswith('case '): i = int(l[5:])
        elif len(f) == 2 and f[0] == 'want': exp[i].append(int(f[1]))
        elif len(f) == 2 and f[0].isdigit(): got[i][int(f[0])] = int(f[1])
        elif l.startswith(('ERROR', 'Msg ')): sys.exit('case %d: %s\n%s\n%s' % (i, l, cases[i][0], made[i][1]))
    bad = [i for i, (_, want, _) in enumerate(cases) if len(exp[i]) != len(want) or int(made[i][0]) != len(want) or [got[i].get(k) for k in range(len(want))] != exp[i]]
    for i in bad[:2]: print('DIFF got %s want %s\n%s\nwhy: %s\n%s' % (got[i], exp[i], *cases[i][::2], made[i][1]))
    print('%s row counts seed %d: %d queries, %d counts, %d queries differ' % ('mssql' if ms else 'pg', seed, N, sum(map(len, exp)), len(bad)))
    rc |= bool(bad)

    cases = [g.change() for _ in range(N)]
    made = [m.split(' ', 1) for m in call(['preview', '0' if ms else 'p'], ''.join('%s\0\0' % q for q, _ in cases)).split('\0')[:-1]]
    batch = ("set nocount on;\n" if ms else '') + g.setup() + ('' if ms else '\ncommit;')   # what a rollback leaves
    for i, (r, p) in enumerate(made):
        if r != '0': sys.exit('change %d: preview() says %s\n%s' % (i, r, cases[i][0]))
    for i, ((q, _), (_, p)) in enumerate(zip(cases, made)):
        batch += "\nselect 'case %d';\n%s;\nselect 'real';\nbegin%s;\n%s;\nrollback;" % (i, p, ' tran' if ms else '', q)
    seen, real, at = [[] for _ in cases], [[] for _ in cases], None
    for l in call(['run', '-t'] + ([] if ms else ['-p']), batch).split('\n'):
        f = l.split('\t')
        if l.startswith('case '): i, at = int(l[5:]), seen
        elif l == 'real': at = real
        elif l.startswith(('ERROR', 'Msg ')): sys.exit('change %d: %s\n%s\n%s' % (i, l, cases[i][0], made[i][1]))
        elif at and (f[0].isdigit() or f[0] == 'NULL'): at[i].append(f)
    bad, rows, twice = [], 0, 0
    for i, ((_, n), (r, p)) in enumerate(zip(cases, made)):
        many, by = 'as matches' in p, {}
        for f in seen[i]:   # [matches,] now, new, ..., the row (its id first)
            by.setdefault(f[many + 2 * n], []).append(f)
        ok = r == '0' and {f[0] for f in real[i]} == set(by) and len(real[i]) == len(by)
        for f in real[i] if ok else []:
            new = {tuple(x[many + 2 * k + 1].replace('DEFAULT', 'NULL') for k in range(n)) for x in by[f[0]]}
            ok &= tuple(f[1:]) in new and (not many or all(int(x[0]) == len(by[f[0]]) for x in by[f[0]]))
            rows, twice = rows + 1, twice + (len(new) > 1)
        if not ok: bad.append(i)
    for i in bad[:2]: print('DIFF %s\n%s %s\npreview %s\nreal %s' % (cases[i][0], *made[i], seen[i][:5], real[i][:5]))
    print('%s previews seed %d: %d changes of %d rows (%d with more than one new value), %d differ' % ('mssql' if ms else 'pg', seed, N, rows, twice, len(bad)))
    rc |= bool(bad)

# WRITETEXT, which no list of flow.c's names: it runs behind the plain SELECT, and behind no text made
ride = " writetext #x.c @p 'RAN'"
made = [call([m, '0'], q + ride + '\0\0').split('\0')[0].split(' ', 1)[1] for m, q in (('flow', 'select i from #x'), ('flow', 'select i from #x where i = 1'), ('preview', 'update #x set i = 2'), ('preview', 'delete a from #x a where i = 1'),
         ('over', 'select i from #x'), ('over', 'select top 1 i from #x order by i'), ('over', 'with a as (select i from #x) select i from a'))]
batch = "set nocount on;\ncreate table #x (i int, c text);\ninsert #x values (1, 'as it was');\ndeclare @p binary(16) = (select textptr(c) from #x);"
for t in made + ['select i from #x' + ride]:
    batch += "\nbegin try exec sp_executesql N'%s', N'@p binary(16)', @p; end try begin catch select 'refused'; end catch;\nselect 'is', c from #x;" % t.replace("'", "''")
got = [l for l in call(['run', '-t'], batch).split('\n') if l.startswith(('refused', 'is\t'))]
if got != ['refused', 'is\tas it was'] * len(made) + ['is\tRAN']: rc = print('DIFF a statement behind another: %s\n%s' % (got, batch)) or 1
else: print('mssql: a statement behind another ran with none of %d texts' % len(made))
sys.exit(rc)
