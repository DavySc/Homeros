#!/bin/bash
# Review of PR 341 (d35e096b): what apt-get autoclean drops from the kept directory.
A=/tmp/r341/apt2; rm -rf $A; mkdir -p $A/partial
p=${1:-libssl-dev}
apt-cache madison $p
for v in $(apt-cache madison $p | awk '{print $3}' | sort -u); do (cd $A && apt-get download $p=$v >/dev/null 2>&1); done
f=$(ls $A/*.deb | head -1); cp $f $A/${p}_0.0.1-gone_amd64.deb     # a version no index names any more
cp /tmp/r341/good/hello_*.deb $A/                                   # a current package that is not installed
echo junk > $A/notes.txt
echo "-- before"; ls $A
apt-get autoclean -o Dir::Cache::archives=$A; echo "exit $?"
echo "-- after"; ls $A
