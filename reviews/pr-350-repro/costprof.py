#!/usr/bin/env python3
"""costprof.py PROGRAM STEP: tools/cost.py's run, and callgrind_annotate's top
functions (inclusive) for one step."""
import glob, re, subprocess, sys, tempfile
C = ''.join(f"/* number {i} */\nstatic int value_{i}(int a, const char *s)\n{{\n\tif (a > {i} && s[a] == 'x') return a * {i};   // {i}\n"
            f'\treturn printf("%d %s\\n", a, s);\n}}\n\n' for i in range(500))
SQL = ''.join(f"-- value_{i}\nselect a.id, a.name, sum(b.total) as total_{i}\nfrom dbo.accounts as a\n    join dbo.orders as b on b.account_id = a.id\n"
              f"where a.id > {i} and a.name like N'x%'\ngroup by a.id, a.name;\n\n" for i in range(500))
with tempfile.TemporaryDirectory() as d:
    for ext, text in ('c', C), ('sql', SQL), ('txt', C * 100): open(f'{d}/a.{ext}', 'w').write(text)
    p = subprocess.run(['/usr/bin/valgrind', '-q', '--tool=callgrind', f'--callgrind-out-file={d}/out', sys.argv[1], d],
                       env={'XDG_STATE_HOME': d, 'HOME': d, 'PATH': '/nonexistent'}, stderr=subprocess.PIPE, text=True, timeout=900)
    print(p.returncode, p.stderr[-300:], file=sys.stderr)
    for f in glob.glob(d + "/out.*"):
        s = open(f).read()
        print(re.findall(r"^desc: Trigger.*$", s, re.M), file=sys.stderr)
        m = re.search(r'^desc: Trigger: Client Request: (.*)$', s, re.M)
        if m and m[1] == sys.argv[2]:
            o = subprocess.run(['callgrind_annotate', '--inclusive=yes', f], capture_output=True, text=True).stdout
            i = o.index('file:function')
            print('\n'.join(l[:110] for l in o[i:].split('\n')[2:int(sys.argv[3]) if len(sys.argv) > 3 else 28]))
