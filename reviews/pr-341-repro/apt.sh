#!/bin/bash
# Review of PR 341: what apt-get does with a kept file in Dir::Cache::archives.
# Run as root on Ubuntu 24.04 after apt-get update.  One package, hello.
A=/tmp/r341/apt; G=/tmp/r341/good
inst() { apt-get install -o Dir::Cache::archives=$A -y --reinstall hello 2>&1 | grep -E "Need to get|^Get:|dpkg|rror|Setting up|E:" ; echo "exit ${PIPESTATUS[0]}"; }
fresh() { rm -rf $A; mkdir -p $A/partial; }
apt-get remove -y hello >/dev/null 2>&1
echo "== 0 nothing kept"; fresh; inst; mkdir -p $G; cp $A/hello_*.deb $G/; f=$(basename $G/hello_*.deb); s=$(stat -c %s $G/$f); echo "$f $s bytes"
echo "== 1 the right file"; fresh; cp $G/$f $A/; inst
echo "== 2 cut short"; fresh; head -c 1000 $G/$f > $A/$f; inst; cmp $A/$f $G/$f && echo "kept file is the right one again"
echo "== 3 another version's name"; fresh; cp $G/$f $A/hello_2.10-2_amd64.deb; inst; ls $A
echo "== 4 same size, 64 bytes at 20000 zeroed"; fresh; cp $G/$f $A/; dd if=/dev/zero of=$A/$f bs=1 seek=20000 count=64 conv=notrunc 2>/dev/null; inst; cmp -s $A/$f $G/$f || echo "kept file still damaged"
apt-get install -f -y >/dev/null 2>&1
echo "== 5 same size, another program inside (a valid package)"; fresh
rm -rf x; dpkg-deb -R $G/$f x; printf '#!/bin/sh\necho not the hello Ubuntu ships\n' > x/usr/bin/hello; (cd x && find usr -type f -exec md5sum {} + > DEBIAN/md5sums)
dpkg-deb -Zxz -z9 --root-owner-group -b x $A/$f >/dev/null; n=$(stat -c %s $A/$f); pad=$((s - n - 60)); echo "rebuilt $n bytes, pad $pad"
head -c $pad /dev/zero > _pad; ar q $A/$f _pad 2>/dev/null; echo "now $(stat -c %s $A/$f) bytes"
inst; hello; apt-get remove -y hello >/dev/null 2>&1
