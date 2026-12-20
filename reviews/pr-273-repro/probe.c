/* reviewer's probes for PR 273: probe NAME */
#include "head.inc"
#include <stdio.h>
static void spin(int ms) { for (int i = 0; i < ms / 10; i++) loop_once(10); }
static void show(const char *what) { fprintf(stderr, "---- %s (cursor: %s)\n%s", what, e.wins && xb && e.buf == xb ? cursor() : "?\n", tree()); }
int main(int argc, char **argv)
{
	const char *sa = getenv("SQL_SA_PASSWORD"), *pg = getenv("SQL_PG_PASSWORD"), *p = argc > 1 ? argv[1] : "";
	char dir[512], all[4096];
	snprintf(dir, sizeof dir, "/tmp/rv273XXXXXX");
	CHECK(mkdtemp(dir) && !chdir(dir) && !mkdir("homeros", 0700));
	setenv("XDG_CONFIG_HOME", dir, 1), setenv("XDG_STATE_HOME", dir, 1), setenv("HOME", dir, 1);
	int groups = strcmp(p, "nogroup");
	snprintf(all, sizeof all, "ms mssql 127.0.0.1 sa master trust pass=%s\n%spg pg 127.0.0.1 postgres postgres trust pass=%s\nnp mssql 127.0.0.1 sa master trust\nhole mssql 127.0.0.1:9999 sa master trust pass=x\nnx mssql no-such-host.invalid sa master trust pass=x\nfar mssql 10.255.255.1 sa master trust pass=x\n", sa, groups ? "# group G\n" : "", pg);
	put("homeros/sql", all);
	CHECK(!core_open(&e, "a.sql"));
	if (!strcmp(p, "slashsetup")) { run("pgs.sql", "pg", "drop database if exists \"a/b\"\n"); run("pgc.sql", "pg", "create database \"a/b\"\n"); return 0; }
	if (!strcmp(p, "f8time")) {
		FILE *f = fopen("homeros/sql", "a");
		for (int i = 0; i < 200; i++) fprintf(f, "%ssrv%d mssql host%d.corp sa master trust pass=x\n", i % 20 ? "" : "# group Grp\n", i, i);
		fclose(f);
		for (int i = 0; i < 6; i++) { double t0 = now(); key(KEY_F8); double t1 = now(); key(KEY_F8); fprintf(stderr, "F8 open %d: %.3f ms, close %.3f ms\n", i, (t1 - t0) * 1e3, (now() - t1) * 1e3); }
		return 0;
	}
	if (!strcmp(p, "setup")) {
		run("ms.sql", "ms", "if db_id('zrv') is null create database zrv\ngo\nuse zrv\ngo\nif object_id('dbo.t1') is null create table dbo.t1 (a int)\ngo\nif object_id('dbo.t2') is null create table dbo.t2 (a int)\n");
		run("pg.sql", "pg", "drop schema if exists \"n\nl\" cascade;\ncreate schema \"n\nl\";\ncreate table \"n\nl\".t1 (a int);\ndrop schema if exists zlast cascade;\ncreate schema zlast;\ncreate table zlast.only_in_zlast (a int);\ncreate table if not exists public.\"tab\nle\" (a int);\ncreate table if not exists public.zz (a int);\n");
		return 0;
	}
	CHECK(key(KEY_F8) == 1);
	xb = e.buf;
	if (!strcmp(p, "sysR")) {
		CHECK(on("ms ") && key('l') && on("Databases") && key('l') && seen("zrv"));
		CHECK(on("System databases") && key('R')); spin(500); show("R on closed System databases");
		key('l'); spin(1500); show("then l");
	} else if (!strcmp(p, "closedR")) {
		CHECK(on("ms ") && key('l') && on("Databases") && key('l') && seen("zrv") && on("zrv") && key('l') && seen("Tables ("));
		show("before"); CHECK(on("Tables (") && key('R')); spin(1000); show("R on closed Tables");
		CHECK(on("Views (0)") && key('R')); spin(500); show("R on empty Views");
	} else if (!strcmp(p, "keepopen")) {
		CHECK(on("ms ") && key('l') && on("Databases") && key('l') && seen("zrv") && on("zrv") && key('l') && seen("Tables (") && on("Tables (") && key('l') && seen("dbo.t1"));
		CHECK(on("Databases") && key('R')); seen("zrv"); spin(500); show("R on Databases with zrv/Tables open");
	} else if (!strcmp(p, "nopass")) {
		CHECK(on("np ") && key('l') && on("Databases\n") ); on("np "); keys_input(&e, 'j', 0); key('l'); spin(500); show("line without pass="); fprintf(stderr, "msg: %s\n", e.msg);
	} else if (!strcmp(p, "newline")) {
		CHECK(on("pg ") && key('l')); keys_input(&e, 'j', 0); key('l'); CHECK(seen("postgres") && on("    \xe2\x96\xb8 postgres") && key('l') && seen("zlast"));
		show("schemas"); CHECK(on("zlast") && key('l')); spin(1500); show("l on the line that shows zlast");
		on("public"); key('l'); spin(1500); on("Tables ("); show("pos"); 
	} else if (!strcmp(p, "hole") || !strcmp(p, "nx") || !strcmp(p, "far")) {
		char w[32]; snprintf(w, sizeof w, "%s ", p);
		CHECK(on(w) && key('l')); keys_input(&e, 'j', 0);
		double t0 = now(); key('l'); fprintf(stderr, "key took %.1f ms\n", (now() - t0) * 1e3);
		spin(3000); show("after 3 s");
		t0 = now(); key('R'); fprintf(stderr, "R took %.1f ms\n", (now() - t0) * 1e3); spin(1000); show("R, 1 s"); fprintf(stderr, "Ctrl-C taken: %d\n", key(KEY_CTRL_C)); show("Ctrl-C");
		on("ms "); key('l'); keys_input(&e, 'j', 0); key('l'); fprintf(stderr, "other server: %d\n", seen("zrv"));
	} else if (!strcmp(p, "nogroup")) {
		show("no groups"); FILE *f = fopen("homeros/sql", "a"); fprintf(f, "added mssql 127.0.0.1 sa master trust pass=%s\n", sa); fclose(f);
		key(KEY_F8), key(KEY_F8); xb = e.buf; on("ms "); key('R'); spin(1500); show("line added, F8 F8, R on a server");
	} else if (!strcmp(p, "slash")) {
		CHECK(on("pg ") && key('l')); keys_input(&e, 'j', 0); key('l'); CHECK(seen("a/b") && on("a/b") && key('l')); spin(2000); show("database a/b opened");
	} else if (!strcmp(p, "stale")) {
		/* R (the read goes out), h, R on the closed node (not asked): the first read's answer is for no ask */
		CHECK(on("ms ") && key('l') && on("Databases") && key('l') && seen("zrv") && on("zrv") && key('l') && seen("Tables (") && on("Tables (") && key('l') && seen("dbo.t1"));
		CHECK(on("Tables (") && key('R') && strstr(tree(), "loading") && key('h') && key('R'));
		spin(2000);
		CHECK(key('l'));
		fprintf(stderr, "after R, h, R, 2 s, l: %s\n", strstr(tree(), "loading") ? "loading shown (the old answer was dropped)" : "NO loading: the dropped read's answer was taken");
	} else if (!strcmp(p, "rcursor")) {
		CHECK(on("ms ") && key('l') && on("Databases") && key('l') && seen("zrv") && on("zrv") && key('l') && seen("Tables (") && on("Tables (") && key('l') && seen("dbo.t2"));
		CHECK(on("dbo.t2") && key('R')); fprintf(stderr, "R on object dbo.t2, at once: line %zu: %s", e.win->line, cursor()); seen("dbo.t2"); spin(300); fprintf(stderr, "after the answer: line %zu: %s", e.win->line, cursor());
		CHECK(on("System databases") && key('R')); fprintf(stderr, "R on System databases, at once: line %zu: %s", e.win->line, cursor()); seen("zrv"); spin(300); fprintf(stderr, "after the answer: line %zu: %s", e.win->line, cursor());
		CHECK(on("G\n") && key('R')); fprintf(stderr, "R on group G: line %zu: %s", e.win->line, cursor()); show("after R on the group");
	} else if (!strcmp(p, "xhere")) {
		CHECK(on("ms ") && key('l') && on("Databases") && key('l') && seen("zrv") && on("zrv") && key('l') && seen("Tables (") && on("Tables (") && key('l') && seen("dbo.t2"));
		CHECK(on("dbo.t2") && key('R')); keys_input(&e, 'k', 0); seen("dbo.t2"); spin(300); fprintf(stderr, "R on dbo.t2, k, after the answer: line %zu: %s", e.win->line, cursor());
		CHECK(on("Tables (") && key('R')); fprintf(stderr, "later R on Tables itself, at once: line %zu: %s", e.win->line, cursor()); seen("dbo.t2"); spin(300); fprintf(stderr, "after the answer: line %zu: %s", e.win->line, cursor());
	} else if (!strcmp(p, "xhere2")) {
		CHECK(on("ms ") && key('l') && on("Databases") && key('l') && seen("zrv") && on("zrv") && key('l') && seen("Tables (") && on("Tables (") && key('l') && seen("dbo.t2"));
		CHECK(on("dbo.t2") && key('R') && key(KEY_CTRL_C)); spin(300); show("R on dbo.t2 then Ctrl-C");
		CHECK(on("Tables") && key('R')); seen("dbo.t2"); spin(300); fprintf(stderr, "later R on Tables itself, after the answer: line %zu: %s", e.win->line, cursor());
	} else if (!strcmp(p, "syskeep")) {
		CHECK(on("ms ") && key('l') && on("Databases") && key('l') && seen("zrv") && on("System databases") && key('l') && on("master") && key('l') && seen("Tables (") && on("zrv") && key('l') && seen("Views"));
		show("before R on Databases");
		CHECK(on("Databases") && key('R')); seen("zrv"); spin(1500); show("after R on Databases");
	} else if (!strcmp(p, "sysname")) {
		run("sn.sql", "ms", "if db_id('System databases') is null create database [System databases]\n");
		CHECK(!core_buf_goto(&e, xb->nr));
		CHECK(on("ms ") && key('l') && on("Databases") && key('l') && seen("zrv") && on("    \xe2\x96\xb8 System databases") && down());
		while (!strstr(cursor(), "System databases")) down();
		fprintf(stderr, "cursor on: %s", cursor());
		CHECK(key('l') && seen("Tables (")); show("a database named System databases open, the folder closed");
		CHECK(on("Databases") && key('R')); seen("zrv"); spin(1500); show("after R on Databases");
		run("sn2.sql", "ms", "drop database [System databases]\n");
	} else if (!strcmp(p, "anew")) {
		CHECK(on("ms ") && key('l') && on("Databases") && key('l') && seen("zrv") && on("zrv") && key('l') && seen("Tables (") && on("Tables (") && key('l') && seen("dbo.t2"));
		CHECK(on("dbo.t2") && key('R')); seen("dbo.t2"); spin(300); fprintf(stderr, "R on dbo.t2, after the answer: %s", cursor());
		snprintf(all, sizeof all, "ms mssql 127.0.0.1 sa master trust color=green pass=%s\n", sa); put("homeros/sql", all);
		CHECK(key(KEY_F8) == 1 && key(KEY_F8) == 1);
		CHECK(on("ms ") && key('l') && on("Databases") && key('l') && seen("zrv") && on("zrv") && key('l') && seen("Tables (") && on("Tables (") && key('l')); fprintf(stderr, "server made anew (color=), l on Tables, at once: %s", cursor()); seen("dbo.t2"); spin(300); fprintf(stderr, "after the answer: %s", cursor());
	} else if (!strcmp(p, "version")) {
		show("start"); CHECK(on("ms ") && key('l') && on("Databases") && key('l') && seen("zrv")); show("after the login");
		key(KEY_F8), key(KEY_F8); show("after F8 F8");
	}
	return 0;
}
