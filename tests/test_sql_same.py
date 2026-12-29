"""Package 22's "is it still the same query?" (src/sql/same.c) against the
servers (args: DRIVER; DRIVER is test_sql): rewrites that are wrong, each of
which its made-up databases must show, and rewrites that are right only
because a key, a foreign key or a NOT NULL holds, none of which may differ in
any; at least five databases must give rows.  Test servers only: in tempdb,
and in a schema of PostgreSQL's, dropped after."""
import subprocess, sys

drv = sys.argv[1]
S = 'homeros_same'
TABLES = """create table S.shippers (id int primary key, name varchar(50));
create table S.customers (id int primary key, name varchar(50) not null, country varchar(2), credit smallint, boss int references S.customers (id));
create table S.products (id int primary key, name varchar(50) not null, price decimal(9, 2) not null, discontinued int not null, constraint ps unique (price, discontinued));
create table S.orders (id bigint primary key, customer_id int not null references S.customers (id), status varchar(50) not null, placed date not null, shipper_id int references S.shippers (id));
create table S.lines (order_id bigint not null references S.orders (id), nr int not null, product_id int not null references S.products (id), qty int not null, note varchar(50), code varchar(9), primary key (order_id, nr));
create table S.parts (order_id bigint not null, nr int not null, part int not null, "a b" int, foreign key (order_id, nr) references S.lines (order_id, nr));
create view S.open_orders as select id, status from S.orders where status = 'open';"""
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
MS = [("select top 2 id from S.orders order by id", "select id from S.orders order by id offset 0 rows fetch next 2 rows only", 1),
      ("select top 2 id from S.orders order by id", "select top 2 id from S.orders order by id desc", 0),
      ("select [o].[id] from [S].[orders] [o] with (nolock) option (maxdop 1)", "select S.orders.id from S.orders", 1)]
PG = [("select id from S.orders order by id limit 2", "select id from S.orders order by id fetch first 2 rows only", 1),
      ("select id from S.orders order by id limit 2", "select id from S.orders order by id desc limit 2", 0),
      ('select "o"."id" from "S"."orders" "o"', "select S.orders.id from S.orders", 1),
      ("with recursive r as (select 1 n union all select n + 1 from r where n < 3) select n, id from r join S.orders on id = n", "select id, id from S.orders where id < 4", 0)]

rc = 0
for kind in '0p':
    drop = 'drop view if exists S.open_orders; drop table if exists S.parts, S.lines, S.orders, S.products, S.customers, S.shippers; drop schema if exists S;'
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
        if got != 1 - same or ran < 150 or some < 5 or (not same and not show):
            bad += 1
            print('DIFF %s, want %d\n%s\n%s\n%s' % (head, 1 - same, a, b, show[:900]))
        elif '-v' in sys.argv: print(head, a[:60], '\n' + show if not same else '')
    print('%s: %d rewrites, %d wrong as told; the fewest databases with rows: %d of 300; %d answers differ' % ('mssql' if kind == '0' else 'pg', len(pairs), sum(not s for *_, s in pairs), less, bad))
    subprocess.run([drv, 'run', '-t'] + (['-p'] if kind == 'p' else []), input=(('use tempdb; ' if kind == '0' else '') + drop).replace('S.', S + '.').replace('exists S;', 'exists %s;' % S).encode(), capture_output=True)
    rc |= bool(bad)
sys.exit(rc)
