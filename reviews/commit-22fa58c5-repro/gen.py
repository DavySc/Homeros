# makes tests/test_sql_rv.c: test_sql_explore.c's helpers, then probe.inc as main's body
import sys
src = open(sys.argv[1]).read()
head = src[:src.index("int main(void)")]
open(sys.argv[3], "w").write("#pragma GCC diagnostic ignored \"-Wunused-function\"\n" + head + open(sys.argv[2]).read())
