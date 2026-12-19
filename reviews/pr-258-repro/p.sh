#!/bin/bash
# p.sh ms|pg|none 'text' line col 'keys': the probe beside the second pair of servers (containers mssql2, pg2; NET names another)
. /home/claude/env.sh
docker run --rm --network container:${NET:-mssql2} --privileged -e SQL_SA_PASSWORD -e SQL_PG_PASSWORD -e SETUP -e FILES -e ASAN_OPTIONS -v /:/host postgres:17 chroot /host ${TREE:-/home/claude/rv/wt2}/build/san/probe258 "$@" 2>&1
