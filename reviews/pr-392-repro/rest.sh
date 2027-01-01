export PATH=/usr/bin:/bin:/home/claude/Homeros/tools-env/bin:$PATH
cd /tmp/rv/lane
for t in sql sql_db2 sql_editor sql_explore sql_flow sql_names sql_open sql_plan sql_run sql_vars sql_wake sqlfmt sqlfmt_dialect sqlfmt_lsp str syntax syntax_lean syntax_md syntax_org syntax_pairs syntax_zig text text_rope theme tools_cmake tools_dash tools_make tools_match tools_oil tools_oilbuf tools_pick tools_term tools_win tsql tty_input tty_render tty_win undo undo_file undo_span undo_win uni uni_nvim win win_font win_remote wl; do
  cmd=$(make -n test TESTS=$t 2>/dev/null | grep "^for t in $t;")
  if timeout 1200 bash -c "$cmd" > /tmp/rv/rest.$t.log 2>&1; then echo "ok $t" >> /tmp/rv/rest.out; else echo "FAIL $t :: $(tail -1 /tmp/rv/rest.$t.log | cut -c1-160)" >> /tmp/rv/rest.out; fi
done
fl=$(ls tests/flow_*.txt | grep -v "flow_cs\|flow_sql" | tr '\n' ' ')
if make -s flows FLOWS="$fl" > /tmp/rv/rest.flows.log 2>&1; then echo "ok flows ($fl)" >> /tmp/rv/rest.out; else echo "FAIL flows :: $(tail -3 /tmp/rv/rest.flows.log | tr '\n' ' ' | cut -c1-300)" >> /tmp/rv/rest.out; fi
echo END >> /tmp/rv/rest.out
