#!/bin/bash
# run.sh TREE: builds show.c against TREE's sanitizer objects (make san-objs there first)
tree=${1:-.}; here=$(cd "$(dirname "$0")" && pwd)
cd "$tree" && cp "$here/show.c" tests/rv_show.c && line=$(make -n test TESTS=forge 2>&1 | grep -F 'tests/test_$t.c' | head -1 | sed 's/^.*do  *//; s/ || exit 1.*//') && \
eval "$(echo "$line" | sed 's#build/san/test_\$\$t#build/san/rv_show#; s#build/san/test_\$t#build/san/rv_show#; s#tests/test_\$\$t.c#tests/rv_show.c#; s#tests/test_\$t.c#tests/rv_show.c#')"; rc=$?; rm -f tests/rv_show.c; exit $rc
