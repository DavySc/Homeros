#!/bin/bash
# ms.sh 'batch' : run one batch on the test SQL Server (database rv)
docker exec -i mssql /opt/mssql-tools18/bin/sqlcmd -C -S localhost -U sa -P Homeros_Test1 -d "${DB:-rv}" -W -s'|' -Q "$1" 2>&1
