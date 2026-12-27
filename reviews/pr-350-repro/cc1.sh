#!/bin/sh
# cc1.sh "compile command" source: one object into build/rvo
o=build/rvo/$(echo "$2" | tr / _).o
$1 -o "$o" "$2"
