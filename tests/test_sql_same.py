"""Package 22's "is it still the same query?" (src/sql/same.c) against the
servers (args: DRIVER; DRIVER is test_sql): rewrites that are wrong, each of
which its made-up databases must show, and rewrites that are right only
because a key, a foreign key or a NOT NULL holds, none of which may differ in
any; at least five databases must give rows.  Test servers only: in tempdb,
and in a schema of PostgreSQL's, dropped after."""
import subprocess, sys

drv = sys.argv[1]
S = 'homeros_same'
BOTH = """create table S.shippers (id int primary key, name varchar(50));
create table S.customers (id int primary key, name varchar(50) not null, country varchar(2), credit smallint, boss int references S.customers (id));
create table S.products (id int primary key, name varchar(50) not null, price decimal(9, 2) not null, discontinued int not null, constraint ps unique (price, discontinued));
create table S.orders (id bigint primary key, customer_id int not null references S.customers (id), status varchar(50) not null, placed date not null, shipper_id int references S.shippers (id));
create table S.lines (order_id bigint not null references S.orders (id), nr int not null, product_id int not null references S.products (id), qty int not null, note varchar(50), code varchar(9), primary key (order_id, nr));
create table S.parts (order_id bigint not null, nr int not null, part int not null, "a b" int, foreign key (order_id, nr) references S.lines (order_id, nr));
create table S.slots (k int unique, nm varchar(9) not null unique);
create table S.uses (id int primary key, k int not null references S.slots (k));
create table S.days (d date primary key, w date, hr time, pc decimal(3, 1) not null, nm varchar(9) not null, cc varchar(3) not null);
create unique index dn on S.days (nm) where w is null;
create view S.open_orders as select id, status from S.orders where status = 'open';"""
# a column of every type values are made for, each NOT NULL: none fails
KINDS = {'0': """a tinyint, b smallint, c int, d bigint, e decimal(38, 38), f numeric(5, 5), g money, h smallmoney, i float, j real, k bit, l char(1), m varchar(2), n nchar(3), o nvarchar(max), p text, q ntext, r sysname, s datetime, t datetime2(0), u datetimeoffset, v date,
 w smalldatetime, x time(3), y uniqueidentifier, z rowversion, aa xml, ab binary(1), ac varbinary(8), ad sql_variant, ae hierarchyid, af geometry, ag geography""",
 'p': """a smallint, b integer, c bigint, d decimal(38, 38), e numeric(600, 500), f numeric(3, 5), g money, h real, i double precision, j oid, k boolean, l bit(8), m varbit, n char(1), o varchar(2), p text, q name, r timestamp(0), s timestamptz, t date, u time, v timetz, w uuid, x json, y jsonb, z xml,
 aa bytea, ab interval, ac inet, ad cidr, ae int[], af S.mood, ag S.small"""}
