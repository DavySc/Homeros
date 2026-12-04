#!/bin/bash
# usage: run.sh <tree> relay|fake <trust>: one client run through mitm.py on port 5434 (the real server, with TLS, on 5432)
rm -f m.out; python3 -u $(dirname $0)/mitm.py $2 5434 5432 > m.out 2>&1 & pid=$!
until grep -qs listening m.out; do :; done
echo "== $1 $2 trust=$3: client: $(timeout 20 $1/build/p201 5434 $3 "select 'salary', 4200" 2>&1 | tr '\n\001\002\003\004\005\006\t' ' ......|' | head -c 160)"
( sleep 5; kill $pid 2>/dev/null ) & wait $pid 2>/dev/null; grep -av listening m.out | tr -d "\000-\010" | sed 's/^/   path: /'
