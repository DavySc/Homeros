create database rvdb;
\c rvdb
create table t (a int);
create view v as select 1 as a;
create materialized view mv as select 2 as a;
create view "My View" as select 3 as a;
create function f(int) returns int language sql as 'select $1';
create function f(text) returns int language sql as 'select 2';
create function "Odd Fn"(a int, b timestamp with time zone) returns int language sql as 'select 1';
create procedure p() language sql as 'select 1';
create table "select" (a int);
create table "T x" (id int generated always as identity, "a b" varchar(10), g int generated always as (id+1) stored, n numeric(10,2));
create procedure p2(a int, inout b text) language sql as 'select $2';
