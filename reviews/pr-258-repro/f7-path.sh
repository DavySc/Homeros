#!/bin/bash
# F7 (third pass, PostgreSQL): the search path line gd's buffer starts with, at its edges.
# f7-path.sh [CASE...]: atomic, fnset, empty, empty2, odd, moved, leak.  Each prints gd's buffer and what F5 there, unedited, answers.
cd "$(dirname "$0")"; export ASAN_OPTIONS=detect_leaks=0
BASE="$(cat pg-setup.sql);
drop table if exists public.hkt; create table public.hkt as select 'public''s rows' as wh;
create table \"S 258\".hkt as select 'S 258''s rows' as wh;
create view \"S 258\".hkbody as select wh from \"S 258\".hkt;
create function \"S 258\".hkfa() returns text language sql begin atomic select wh from \"S 258\".hkt; end;
create function \"S 258\".hkfs() returns text language sql set search_path = \"S 258\" as 'select wh from hkt';
drop schema if exists \"a,b\" cascade; drop schema if exists \"We\"\"i'rd\" cascade; drop schema if exists \"b\\s\" cascade;
create schema \"a,b\"; create schema \"We\"\"i'rd\"; create schema \"b\\s\";
create table \"a,b\".hko as select 'a,b''s rows' as wh; create table public.hko as select 'public''s hko' as wh;
create view \"b\\s\".hkodd as select wh from \"a,b\".hko;"
F='^(msg: sql|SET|CREATE| *FROM| *SELECT|BEGIN| LANGUAGE| RETURNS|END)|│|ERROR|search_path'
run() { SETUP="$BASE" RES=1 ./c.sh pg "$@" | grep -aE "$F" | cut -c1-170; }
for c in ${@:-atomic fnset empty empty2 odd moved leak}; do echo "=== $c"; case $c in
atomic) # a BEGIN ATOMIC body: pg_get_functiondef writes hkt with no schema under this path
  run 'set search_path = "S 258";
select hkfa()
' 1 8 '<F5><wait><gd><show><F5><wait><show><q>ggdGiselect "S 258".hkfa()<Esc><F5><wait><sleep>';;
fnset) # a function with its own SET search_path clause (proconfig), gd under the default path
  run 'select "S 258".hkfs()
' 0 16 '<F5><wait><gd><show><F5><wait><show><q>ggdGiselect "S 258".hkfs()<Esc><F5><wait><sleep>';;
empty) # SET search_path = '"'"''"'"' : the setting reads ""
  run "set search_path = '';
select * from \"S 258\".hkbody
" 1 24 '<F5><wait><gd><show><F5><wait><show><q>ggdGiselect * from "S 258".hkbody<Esc><F5><wait><sleep>';;
empty2) # set_config('"'"'search_path'"'"', '"'"''"'"', false): the setting reads as no text at all
  run "select set_config('search_path', '', false);
select * from \"S 258\".hkbody
" 1 24 '<F5><wait><gd><show><F5><wait><show><q>ggdGiselect * from "S 258".hkbody<Esc><F5><wait><sleep>';;
odd) # names with a comma, a quote, an apostrophe, a backslash in the path
  run 'set search_path = "a,b", "We""i'"'"'rd", "b\s", "$user";
select * from hkodd
' 1 16 '<F5><wait><gd><show><F5><wait><show><q>ggdGiselect * from "b\s".hkodd<Esc><F5><wait><sleep>';;
moved) # the query moves its path after gd; F5 in gd'"'"'s buffer (gd again opens the buffer there) sets its own session only
  run 'set search_path = "S 258";
select * from hkbody
' 1 16 '<F5><wait><gd><q>ggdGiset search_path = public;<CR>select * from "S 258".hkbody<Esc><F5><wait><go:1,24><gd><show><F5><wait><show><q>ggdGishow search_path;<CR>select * from "S 258".hkbody<Esc><F5><wait><sleep>';;
leak) # F5 in gd's buffer sets its own session only: the query's path, changed since, is as the query left it (the second gd opens the buffer already there)
  run 'set search_path = "S 258";
select * from hkbody
' 1 16 '<F5><wait><gd><q>ggdGiset search_path = "S 258", public;<CR>select * from hkbody<Esc><F5><wait><go:1,16><gd><show><F5><wait><show><q>ggdGishow search_path;<CR>select * from "S 258".hkbody<Esc><F5><wait><sleep>';;
esac; done
