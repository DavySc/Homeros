#!/bin/bash
# pair.sh NAME...: a new SQL Server 2022 and postgres:17 (SSL, as CI starts them) sharing container NAME's network; pgNAME is the second
. /home/claude/env.sh
for n in "$@"; do
  docker rm -f $n pg$n >/dev/null 2>&1
  docker run -d --name $n -e ACCEPT_EULA=Y -e MSSQL_SA_PASSWORD="$SQL_SA_PASSWORD" mcr.microsoft.com/mssql/server:2022-latest >/dev/null &&
  docker run -d --name pg$n --network container:$n -e POSTGRES_PASSWORD="$SQL_PG_PASSWORD" postgres:17 -c ssl=on -c ssl_cert_file=/etc/ssl/certs/ssl-cert-snakeoil.pem -c ssl_key_file=/etc/ssl/private/ssl-cert-snakeoil.key >/dev/null && echo "started $n pg$n"
done
