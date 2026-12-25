#!/bin/bash
cd /tmp/rv/bench
./bench.sh "p of 40,000 lines" l40k.txt 'yG' 'p'
./bench.sh "gUG 11 MB" t11.txt '' 'gUG'
./bench.sh "VGrx 11 MB" t11.txt '' 'VGrx'
./bench.sh "failed /zzzz 100 MB" t100.txt '' '/zzzz\r'
./bench.sh "failed :%s/zzzz/x/ 11 MB" t11.txt '' ':%%s/zzzz/x/\r'
./bench.sh "9.8 MB line: draw at end" long.txt '' '$'
./bench.sh "9.8 MB line: 10 x ax<Esc> at end" long.txt '$' 'ax\xffax\xffax\xffax\xffax\xffax\xffax\xffax\xffax\xffax\xff'
./bench.sh "/\\d\\d\\d\\d fails 11 MB (starts with a class)" t11.txt '' '/\\d\\d\\d\\d\r'
./bench.sh "/the \\w* xyz fails 11 MB" t11.txt '' '/the \\w* xyz\r'
./bench.sh "/e\\d\\d\\d fails 11 MB (e on every line)" t11.txt '' '/e\\d\\d\\d\r'
./bench.sh "/fox found next line 11 MB" t11.txt '' '/fox\r'
./bench.sh "/ORDER\\c 100 x n 11 MB" t11.txt '/ORDER\\c\r' 'nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn'
./bench.sh ":%s/fox/cat/g 11 MB" t11.txt '' ':%%s/fox/cat/g\r' 3
./bench.sh "gUU on 9.8 MB line" long.txt '' 'gUU' 3
./bench.sh "P of a 9.8 MB line" long.txt 'yy' 'P' 3
echo finished
