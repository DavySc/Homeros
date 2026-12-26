#!/usr/bin/env python3
"""Random queries with a place (|) in each, and the names a server accepts
there: the truth tests/test_snip_scope.c holds scope.c to.

  scope.py ms|pg|ora SEED COUNT 'client command' >> tests/snip_scope.txt

The client command reads SQL on stdin (sqlcmd -h -1 -W, psql -At, sqlplus
-s); each name is tried by the server compiling the query with it, nothing
is run.  A line: the dialect, the query, the names, tab-separated.  All
columns are ints, so only a name can be wrong."""
import random, subprocess, sys

# tables that share names, as scope mistakes show only then
TABLES = {"t1": "a b c", "t2": "b d", "t3": "a e", "t4": "f"}
COLS = "a b c d e f g h p q".split()
ALIASES = "t1 t2 t3 t4 x y z v w".split()


class Gen:
    def __init__(s, r, dia):
        s.r, s.dia, s.n = r, dia, 0

    def alias(s, used):
        a = s.r.choice([x for x in "xyzvw" if x not in used] or ["u%d" % len(used)])
        used.append(a)
        return a

    def expr(s, hole):
        """an int expression; '|' if the place is here"""
        return "|" if hole else s.r.choice(["1", "2", "3"])

    # A FROM item: text, and what it can see is the server's business; the
    # place goes in at most one item (hole).
    def item(s, depth, ctes, used, hole, first):
        k = s.r.random()
        if hole and depth < 3 and s.r.random() < 0.6:
            q = s.query(depth + 1, ctes, True)
            a = s.alias(used)
            if not first and s.r.random() < 0.5:
                if s.dia == "ms":
                    return " cross apply (%s) %s" % (q, a), False
                return " cross join lateral (%s) %s" % (q, a), False
            return ("" if first else s.r.choice([" cross join ", ", "])) + "(%s) %s" % (q, a), False
        if k < 0.15 and depth < 3:
            q = s.query(depth + 1, ctes, False)
            a = s.alias(used)
            t = "(%s) %s" % (q, a)
        else:
            n = s.r.choice(list(TABLES) + ctes * 2)
            if n in used or s.r.random() < 0.6:
                t = n + s.r.choice([" ", " as "] if s.dia != "ora" else [" "]) + s.alias(used)
            else:
                used.append(n)
                t = n
        if first:
            return t, hole
        j = s.r.random()
        if j < 0.25:
            return ", " + t, hole
        if j < 0.4:
            return " cross join " + t, hole
        w = s.r.choice([" join ", " left join ", " inner join ", " left outer join "])
        here = hole and s.r.random() < 0.7
        return w + t + " on 1 = " + s.expr(here), hole and not here

    def from_(s, depth, ctes, hole):
        used, out, n = [], "", s.r.randint(1, 3)
        at = s.r.randrange(n) if hole else -1
        for i in range(n):
            t, left = s.item(depth, ctes, used, i == at, i == 0)
            out += t
            hole = left if i == at else hole
        return " from " + out, hole

    def query(s, depth, ctes, hole):
        """a SELECT of ints; outputs named"""
        spot = s.r.choice(["list", "where", "from", "from", "sub", "sub", "order"]) if hole else ""
        if spot == "from" and depth >= 3:
            spot = "where"
        if spot == "order" and depth:
            spot = "where"
        fr, left = s.from_(depth, ctes, spot == "from")
        if left:
            spot = "where"
        n = s.r.randint(1, 3)
        names = s.r.sample("abdgh", n)
        items = []
        for i, c in enumerate(names):
            e = "4" if spot == "order" else s.expr(spot == "list" and i == 0)   # (T-SQL's ORDER BY after a UNION takes an inner 1 for an item 1)
            items.append("%s as %s" % (e, c) if s.r.random() < 0.6 or s.dia != "ms" else "%s = %s" % (c, e))
        r = "select " + ", ".join(items) + fr
        sub = depth < 3 and (spot == "sub" or s.r.random() < 0.2)
        if spot == "sub" and not sub:
            spot = "where"
        w = []
        if spot == "where":
            w.append("1 = |")
        if sub:
            q = s.query(depth + 1, ctes, spot == "sub")
            w.append("exists (%s)" % q)
        if w:
            r += " where " + " and ".join(w)
        if spot == "order":
            if s.r.random() < 0.3:
                r += " union all select " + ", ".join(["1"] * n) + s.from_(depth, ctes, False)[0]
            r += " order by |"
        elif depth and s.r.random() < 0.1 and not s.dia == "ora":
            r += " union all select " + ", ".join(["1"] * n) + s.from_(depth, ctes, False)[0]
        return r

    def statement(s):
        r, d = s.r, s.dia
        k = r.random()
        if k < 0.72:
            ctes, w = [], []
            n = r.choice([0, 0, 1, 2])
            at = r.randrange(n) if n and r.random() < 0.3 else -1
            for i in range(n):
                name = "c%d" % (i + 1) if d == "ms" or r.random() < 0.8 or "t4" in ctes else "t4"   # a table's name: in itself the table (T-SQL: itself)
                if r.random() < 0.3:
                    w.append("%s (g, h) as (select 1 as a, %s as b%s)" % (name, "|" if i == at else "2", s.from_(1, list(ctes), False)[0]))
                else:
                    w.append("%s as (%s)" % (name, s.query(1, list(ctes), i == at)))
                ctes.append(name)
            return ("with " + ", ".join(w) + " " if w else "") + s.query(0, ctes, at < 0)
        t = r.choice(["t1", "t2"])
        c = {"t1": "c", "t2": "d"}[t]
        if k < 0.77:
            return "update %s set %s = %s where %s" % (t, c, *r.choice([("|", "1 = 1"), ("1", "1 = |")]))
        if k < 0.82 and d == "ms":
            return "update x set %s = | from %s x join t3 y on 1 = 1" % (c, t)
        if k < 0.82 and d == "pg":
            return "update %s x set %s = | from t3 y where 1 = 1" % (t, c)
        if k < 0.87:
            return r.choice(["delete from %s where 1 = |" % t] + (["delete x from %s x join t3 y on 1 = |" % t] if d == "ms" else ["delete from %s using t3 y where 1 = |" % t] if d == "pg" else []))
        if k < 0.93 or d == "pg":
            q = "select |" + s.from_(1, [], False)[0]
            return "insert into %s (%s) " % (t, c) + (q if r.random() < 0.5 or d == "ora" else "values ((%s))" % q)
        on, act = r.choice([("|", "not matched then insert (%s) values (1)" % c), ("1", "matched then update set %s = |" % c)])   # (Oracle refuses an update of a column its ON has)
        return "merge into %s x using t3 y on (1 = %s) when %s" % (t, on, act) + (";" if d == "ms" else "")


