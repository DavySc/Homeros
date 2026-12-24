# t.sh NAME: build tests/test_NAME.c as make test does and run it
cd /home/claude/x203
make -s -j4 san-objs 2>&1 | grep -E "error" 
make -n test TESTS=$1 2>/dev/null | grep -m1 "^for t in $1;" > /tmp/t-$1.sh
bash /tmp/t-$1.sh
echo "exit=$?"
