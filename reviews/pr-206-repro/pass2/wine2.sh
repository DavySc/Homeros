export PATH=/home/claude/Homeros/tools-env/bin:$PATH
cd /home/claude/wt
make -s win WIN=tools > /home/claude/rv/win-tools.log 2>&1; echo "win WIN=tools exit=$?"
cp /home/claude/rv/out/pr-206-repro/rv_win64.c tests/rv_win64.c
sed -e 's#tests/test_tools_win.c#tests/rv_win64.c#' -e 's#build/win/test_tools_win.exe#build/win/rv_win64.exe#' -e 's#FAIL test_tools_win#FAIL rv_win64#' src/tools/check.sh > src/tools/rv_check.sh
timeout 900 bash src/tools/rv_check.sh 2>&1 | tail -4
rm -f tests/rv_win64.c src/tools/rv_check.sh
ROOT=/home/claude/wt ONLY='win*' LIST=/home/claude/rv/pr-plants2.txt bash /home/claude/rv/repro2/prplants2.sh
echo done-wine2
