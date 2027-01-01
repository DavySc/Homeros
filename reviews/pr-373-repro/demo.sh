#!/bin/bash
# demo.sh TREE SNIP KEYS [FILE] : the last screen of text after the keys
F='create table orders (id int, line int, status int)
create table w (a int, b int)
go
 |'
RVFILE="${4:-$F}" RVSNIP=$2 RVKEYS="$3" RVPRE="$5" $(dirname $0)/run.sh $1 p4.c keys 2>&1 | grep -v "^   [0-2]|\|^####" | awk '/^== /{b=""} {b=b"\n"$0} END{print b}'
