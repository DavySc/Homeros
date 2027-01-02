drop schema if exists rv cascade; create schema rv;
create table rv.cal (d date primary key, wk int not null);
insert into rv.cal values ('2025-06-01', 1), ('2025-06-02', 1);
create table rv.m (id int primary key, a int not null, b int not null, payload jsonb not null, raw bytea not null, big numeric(600, 500), u int, nm varchar(3), constraint mu unique nulls not distinct (u));
insert into rv.m values (1, 10, 2, '{}', 'x', 1, 1, 'abc'), (2, 20, 5, '{}', 'y', 2, 2, 'def');
create table rv.par (k int unique, v int);
create table rv.chi (id int primary key, k int not null references rv.par (k));
insert into rv.par values (1, 1); insert into rv.chi values (1, 1);
