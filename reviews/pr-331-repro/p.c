/* review probe for PR 331: p CONN CASES; a case is
   === name :: keys typed at | :: word to pick (or -)
   then the file's text with | where the keys are typed */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <sys/stat.h>
#include "check.h"
#include "core.h"
#include "keys.h"
#include "loop.h"
#include "snip.h"
#include "sql.h"
static Editor e;
static void feed(int k) { if (e.ks.pending || !snip_key(&e, k, 0)) keys_feed(&e, k, 0); }
static void put(const char *path, const char *s, size_t n)
{
	FILE *f = fopen(path, "w");
	CHECK(f && fwrite(s, 1, n, f) == n && !fclose(f) && !chmod(path, 0600));
}
static void nof(void *a, const char *b, const char *c, const char *d) { (void)a, (void)b, (void)c, (void)d; }
int main(int argc, char **argv)
{
	static char all[1 << 20], conf[4096];
	(void)argc;
	const char *cn = argv[1];
	FILE *f = fopen(argv[2], "r");
	all[fread(all, 1, sizeof all - 1, f)] = 0;
	char dir[] = "/tmp/rvXXXXXX";
	CHECK(mkdtemp(dir) && !chdir(dir) && !mkdir("homeros", 0700));
	setenv("XDG_CONFIG_HOME", dir, 1), setenv("XDG_STATE_HOME", dir, 1);
	int n = snprintf(conf, sizeof conf, "ms mssql 127.0.0.1 sa Shop trust pass=Homeros_Test1\npg pg 127.0.0.1 postgres postgres trust pass=Homeros_Test1\nora oracle 127.0.0.1 system FREEPDB1 trust pass=Homeros_Test1\n%s%s%s%s", strcmp(cn, "none") ? "dir " : "", strcmp(cn, "none") ? dir : "", strcmp(cn, "none") ? " " : "", strcmp(cn, "none") ? cn : "");
	put("homeros/sql", conf, (size_t)n);
	put("login.sql", "select 1\n", 9);
	CHECK(!core_open(&e, "login.sql"));
	if (strcmp(cn, "none")) {
		CHECK(sql_key(&e, KEY_F5) == 1);
		long long q0 = loop_now(); int got = 0;
		for (; !got && loop_now() - q0 < 30000000000LL;) { loop_once(5); got = sql_catalog(&e, e.buf, NULL, nof, NULL); }
		printf("catalog: %d tables\n", got);
	}
	int nr = 0;
	for (char *p = all; (p = strstr(p, "=== ")); ) {
		char *nm = p + 4, *nl = strchr(nm, '\n'), *k = strstr(nm, " :: "), *w = strstr(k + 4, " :: "), *t = nl + 1, *z = strstr(t, "\n=== ");
		*k = 0, k += 4, *w = 0, w += 4, *nl = 0;
		p = z ? z + 1 : t + strlen(t);
		size_t len = (size_t)((z ? z : p) - t);
		while (len && t[len - 1] == '\n') len--;
		char *bar = memchr(t, '|', len), file[32], buf[8192];
		size_t at = (size_t)(bar - t);
		memcpy(buf, t, at), memcpy(buf + at, bar + 1, len - at - 1), buf[len - 1] = '\n';
		snprintf(file, sizeof file, "c%d.sql", nr++);
		put(file, buf, len);
		CHECK(!core_edit_file(&e, file, 0));
		sql_status(&e, e.buf);   /* the editor draws the status bar first */
		for (int i = 0; i < 6; i++) loop_once(2);
		size_t ln = 0, c0 = 0;
		for (size_t i = 0; i < at; i++) if (t[i] == '\n') ln++, c0 = i + 1;
		e.win->line = ln, e.win->col = 0;
		feed('i');
		e.win->col = at - c0;
		for (char *s = k; *s; s++) feed(*s);
		printf("%s [%s]: %d:", nm, k, e.npum);
		for (int i = 0; i < e.npum && (getenv("ALL") || i < 14); i++) printf(" %s", e.pum[i].word);
		if (*w != '-') {
			int rank = 0;
			for (int i = 0; i < e.npum && !rank; i++) if ((!strcasecmp(e.pum[i].word, w) || (getenv("FIRST") && i == 0))) rank = i + 1;
			if (!rank) printf("\n    PICK %s NOT OFFERED", w);
			else {
				size_t l;
				for (int i = 0; rank > 1 && i < rank; i++) feed(14);
				feed(25);
				const unsigned char *s = core_line(&e, e.win->line, &l);
				printf("\n    picked %s -> %.*s", w, (int)l, (const char *)s);
			}
		}
		putchar('\n'), fflush(stdout);
		feed(KEY_ESC);
		if (e.pum) feed(KEY_ESC);
		core_edit_file(&e, "login.sql", 1);
	}
	_exit(0);
}
