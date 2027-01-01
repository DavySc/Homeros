set pages 100 lines 200 feedback off
col object_name format a12
col object_type format a20
prompt == system
select object_name, object_type from all_objects where owner = 'RV345' AND generated = 'N' AND object_name NOT LIKE 'BIN$%' AND (object_type <> 'TABLE' OR (owner, object_name) NOT IN (SELECT owner, object_name FROM all_objects WHERE object_type = 'MATERIALIZED VIEW')) order by 1,2;
connect rv345b/Homeros_Test1@FREEPDB1
prompt == rv345b
select object_name, object_type from all_objects where owner = 'RV345' AND generated = 'N' AND object_name NOT LIKE 'BIN$%' AND (object_type <> 'TABLE' OR (owner, object_name) NOT IN (SELECT owner, object_name FROM all_objects WHERE object_type = 'MATERIALIZED VIEW')) order by 1,2;
