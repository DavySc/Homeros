#!/bin/bash
# f4-win.sh EXE: the Windows build of tests/test_sql_editor.c (src/sql/check.sh makes build/win/test_sql_editor.exe) under Wine beside a NEW
# pair of servers (containers mssqlf, pgf, removed after): no database hcs there, and Windows's 31 watches (first pass, finding 3)
. /home/claude/env2.sh
docker rm -f mssqlf pgf >/dev/null 2>&1
docker run -d --name mssqlf -e ACCEPT_EULA=Y -e MSSQL_SA_PASSWORD="$SQL_SA_PASSWORD" mcr.microsoft.com/mssql/server:2022-latest >/dev/null
docker run -d --name pgf --network container:mssqlf -e POSTGRES_PASSWORD="$SQL_PG_PASSWORD" postgres:17 -c ssl=on -c ssl_cert_file=/etc/ssl/certs/ssl-cert-snakeoil.pem -c ssl_key_file=/etc/ssl/private/ssl-cert-snakeoil.key >/dev/null
sleep 40
D=$(mktemp -d /tmp/f4win.XXXXXX); cp "$1" $D/t.exe; mkdir -m 700 $D/run
docker run --rm --network container:mssqlf --privileged -e SQL_SA_PASSWORD -e SQL_PG_PASSWORD -e PATH -v /:/host postgres:17 chroot /host bash -c "cd $D && WINEDEBUG=-all WINEDLLOVERRIDES='mscoree,mshtml=' WINEPREFIX=$D/prefix XDG_RUNTIME_DIR=$D/run timeout 600 wine ./t.exe" 2>&1 | tail -n 4 | cut -c1-200; echo "exit ${PIPESTATUS[0]}"
docker rm -f mssqlf pgf >/dev/null 2>&1; rm -rf "$D"
