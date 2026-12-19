#!/bin/bash
# F6 (second pass, PostgreSQL): with search_path on "S 258", gd on its view hkbody (select from hkt, a table of "S 258"; public has an hkt too).
# pg_get_viewdef writes the body's names as the QUERY's session sees them (hkt, no schema); the new buffer's session has the server's
# search path, so F5 there, with no edit, makes "S 258".hkbody read public.hkt: the view's rows change and nothing says so.
cd "$(dirname "$0")"; export ASAN_OPTIONS=detect_leaks=0
SETUP="$(cat pg-setup.sql);
create table if not exists public.hkt as select 'public''s rows' as wh;
create table if not exists \"S 258\".hkt as select 'S 258''s rows' as wh;
create or replace view \"S 258\".hkbody as select wh from \"S 258\".hkt;" RES=1 ./c.sh pg 'set search_path = "S 258";
select * from hkbody
' 1 16 '<F5><wait><gd><show><F5><wait><show><q>ggdGiselect * from "S 258".hkbody<Esc><F5><wait><sleep>' | grep -E "^(msg: sql|CREATE| *FROM| *SELECT)|│|ERROR" | cut -c1-160
