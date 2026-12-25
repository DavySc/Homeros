begin for r in (select object_name n, object_type t from user_objects where object_name in ('RVT', 'RVSEQ', 'RVLAST', 'rv Mixed') and object_type in ('TABLE', 'SEQUENCE')) loop execute immediate 'drop ' || r.t || ' "' || r.n || '"'; end loop; end;
/
create table rvt (id number(9) not null, name varchar2(7), "Mixed" number, "ORDER" number);
create table "rv Mixed" ("x y" number, plain number);
create or replace view rvv as select id, name from rvt;
create or replace function rvfval(x in number) return number is begin return 1; end;
/
create or replace package rvpk is procedure one; function fun(q date) return varchar2; end;
/
create sequence rvseq;
create or replace synonym rvsyn for rvt;
create table rvlast (i number);
