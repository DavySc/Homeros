#!/bin/bash
# F5: gd, or K, as the first thing in a PostgreSQL buffer (no F5 before: the folder's connection not looked up yet) sends SQL Server's query
cd "$(dirname "$0")"; export ASAN_OPTIONS=detect_leaks=0
echo "gd first:"; ./c.sh pg 'select hkf258(1)
' 0 9 '<gd><show><gd><show>' | grep -E "^(msg|buffer)"
echo "K first:"; RES=1 ./c.sh pg 'select * from hkt258
' 0 16 'K<sleep><sleep><show>' | grep -E "^msg|ERROR|Column_name" | cut -c1-160
