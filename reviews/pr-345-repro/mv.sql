set pages 100 lines 200 feedback off
begin execute immediate 'drop user rv345 cascade'; exception when others then null; end;
/
begin execute immediate 'drop user rv345b cascade'; exception when others then null; end;
/
create user rv345 identified by "Homeros_Test1" quota unlimited on users;
grant create session, create table, create materialized view to rv345;
create user rv345b identified by "Homeros_Test1" quota unlimited on users;
grant create session to rv345b;
create table rv345.t1 (a number);
create materialized view rv345.m1 as select a from rv345.t1;
create table rv345.pb (a number);
create materialized view rv345.pb on prebuilt table as select a from rv345.t1;
create table rv345b.m1 (a number);
grant select on rv345.m1 to rv345b;
grant select on rv345.pb to rv345b;
grant select on rv345.t1 to rv345b;
col object_name format a12
col owner format a10
col object_type format a20
prompt == as system: all_objects
select owner, object_name, object_type, generated from all_objects where owner like 'RV345%' order by 1,2,3;
prompt == as system: all_mviews
select owner, mview_name from all_mviews where owner like 'RV345%';
connect rv345b/Homeros_Test1@FREEPDB1
prompt == as rv345b: all_objects
select owner, object_name, object_type, generated from all_objects where owner like 'RV345%' order by 1,2,3;
prompt == as rv345b: all_mviews
select owner, mview_name from all_mviews where owner like 'RV345%';
prompt == as rv345b: new filter
select owner, object_name, object_type from all_objects where owner = 'RV345' AND generated = 'N' AND object_name NOT LIKE 'BIN$%' AND (object_type <> 'TABLE' OR (owner, object_name) NOT IN (SELECT owner, mview_name FROM all_mviews)) order by 2,3;
