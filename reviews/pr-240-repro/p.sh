#!/bin/bash
# p.sh ms|pg 'text' line col 'keys' [ms]: the probe beside the second pair of servers (containers mssql2, pg2)
. /home/claude/env.sh
docker run --rm --network container:mssql2 --privileged -e SQL_SA_PASSWORD -e SQL_PG_PASSWORD -e SETUP -v /:/host postgres:17 chroot /host ${TREE:-/home/claude/Homeros}/build/san/probe240 "$@" 2>&1
