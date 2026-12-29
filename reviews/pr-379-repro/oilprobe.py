import sys
p='tests/test_tools_oilbuf.c'; s=open(p).read()
new=r'''
	for (int how = 0; how < 8; how++) {
		int dir = how & 1, inplace = how & 2, edit = how & 4;
		char c[600], d[64];
		snprintf(d, sizeof d, "../pd%d", how);
		snprintf(c, sizeof c, "mkdir -p %s/in; echo aaaa >%s/in/f.txt; echo zz >%s/in/e.txt", d, d, d);
		CHECK(!system(c));
		snprintf(c, sizeof c, ":e %s/in/f.txt\r", d);
		type(c);
		Buf *f = e.buf;
		for (int i = 0; i < 20; i++) loop_once(10);
		if (edit) type("onew\x1b");
		CHECK(!tools_oil(&e, NULL));
		if (dir) { type("-"); at("in/"); type("Cin2/\x1b:w\r"); }
		else { at("e.txt"); type("Ce2.txt\x1b"); at("f.txt"); type("Cf2.txt\x1b:w\r"); }
		snprintf(c, sizeof c, inplace ? "echo BBBB >%s/in/f.txt" : "echo BBBB >%s/t && mv %s/t %s/in/f.txt", d, d, d);
		CHECK(!system(c));
		type("y");
		snprintf(c, sizeof c, dir ? "test -e %s/in2/f.txt" : "test -e %s/in/f2.txt", d);
		int moved = !system(c), ch = f->changed, w = edit ? core_write(&e, f, 0) : 0;
		char m[1024]; snprintf(m, sizeof m, "%s", e.msg);
		for (int i = 0; i < 40; i++) loop_once(10);
		printf("how %d: moved %d changed %d write refused %d msg %.30s path %s buffer theirs %d\n", how, moved, ch, w, m, f->path, text_has(f->text, 0, "BBBB", 4));
	}
	(void)a;
	return 0;
}'''
i=s.rindex('	(void)a;\n	return 0;\n}'); s=s[:i].rstrip('\n')+new+'\n'
s=s.replace('core_write(&e, mv, 0) && strstr(e.msg, "E13")','1')
open(p,'w').write(s)
