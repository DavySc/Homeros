begin execute immediate 'drop user rvx cascade'; exception when others then null; end;
/
begin execute immediate 'drop package system.rvx'; exception when others then null; end;
/
create user rvx no authentication quota unlimited on users;
create table rvx.t1 (a number primary key, b varchar2(10));
create index rvx.t1 on rvx.t1(b);
create materialized view rvx.mv1 as select a from rvx.t1;
create package rvx.k2 is procedure q; end;
/
create package body rvx.k2 is procedure q is begin null; end; end;
/
create procedure rvx.p0 is begin null; end;
/
create function rvx.f0 return number is begin return 7; end;
/
create procedure rvx.pio(a in out number, "b c" in date default sysdate) is begin null; end;
/
create table rvx.onlyid (id number generated always as identity);
create table rvx."Mixed" ("x'y" number, z number invisible);
create trigger rvx.p0 before insert on rvx.t1 begin null; end;
/
select object_name, object_type from all_objects where owner='RVX' order by 1,2;
grant create table, create materialized view to rvx;
create materialized view rvx.mv1 as select a from rvx.t1;
select object_name, object_type, generated from all_objects where owner='RVX' and object_name='MV1';
create table rvx."LLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLL" (a number);
create table rvx."a.b" (a number);
create table rvx."a/b c" (a number);
create view rvx."v w" as select a from rvx.t1;
create function rvx.fout(a out number, b in out nocopy varchar2) return number is begin a := 1; return 1; end;
/
create function rvx.fbool(p boolean) return boolean is begin return p; end;
/
create function rvx.fpipe return sys.odcinumberlist pipelined is begin pipe row(1); return; end;
/
create procedure rvx.pinv is begin nosuch; end;
/
create user rvu identified by Pw1x_abc quota unlimited on users;
grant create session, create table, create procedure, create view to rvu;
create table rvu.own1 (a number, b date);
create procedure rvu.ownp(x number) is begin null; end;
/
grant select on rvx.t1 to rvu;
grant execute on rvx.p0 to rvu;
-- rvx.wide: 200 NUMBER columns named c000 to c199, each followed by 96 x (20 KB of names), one column a line (SQL*Plus takes 4999 characters a line)