COLS = [c.split()[0] for k in KINDS.values() for c in k.replace('\n', '').split(', ') if c.split()[0].isalpha()][:33]
ALL = ' and '.join(c + ' is not null' for c in COLS)
ODD = "'x' in ('2026-12-31', '9999-12-31', '0001-01-01', '20260230', '2026-05-01T10:00', '2026-05-01 25:00', '2026-05-01 10:00:00+02:00', '12345678', '24:10', '9:30', '10:00:00.1234567', 'dééé', 'n-m-l-k-j-i-h-g-f-e-d-c-b-a-z-y-x-w-v') or 1 in (99999999999, 0.005, 3000, 99.96)"
# before, after, same?
P = [
    ("select s.id from S.shippers s where s.id not in (select o.shipper_id from S.orders o)", "select s.id from S.shippers s where not exists (select 1 from S.orders o where o.shipper_id=s.id)", 0),
    ("select o.id,l.nr from S.orders o left join S.lines l on l.order_id=o.id and l.qty>5", "select o.id,l.nr from S.orders o left join S.lines l on l.order_id=o.id where l.qty>5", 0),
    ("select customer_id,count(*) from S.orders group by customer_id", "select customer_id,count(shipper_id) from S.orders group by customer_id", 0),
    ("select id from S.customers where country<>'NL'", "select id from S.customers where country is distinct from 'NL'", 0),
    ("select customer_id from S.orders where status='open' union select customer_id from S.orders where status='shipped'", "select customer_id from S.orders where status='open' union all select customer_id from S.orders where status='shipped'", 0),
    ("select c.id from S.customers c where exists(select 1 from S.orders o where o.customer_id=c.id)", "select c.id from S.customers c join S.orders o on o.customer_id=c.id", 0),
    ("select o.id,s.name from S.orders o left join S.shippers s on s.id=o.shipper_id", "select o.id,s.name from S.orders o join S.shippers s on s.id=o.shipper_id", 0),
    ("select order_id from S.lines where qty between 3 and 9", "select order_id from S.lines where qty>=3 and qty<9", 0),
    ("select order_id from S.lines where qty<=9 or qty>100", "select order_id from S.lines where qty<=9", 0),
    ("select id from S.products where price>=1.25", "select id from S.products where price>1.25", 0),
    ("select o.id,sum(l.qty) from S.orders o left join S.lines l on l.order_id=o.id group by o.id", "select l.order_id,sum(l.qty) from S.lines l group by l.order_id", 0),
    ("select id from S.orders where placed < '2026-03-01'", "select id from S.orders where placed <= '2026-02-28' and placed > '2026-01-01'", 0),
    ("select id from S.orders where placed < '2026-03-17'", "select id from S.orders where placed <= '2026-03-17'", 0),
    ("select customer_id from S.orders group by customer_id having count(*) > 5", "select customer_id from S.orders group by customer_id having count(*) > 4", 0),
    ("select id from S.customers where country='NL' and credit>250 and name='x'", "select id from S.customers where country='NL' and credit>=250 and name='x'", 0),
    ("select id from S.open_orders", "select id from S.orders", 0),
    ("select order_id from S.lines where cast(code as int) > 1", "select order_id from S.lines where cast(code as int) >= 1", 0),
    ("select name from S.shippers where name > 'm'", "select name from S.shippers where name >= 'm'", 0),
    ("select part, \"a b\" from S.parts", "select part, 0 from S.parts", 0),
    ("with x as (select id from S.orders) select id from x where id < 3", "select id from S.orders where id < 4;", 0),
    ("select order_id from S.lines", "select distinct order_id from S.lines", 0),   # half of its key
    # an error where the other gives rows, either way round
    ("select qty / nullif(product_id, 0) from S.lines", "select qty / product_id from S.lines", 0),
    ("select qty / product_id from S.lines", "select qty / nullif(product_id, 0) from S.lines", 0),
    ("select id from S.customers where name = (select s.name from S.shippers s where s.id > 0)", "select id from S.customers where name in (select s.name from S.shippers s where s.id > 0)", 0),
    # only a string one longer, a time, a whole string of wide characters shows it
    ("select d from S.days where nm > 'mx' and nm < 'my'", "select d from S.days where nm > 'mx' and nm < 'my' and w is null and w is not null", 0),
    ("select d from S.days where hr = '13:45'", "select d from S.days where hr = '13:45' and w is null and w is not null", 0),
    ("select d from S.days where cc > 'éé'", "select d from S.days where cc >= 'éé'", 0),
    ("select nm from S.days", "select distinct nm from S.days", 0),   # a key of some rows only
    # right because equal values of a key are one, however they are written
    ("select d from S.days where d >= '2026-01-01'", "select distinct d from S.days where d >= '2026-01-01'", 1),
    ("select id from S.uses where id < 0.5", "select distinct id from S.uses where id < 0.5", 1),
    ("select nm from S.slots where nm in ('Q', 'q')", "select distinct nm from S.slots where nm in ('Q', 'q')", 1),
    ("select d from S.days where pc < 100", "select d from S.days where pc <= 100", 1),
    ("select id from S.uses where exists (select 1 from S.slots)", "select id from S.uses where exists (select 1 from S.slots) and k is not null", 1),
    ("select count(*) from S.kinds", "select count(*) from S.kinds where " + ALL, 1),
    ("select id from S.kinds where (id > 2 or %s) and %s" % (ODD, ALL), "select id + 0 from S.kinds where (id > 2 or %s) and %s" % (ODD, ALL), 1),
    # right because the column is NOT NULL and its foreign key's row is there, once
    ("select o.id,c.name from S.orders o left join S.customers c on c.id=o.customer_id", "select o.id,c.name from S.orders o join S.customers c on c.id=o.customer_id", 1),
    ("select o.id from S.orders o", "select o.id from S.orders o join S.customers c on c.id=o.customer_id", 1),
    ("select id from S.customers where boss is not null", "select c.id from S.customers c join S.customers b on b.id=c.boss", 1),
    ("select p.part from S.parts p", "select p.part from S.parts p join S.lines l on l.order_id=p.order_id and l.nr=p.nr join S.orders o on o.id=l.order_id join S.products q on q.id=l.product_id join S.customers c on c.id=o.customer_id", 1),
    # right because a key's values differ
    ("select id from S.orders", "select distinct id from S.orders", 1),
    ("select order_id,nr from S.lines", "select distinct order_id,nr from S.lines", 1),
    ("select price,discontinued from S.products", "select distinct price,discontinued from S.products", 1),
    ("select count(*) from S.lines", "select count(note) + sum(case when note is null then 1 else 0 end) from S.lines having count(*) > 0 union all select count(*) from S.lines having count(*) = 0", 1),
    ("select count(*) from S.orders", "select count(customer_id) from S.orders", 1),
    ("select id from S.customers where id in (select customer_id from S.orders)", "select id from S.customers c where exists(select 1 from S.orders o where o.customer_id=c.id)", 1),
    ("select x.nr from (select nr,qty from S.lines where qty>3) x where x.qty<8", "with x as (select nr,qty from S.lines where qty>3) select nr from x where qty<8", 1),
    ("select distinct customer_id,status from S.orders order by 1", "select customer_id,status from S.orders group by customer_id,status", 1),
    ("select id from S.orders where status='open' or shipper_id=2", "select id from S.orders where status='open' union select id from S.orders where shipper_id=2", 1),
]
MS = [("select d from S.days where year(w) = 2031", "select d from S.days where year(w) = 2031 and w is null", 0),
      ("select top 2 id, id + 1 from S.orders order by id", "select top 2 id, id + 1 from S.orders order by id desc", 0),
      ("select top 9 * from S.uses u join S.slots s on s.k = u.k order by u.id", "select top 9 * from S.uses u join S.slots s on s.k = u.k order by u.id, s.nm", 1),
      ("select top 2 id from S.orders order by id", "select id from S.orders order by id offset 0 rows fetch next 2 rows only", 1),
      ("select top 2 id from S.orders order by id", "select top 2 id from S.orders order by id desc", 0),
      ("select [o].[id] from [S].[orders] [o] with (nolock) option (maxdop 1)", "select S.orders.id from S.orders", 1)]
