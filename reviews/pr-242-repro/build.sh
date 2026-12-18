#!/bin/sh
# links probe.c against the sanitizer objects make test built: build.sh TREE
set -e
T=${1:-.}; D=$(cd "$(dirname "$0")" && pwd); cd "$T"
make -s -n test TESTS=snip_abbrev | grep -m1 'for t in snip_abbrev' | sed "s#^for t in snip_abbrev; do ##; s#-o build/san/test_\$t tests/test_\$t.c#-Itests -o build/san/rv_probe $D/probe.c#; s# || exit 1;.*##" | sh
