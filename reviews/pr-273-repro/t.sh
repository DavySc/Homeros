t () 
{ 
    echo "######## $1";
    shift;
    rm -rf $RVHOME;
    mkdir -p $RVHOME/homeros;
    printf 'ms mssql 127.0.0.1 sa master trust pass=%s\n# group Production\npg pg 127.0.0.1 postgres postgres trust color=red pass=%s\n' $SQL_SA_PASSWORD $SQL_PG_PASSWORD > $RVHOME/homeros/sql;
    chmod 600 $RVHOME/homeros/sql;
    printf 'select 1\n' > $RVHOME/q.sql;
    printf 'hello\nworld\n' > $RVHOME/a.txt;
    "$@" 2>&1 | grep -v "^~ *│\?~\?$"
}