PG = [("select d from S.days where extract(year from w) = 2031", "select d from S.days where extract(year from w) = 2031 and w is null", 0),
      ("select count(*) from S.one where u is null", "select count(distinct 1) from S.one where u is null", 1),
      ("select id from S.kinds where af = 'so so'", "select id from S.kinds where af >= 'so so'", 0),
      ("select id from S.orders order by id limit 2", "select id from S.orders order by id fetch first 2 rows only", 1),
      ("select id from S.orders order by id limit 2", "select id from S.orders order by id desc limit 2", 0),
      ('select "o"."id" from "S"."orders" "o"', "select S.orders.id from S.orders", 1),
      ("with recursive r as (select 1 n union all select n + 1 from r where n < 3) select n, id from r join S.orders on id = n", "select id, id from S.orders where id < 4", 0)]

rc = 0
for kind in '0p':
    drop = 'drop view if exists S.open_orders; drop table if exists ' + ('S.one, ' if kind == 'p' else '') + 'S.kinds, S.days, S.uses, S.slots, S.parts, S.lines, S.orders, S.products, S.customers, S.shippers; ' + ('drop type if exists S.mood; drop domain if exists S.small; ' if kind == 'p' else '') + 'drop schema if exists S;'
    TABLES = BOTH.replace('create view', ('create type S.mood as enum (\'bad\', \'so so\', \'good\'); create domain S.small as int check (value < 2147483647);\ncreate table S.one (id int primary key, u int, unique nulls not distinct (u));\n' if kind == 'p' else '') + 'create table S.kinds (id int primary key, ' + KINDS[kind].replace(',\n', ',').replace(', ', ' not null, ').replace(' not null, 38)', ', 38)').replace(' not null, 5)', ', 5)').replace(' not null, 500)', ', 500)').replace(' rowversion not null', ' rowversion') + ' not null);\ncreate view')
    make = TABLES if kind == 'p' else 'exec(N\'%s\');' % TABLES.split('create view')[0].replace("'", "''") + "exec(N'create view%s');" % TABLES.split('create view')[1].replace("'", "''")
    start = ('use tempdb; ' if kind == '0' else '') + drop + ("exec('create schema S');" if kind == '0' else 'create schema S;') + make
    pairs = P + (MS if kind == '0' else PG)
    text = '\0'.join([start] + [x for a, b, _ in pairs for x in (a, b)]).replace('S.', S + '.').replace('schema S', 'schema ' + S).replace('exists S;', 'exists %s;' % S).replace('"S"', '"%s"' % S).replace('[S]', '[%s]' % S) + '\0'
    r = subprocess.run([drv, 'same', kind], input=text.encode(), capture_output=True, timeout=300)
    err = r.stderr.decode('latin1')
    out = r.stdout.decode('latin1').split('\0')[:-1]
    if r.returncode or err or len(out) != len(pairs): sys.exit('test_sql same %s: %d %d of %d\n%s' % (kind, r.returncode, len(out), len(pairs), err))
    bad, less = 0, 300
    for (a, b, same), o in zip(pairs, out):
        head, _, show = o.partition('\n')
        got, ran, some = map(int, head.split())
        less = min(less, some)
        if got != 1 - same or ran < (150 if 'cast(' in a or ' / ' in a or '= (' in a else 300) or some < 5 or (not same and not show):
            bad += 1
            print('DIFF %s, want %d\n%s\n%s\n%s' % (head, 1 - same, a, b, show[:900]))
        elif '-v' in sys.argv: print(head, a[:60], '\n' + show if not same else '')
    print('%s: %d rewrites, %d wrong as told; the fewest databases with rows: %d of 300; %d answers differ' % ('mssql' if kind == '0' else 'pg', len(pairs), sum(not s for *_, s in pairs), less, bad))
    subprocess.run([drv, 'run', '-t'] + (['-p'] if kind == 'p' else []), input=(('use tempdb; ' if kind == '0' else '') + drop).replace('S.', S + '.').replace('exists S;', 'exists %s;' % S).encode(), capture_output=True)
    rc |= bool(bad)
sys.exit(rc)
