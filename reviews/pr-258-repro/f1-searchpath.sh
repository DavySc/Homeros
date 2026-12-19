#!/bin/bash
# F1 (PostgreSQL): with search_path on "S 258", gd on its view hkonly opens CREATE OR REPLACE VIEW hkonly (no schema), and F5 in that buffer makes public.hkonly
cd "$(dirname "$0")"; export ASAN_OPTIONS=detect_leaks=0
SETUP="$(cat pg-setup.sql)" RES=1 ./c.sh pg 'set search_path = "S 258";
select * from hkonly
' 1 16 '<F5><wait><gd><show>:%s/in S 258/EDITED/<CR><F5><wait><q>ggdGiselect schemaname, definition from pg_views where viewname = '"'"'hkonly'"'"' order by 1<Esc><F5><wait><sleep>' | grep -E "^(msg: sql|CREATE)|│" | cut -c1-160
