#!/bin/bash
# F4: tests/test_sql_editor.c on a SQL Server that has no database hcs yet (CI's: a new container each run): failed at its line 533 on 80a4ef49, passes on 51715dc6
# f4-fresh.sh TREE: TREE's build/san/test_sql_editor beside a NEW pair of servers (containers mssqlf, pgf, removed after)
. /home/claude/env.sh
docker rm -f mssqlf pgf >/dev/null 2>&1
docker run -d --name mssqlf -e ACCEPT_EULA=Y -e MSSQL_SA_PASSWORD="$SQL_SA_PASSWORD" mcr.microsoft.com/mssql/server:2022-latest >/dev/null
docker run -d --name pgf --network container:mssqlf -e POSTGRES_PASSWORD="$SQL_PG_PASSWORD" postgres:17 -c ssl=on -c ssl_cert_file=/etc/ssl/certs/ssl-cert-snakeoil.pem -c ssl_key_file=/etc/ssl/private/ssl-cert-snakeoil.key >/dev/null
sleep 40
docker run --rm --network container:mssqlf --privileged -e SQL_SA_PASSWORD -e SQL_PG_PASSWORD -v /:/host postgres:17 chroot /host bash -c "cd ${1:-/home/claude/rv/wt2} && ./build/san/test_sql_editor" 2>&1 | tail -n 6 | cut -c1-200; echo "exit ${PIPESTATUS[0]}"
docker rm -f mssqlf pgf >/dev/null 2>&1
