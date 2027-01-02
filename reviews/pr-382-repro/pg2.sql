create type rv.mood as enum ('sad', 'ok', 'happy');
create domain rv.pos as int check (value > 0);
create table rv.t2 (id int primary key, big numeric(600, 500), tiny numeric(3, 5), b8 bit(8), bv bit varying(4), md rv.mood not null, ps rv.pos not null, ar int[] not null, iv interval not null, ip inet, rg int4range not null, tm time not null unique, ts timestamp unique, nd date, nm varchar(3));
insert into rv.t2 values (1, 1, 0.001, B'00000001', B'1', 'ok', 1, '{1}', '1 hour', '10.0.0.1', '[1,2)', '08:00', '2026-01-01', null, 'abc');
