-- after reviews/commit-22fa58c5-repro/setup.sql and capture.sql, as system
begin execute immediate 'drop user k2 cascade'; exception when others then null; end;
/
create user k2 no authentication quota unlimited on users;
create table k2.q (zz number);
create or replace synonym system.syn1 for rvx.t1;
create sequence rvx.sq1;
create or replace type rvx.ty1 as object (a number);
/
create or replace trigger rvx.tg1 before insert on rvx.t1 begin null; end;
/
exit
