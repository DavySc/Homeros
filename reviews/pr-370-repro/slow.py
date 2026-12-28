# slow.py TREE: tests/test_rvsql.c from tests/test_snip_sql.c (PostgreSQL as that test needs it):
# a snippet that is one blank, Backspace before the server's names are there, then wait
import sys
t=sys.argv[1]
s=open(t+'/tests/test_snip_sql.c').read()
s=s.replace(r'select * from ${1:tab}\n```\n"', r'select * from ${1:tab}\n```\n```sql\n-- solo : s\n${1:tab}\n```\n"',1)
old='''!snip_insert(&e, "one") && e.ks.visual && !e.pum);'''
i=s.index(old)+len(old)
j=s.index("feed(KEY_ESC), feed('u');", i)
new='''
	feed(KEY_ESC), feed('u');
	CHECK(!snip_insert(&e, "solo") && e.ks.visual && !e.pum);
	feed(KEY_BS);
	printf("after Backspace: mode %d visual %d popup %d\\n", e.mode, e.ks.visual, e.pum ? e.npum : -1);
	for (int i = 0; i < 3000 && !e.pum; i++) loop_once(10);
	printf("after waiting: mode %d popup %d first %s (%s)\\n", e.mode, e.pum ? e.npum : -1, e.pum ? e.pum[0].word : "-", e.pum ? e.pum[0].kind : "-");
	{ size_t n; const unsigned char *l = core_line(&e, e.win->line, &n); printf("line |%.*s|\\n", (int)n, l); }
	return 0;
	'''
s=s[:i].replace(old,'!snip_insert(&e, "one") && e.ks.visual);')+new+s[j:]
open(t+'/tests/test_rvsql.c','w').write(s)
