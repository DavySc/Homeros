#!/bin/bash
# F1 (SQL Server): after USE hk258db, gd on dbo.hkp258 opens hk258db's text, and F5 in that buffer applies the edit to master.dbo.hkp258
cd "$(dirname "$0")"; export ASAN_OPTIONS=detect_leaks=0
SETUP="$(cat ms-setup.sql)" RES=1 ./c.sh ms 'use hk258db
go
exec dbo.hkp258
' 2 10 '<F5><wait><gd><show>:%s/the one/EDITED/<CR><F5><wait><q>ggdGiuse hk258db<CR>go<CR>select iif(object_definition(object_id(N'"'"'dbo.hkp258'"'"')) like '"'"'%EDITED%'"'"', '"'"'edited'"'"', '"'"'not'"'"') as in_hk258db<CR>go<CR>use master<CR>go<CR>select iif(object_definition(object_id(N'"'"'dbo.hkp258'"'"')) like '"'"'%EDITED%'"'"', '"'"'edited'"'"', '"'"'not'"'"') as in_master<Esc><F5><wait><sleep>' | grep -E "^(msg: sql|create)|│" | cut -c1-160
