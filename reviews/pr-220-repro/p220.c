/* PR 220 review probe: p220 SCENARIO.  Needs no server (lookup only).
   Built as tests/test_sql_editor.c is (mk.sh). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>
#include "core.h"
#include "keys.h"
#include "loop.h"
#include "sql.h"
#include "text.h"
#include "tools.h"

static Editor e;
static char dir[512], conf[4096];

static void put(const char *path, const char *s, int mode)
{
	FILE *f = fopen(path, "w");
	if (!f || fputs(s, f) < 0 || fclose(f) || chmod(path, (mode_t)mode)) perror(path), exit(2);
}
static void cat(const char *path)
{
	struct stat st;
	char b[8192];
	FILE *f = fopen(path, "r");
	if (!f) { printf("  %s: no file\n", path); return; }
	size_t n = fread(b, 1, sizeof b - 1, f);
	b[n] = 0, fclose(f), stat(path, &st);
	printf("--- %s mode %o, %zu bytes\n%s---\n", path + strlen(dir), st.st_mode & 0777, n, b);
}
static void buf(void)
{
	char b[8192];
	size_t n = text_read(e.buf->text, 0, b, text_len(e.buf->text) < sizeof b - 1 ? text_len(e.buf->text) : sizeof b - 1);
	b[n] = 0;
	printf("--- buffer %s (modified %d, cursor line %zu)\n%s---\n", e.buf->path ? e.buf->path : "(none)", core_modified(e.buf), e.win->line, b);
}
static const char *item(const char *pre)
{
	static char t[8192];
	const char *n;
	*t = 0;
	for (int i = 0; (n = sql_pick(&e, i)); i++) { printf("  item %d: %s\n", i, n); if (!strncmp(n, pre, strlen(pre))) snprintf(t, sizeof t, "%s", n); }
	return t;
}
static void tree(const char *d, const char *needle)
{
	char p[4096], b[65536];
	DIR *D = opendir(d);
	struct dirent *x;
	struct stat st;
	while (D && (x = readdir(D))) {
		if (x->d_name[0] == '.') continue;
		snprintf(p, sizeof p, "%s/%s", d, x->d_name);
		if (stat(p, &st)) continue;
		if (S_ISDIR(st.st_mode)) { printf("  dir  %o %s\n", st.st_mode & 0777, p + strlen(dir)); tree(p, needle); continue; }
		FILE *f = fopen(p, "r");
		size_t n = f ? fread(b, 1, sizeof b - 1, f) : 0;
		if (f) fclose(f);
		b[n] = 0;
		int has = 0;
		for (size_t i = 0; i + strlen(needle) <= n && !has; i++) has = !memcmp(b + i, needle, strlen(needle));
		printf("  file %o %s%s\n", st.st_mode & 0777, p + strlen(dir), has ? "   HOLDS THE PASSWORD" : "");
	}
	if (D) closedir(D);
}
#define RUN(x) do { e.msg[0] = 0; int r_ = (x); printf("%s = %d   msg: %s\n", #x, r_, e.msg); } while (0)

int main(int argc, char **argv)
{
	const char *sc = argc > 1 ? argv[1] : "";
	char f[8192], st[600];
	snprintf(dir, sizeof dir, "/tmp/p220XXXXXX");
	if (!mkdtemp(dir) || chdir(dir) || mkdir("homeros", 0700) || mkdir("ms", 0700) || mkdir("state", 0700)) return 2;
	chmod(dir, 0755);
	setenv("XDG_CONFIG_HOME", dir, 1), setenv("HOME", dir, 1);
	snprintf(st, sizeof st, "%s/state", dir), setenv("XDG_STATE_HOME", st, 1), setenv("XDG_DATA_HOME", st, 1);
	snprintf(conf, sizeof conf, "%s/homeros/sql", dir);
	const char *base = "ms mssql 127.0.0.1 sa master trust pass=S3cret-Pw\n";
	put("ms/a.sql", "select 1\n", 0600), put("ms/b.sql", "select 2\n", 0600);
	if (strcmp(sc, "nofile")) put(conf, !strcmp(sc, "empty") ? "" : !strcmp(sc, "crlf") ? "ms mssql 127.0.0.1 sa master trust pass=S3cret-Pw\r\n" : base, !strcmp(sc, "mode644") ? 0644 : !strcmp(sc, "ro") ? 0400 : !strcmp(sc, "wo") ? 0200 : 0600);
	if (!strcmp(sc, "mode644")) put(conf, "ms mssql 127.0.0.1 - master trust\n", 0644);
	if (core_open(&e, "ms/a.sql")) return 2;
	Buf *a = e.buf;
	if (!strcmp(sc, "spacedb") || !strcmp(sc, "fordb")) {
		const char *nm = !strcmp(sc, "spacedb") ? "ms/My Db" : "ms/a for b";
		RUN(sql_connect(&e, nm));
		snprintf(f, sizeof f, "%s", item("Use "));
		RUN(sql_connect(&e, f));
		buf();
		RUN(core_write(&e, e.buf, 0));
		cat(conf);
		RUN(core_edit_file(&e, "ms/b.sql", 0));
		const char *s = sql_status(&e, e.buf);
		printf("b.sql's connection (same folder): %s   want: %s\n", s ? s : "(none)", nm);
		RUN(sql_key(&e, KEY_F5));
	} else if (!strcmp(sc, "long")) {
		char d[2048] = "ms", p[2100];
		while (strlen(d) < 900) { strcat(d, "/dddddddddddddddddddddddddddddddddddddddddddddddd"); mkdir(d, 0700); }
		snprintf(p, sizeof p, "%s/q.sql", d), put(p, "select 1\n", 0600);
		RUN(core_edit_file(&e, p, 0));
		RUN(sql_connect(&e, "ms/master"));
		snprintf(f, sizeof f, "%s", item("Use "));
		printf("folder %zu bytes, item %zu bytes\n", strlen(dir) + 1 + strlen(d), strlen(f));
		RUN(sql_connect(&e, f));
		size_t n = text_len(e.buf->text);
		printf("buffer %zu bytes; the dir line names a folder of %zu bytes\n", n, n - strlen(base) - 4 - 10 - 1);
		RUN(core_write(&e, e.buf, 0));
		RUN(core_edit_file(&e, "ms/b.sql", 0)); RUN(core_edit_file(&e, p, 0));
		Buf *q = e.buf;
		RUN(core_edit_file(&e, "ms/b.sql", 0));
		(void)q;
		snprintf(p, sizeof p, "%s/r.sql", d), put(p, "select 1\n", 0600);
		RUN(core_edit_file(&e, p, 0));
		const char *s = sql_status(&e, e.buf);
		printf("r.sql's connection (same folder): %s   want: ms/master\n", s ? s : "(none)");
	} else if (!strcmp(sc, "twice")) {
		RUN(sql_connect(&e, "localhost trust"));
		RUN(sql_connect(&e, "Save localhost as a connection"));
		RUN(core_edit_file(&e, "ms/a.sql", 0));
		item("Save ");
		RUN(sql_connect(&e, "Save localhost as a connection"));
		buf();
		RUN(core_undo(&e, 0)); buf();
		RUN(core_undo(&e, 0)); buf();
	} else if (!strcmp(sc, "mode644")) {
		RUN(sql_connect(&e, "localhost"));
		RUN(sql_connect(&e, "Save localhost as a connection"));
		const char *pw = "pg pg 127.0.0.1 postgres postgres trust pass=S3cret-Pw\n";
		RUN(core_edit(&e, text_len(e.buf->text), 0, pw, strlen(pw)));
		RUN(core_write(&e, e.buf, 0));
		cat(conf);
		RUN(core_edit_file(&e, "ms/a.sql", 0));
		RUN(sql_connect(&e, "pg"));
	} else if (!strcmp(sc, "empty") || !strcmp(sc, "crlf") || !strcmp(sc, "ro") || !strcmp(sc, "wo") || !strcmp(sc, "nofile")) {
		RUN(sql_connect(&e, "localhost"));
		RUN(sql_connect(&e, "Save localhost as a connection"));
		buf();
		RUN(core_write(&e, e.buf, 0));
		cat(conf);
		printf("syntax %p lsp %p status %s\n", (void *)e.buf->syn, (void *)e.buf->lsp, sql_status(&e, e.buf) ? "sql" : "(none)");
	} else if (!strcmp(sc, "outside")) {
		RUN(sql_connect(&e, "localhost"));
		RUN(sql_connect(&e, "Save localhost as a connection"));
		sleep(1);
		put(conf, "ms mssql 127.0.0.1 sa master trust pass=S3cret-Pw\nother pg 10.0.0.1 u d pass=Outside-Pw\n", 0600);
		RUN(core_write(&e, e.buf, 0));
		cat(conf);
		RUN(core_write(&e, e.buf, 1));
		cat(conf);
		tree(dir, "Outside-Pw");
	} else if (!strcmp(sc, "keys")) {
		/* as typed: the picker by :Connect, its filter, Enter; twice; then u */
		RUN(sql_connect(&e, "localhost"));
		for (int k = 0; k < 2; k++) {
			for (const char *t = ":Connect\r"; *t; t++) keys_input(&e, (unsigned char)*t, 0);
			for (const char *t = "Savelocal"; *t; t++) if (!tools_key(&e, (unsigned char)*t)) printf("picker did not take %c\n", *t);
			RUN(tools_key(&e, KEY_ENTER));
			buf();
			if (!k) RUN(core_edit_file(&e, "ms/a.sql", 0));
		}
		keys_input(&e, 'u', 0); printf("after u: "); buf();
		keys_input(&e, 'u', 0); printf("after u u: "); buf();
	} else if (!strcmp(sc, "second")) {
		/* Save, :w, back, Use: is the buffer modified after the second line? */
		RUN(sql_connect(&e, "localhost"));
		RUN(sql_connect(&e, "Save localhost as a connection"));
		printf("modified after Save: %d\n", core_modified(e.buf));
		RUN(core_write(&e, e.buf, 0));
		RUN(core_edit_file(&e, "ms/a.sql", 0));
		snprintf(f, sizeof f, "%s", item("Use "));
		RUN(sql_connect(&e, f));
		printf("modified after Use: %d\n", core_modified(e.buf));
		buf();
	} else if (!strcmp(sc, "second-keys")) {
		/* the same as typed: picker, :w, :e, picker; then is it modified, and does :q ask? */
		RUN(sql_connect(&e, "localhost"));
		const char *steps[] = { ":Connect\r", "Savelocal", ":w\r", ":e ms/a.sql\r", ":Connect\r", "Uselocal", NULL };
		for (int k = 0; steps[k]; k++) {
			if (steps[k][0] == ':') for (const char *t = steps[k]; *t; t++) keys_input(&e, (unsigned char)*t, 0);
			else { for (const char *t = steps[k]; *t; t++) tools_key(&e, (unsigned char)*t); tools_key(&e, KEY_ENTER); }
			printf("after %.8s: buffer %s, modified %d, msg: %s\n", steps[k], e.buf->path, core_modified(e.buf), e.msg);
		}
		buf();
		for (const char *t = ":q\r"; *t; t++) keys_input(&e, (unsigned char)*t, 0);
		printf("after :q: quit %d, msg: %s\n", e.quit, e.msg);
		cat(conf);
	} else if (!strcmp(sc, "leak")) {
		RUN(sql_connect(&e, "localhost"));
		RUN(sql_connect(&e, "Save localhost as a connection"));
		const char *pw = "pg pg 127.0.0.1 postgres postgres trust pass=N3w-Typed-Pw\n";
		RUN(core_edit(&e, text_len(e.buf->text), 0, pw, strlen(pw)));
		for (int i = 0; i < 150; i++) loop_once(10);   /* the journal's second */
		printf("before :w (the buffer holds S3cret-Pw and N3w-Typed-Pw):\n"); tree(dir, "N3w-Typed-Pw");
		RUN(core_write(&e, e.buf, 0));
		for (int i = 0; i < 150; i++) loop_once(10);
		printf("after :w:\n"); tree(dir, "N3w-Typed-Pw");
		RUN(core_edit_file(&e, "ms/a.sql", 0));
		e.msg[0] = 0;
		item("zz");
		printf("msg after the picker: %s\n", e.msg);
		core_free(&e);
		printf("after the editor closed:\n"); tree(dir, "N3w-Typed-Pw");
		return 0;
	}
	(void)a;
	return 0;
}
