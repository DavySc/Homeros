# Third pass, on 18abe27a

- `plants-core_drag.result.txt`: the 90 plants on test_core_drag (`../rp.sh`).
- `plants-sql_editor.result.txt`: the 442 on test_sql_editor, with the first CHECK that failed (`rp3.sh`, PR 361's runner: three trees, two of them in the network of a second and third set of servers). A run without a plant passed in each tree afterwards; the catches are at 245 different lines of the test.
- The F5 flow is `../second-pass/flows/sql-f5.txt`; it now runs to its last line.