def ask(dia, cmd, tries):
    """for each query whether the server takes it"""
    q = lambda t: t.replace("'", "''")
    if dia == "ms":
        head = "set nocount on; create table #q (i int primary key, s nvarchar(max));\n"
        rows = "".join("insert #q values (%d, N'%s');\n" % (i, q(t)) for i, t in enumerate(tries))
        tail = """go
declare @i int = 0, @s nvarchar(max), @n int = %d; set nocount on;
while @i < @n begin
  select @s = s from #q where i = @i;
  begin try exec('if 1 = 0 begin ' + @s + ' end'); print '1' end try begin catch print '0' end catch;
  set @i += 1 end
go
""" % len(tries)
        ddl = "".join("create table %s (%s);\n" % (t, ", ".join(c + " int" for c in v.split())) for t, v in TABLES.items())
        text = "use tempdb;\ngo\ndrop table if exists t1, t2, t3, t4;\n" + ddl + "go\n" + head + rows + tail
    elif dia == "pg":
        ddl = "".join("create temp table %s (%s);\n" % (t, ", ".join(c + " int" for c in v.split())) for t, v in TABLES.items())
        text = "set client_min_messages = error;\n" + ddl + "create function pg_temp.ok(s text) returns int language plpgsql as $$ begin execute 'explain ' || s; return 1; exception when others then return 0; end $$;\n"
        text += "".join("select pg_temp.ok('%s');\n" % q(t) for t in tries)
    else:
        ddl = "".join("begin execute immediate 'drop table %s purge'; exception when others then null; end;\n/\ncreate table %s (%s);\n" % (t, t, ", ".join(c + " int" for c in v.split())) for t, v in TABLES.items())
        text = "set feedback off heading off pages 0 define off\n" + ddl
        text += "create or replace function scope_ok(s varchar2) return number is c integer := dbms_sql.open_cursor; begin begin dbms_sql.parse(c, s, dbms_sql.native); dbms_sql.close_cursor(c); return 1; exception when others then dbms_sql.close_cursor(c); return 0; end; end;\n/\n"
        text += "".join("select scope_ok('%s') from dual;\n" % q(t) for t in tries) + "exit\n"
    out = subprocess.run(cmd, shell=True, input=text, capture_output=True, text=True).stdout
    got = [l.strip() for l in out.split("\n") if l.strip() in ("0", "1")]
    if len(got) != len(tries):
        sys.exit("%d answers for %d queries:\n%s" % (len(got), len(tries), out[:2000]))
    return got


def main():
    dia, seed, count, cmd = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), sys.argv[4]
    r, seen = random.Random(seed), []
    while len(seen) < count:
        q = Gen(r, dia).statement()
        if q.count("|") == 1 and q not in seen:
            seen.append(q)
    words = ["1"] + COLS + ["%s.%s" % (a, c) for a in ALIASES + ["c1", "c2"] for c in COLS]
    ok = ask(dia, cmd, [q.replace("|", w) for q in seen for w in words])
    for i, q in enumerate(seen):
        got = ok[i * len(words):(i + 1) * len(words)]
        if got[0] == "1":   # else the query itself is wrong
            print(dia, q, " ".join(w for w, g in zip(words[1:], got[1:]) if g == "1"), sep="\t")


main()
