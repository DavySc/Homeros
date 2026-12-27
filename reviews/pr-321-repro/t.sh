#!/bin/bash
# t.sh TREE NAME: build and run one unit test as make test does
cd "$1" && export PATH=/usr/bin:/bin:$PWD/tools-env/bin:$PATH && . /tmp/pw.env
L=$(make -n test TESTS=$2 | grep "^for t in $2")
bash -c "$L"
