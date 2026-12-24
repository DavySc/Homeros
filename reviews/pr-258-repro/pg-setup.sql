drop schema if exists "S 258" cascade;
create schema "S 258";
drop function if exists hkf258(int), hkover(int), hkover(text), "T ""q"();
drop procedure if exists hkproc258(int);
drop view if exists hkv258; drop materialized view if exists hkmv258; drop table if exists hkt258;
create function hkf258(x int) returns int language sql as 'select x + 1';
create function hkover(x int) returns int language sql as 'select x';
create function hkover(x text) returns text language sql as 'select x';
create function "T ""q"() returns int language sql as 'select 7';
create procedure hkproc258(x int) language plpgsql as $$ begin raise notice 'hi %', x; end $$;
create view hkv258 as select 1 as one, 'a''b' as q;
create materialized view hkmv258 as select 1 as one;
create table hkt258(a int);
create view "S 258"."V x" as select 2 as two;
create view "S 258".hkonly as select 'in S 258' as wh;
create function "S 258".sf() returns int language sql as 'select 9'
