#!/bin/bash
cd /tmp/rv/bench
./bench.sh "failed /zzzz 100 MB" t100.txt '' '/zzzz\r' 7
./bench.sh "failed :%s/zzzz/x/ 11 MB" t11.txt '' ':%%s/zzzz/x/\r' 7
./bench.sh "/e\\d\\d\\d fails 11 MB (e on every line)" t11.txt '' '/e\\d\\d\\d\r' 7
./bench.sh "/the \\w* xyz fails 11 MB" t11.txt '' '/the \\w* xyz\r' 7
./bench.sh "/\\d\\d\\d\\d fails 11 MB (starts with a class)" t11.txt '' '/\\d\\d\\d\\d\r' 7
./bench.sh ":%s/fox/cat/g 11 MB" t11.txt '' ':%%s/fox/cat/g\r' 7
./bench.sh "/zzzz\\c fails 100 MB (case ignored)" t100.txt '' '/zzzz\\c\r' 7
echo finished
