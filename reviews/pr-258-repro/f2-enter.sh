#!/bin/bash
# F2: Enter on an F5 error still in the results, before and after a gd: after, it says "a place in K's query" and stays
cd "$(dirname "$0")"; export ASAN_OPTIONS=detect_leaks=0
SETUP="$(cat ms-setup.sql)" ./c.sh ms 'select nope258
exec dbo.hkp258
' 1 10 '<F5><wait><at:Invalid column><show><go:1,10><gd><q><at:Invalid column><show>' | grep -E "^(msg|buffer|enter)"
SETUP="$(cat pg-setup.sql)" ./c.sh pg 'select nope258;
select hkf258(1)
' 1 9 '<F5><wait><at:does not exist><show><go:1,9><gd><q><at:does not exist><show>' | grep -E "^(msg|buffer|enter)"
