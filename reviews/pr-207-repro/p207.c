/* Review probe for PR 207: p207 SCENARIO.  Linked as a test (mk.sh). */
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <time.h>
#include <unistd.h>
#include <sys/stat.h>
#ifdef _WIN32   /* the lab: built by winlink, run under Wine */
#include <direct.h>
#define mkdir(p, m) _mkdir(p)
#define setenv(k, v, o) _putenv_s(k, v)
#endif
#include "core.h"
#include "keys.h"
#include "loop.h"
#include "sql.h"
#include "text.h"
#include "tools.h"

static Editor e;
static double now(void) { return (double)loop_now() / 1e6; }
static void put(const char *p, const char *s) { FILE *f = fopen(p, "w"); fputs(s, f); fclose(f); chmod(p, 0600); }
static const char *picked(void)
{
	static char t[8192];
	const char *n;
	*t = 0;
	for (int i = 0; (n = sql_pick(&e, i)) && strlen(t) + strlen(n) + 4 < sizeof t; i++) strcat(strcat(strcat(t, "["), n), "] ");
	return t;
}
static void spin(int ms) { for (int i = 0; i < ms / 10; i++) loop_once(10); }
static void con(const char *name, int ms)
{
	*e.msg = 0;
	double t = now();
	int r = sql_connect(&e, name);
	t = now() - t;
	char first[256];
	snprintf(first, sizeof first, "%s", e.msg);
	spin(ms);
	const char *st = sql_status(&e, e.buf);
	printf(":Connect %-28.60s rc=%d %6.1f ms  at once: %s\n%40s after: %s | status: %s\n", name, r, t, first, "", e.msg, st ? st : "(none)");
}

int main(int argc, char **argv)
{
	const char *sc = argc > 1 ? argv[1] : "forms";
	char dir[512];
	snprintf(dir, sizeof dir, "%s/p207XXXXXX", getenv("TEMP") ? getenv("TEMP") : "/tmp");
	char conf[600], f[1024];
	if (!mkdtemp(dir) || chdir(dir) || mkdir("homeros", 0700) || mkdir("ms", 0700)) return 1;
	setenv("XDG_CONFIG_HOME", dir, 1), setenv("HOME", dir, 1);
	snprintf(conf, sizeof conf, "%s/homeros/sql", dir);
	
	put("ms/a.sql", !strcmp(sc, "typo") ? "create table #t (i int)\n" : !strcmp(sc, "lab") ? "select auth_scheme, encrypt_option, suser_sname() as who, db_name() as db from sys.dm_exec_connections where session_id = @@spid\n" : "select db_name() as d\n");
	if (core_open(&e, "ms/a.sql")) return 1;
	snprintf(f, sizeof f, "ms mssql 127.0.0.1 sa - trust pass=%s\nnotrust mssql 127.0.0.1 sa - pass=%s\nwin mssql 127.0.0.1 - -\n", getenv("SQL_SA_PASSWORD"), getenv("SQL_SA_PASSWORD"));
	if (!strcmp(sc, "forms")) {
		if (argc > 2) put(conf, f);
		static char big[700];
		memset(big, 'h', sizeof big - 1);
		const char *n[] = {"127.0.0.1", "127.0.0.1:1433", "127.0.0.1,1433", "localhost\\SQLEXPRESS", "tcp:127.0.0.1", ".", "(local)", "localhost",
			"[::1]", "[::1]:1433", "[::1]/master", "127.0.0.1/master", "127.0.0.1:99999", "127.0.0.1:", "127.0.0.1/", "/master", "a b", "x pass=y", "#x",
			"127.0.0.1 trust", "127.0.0.1/my db trust", "127.0.0.1/my db", "127.0.0.1,1433 trust", "[::1],1433", "127.0.0.1,", "127.0.0.1,x", "nosuchhost.invalid trust", "ms trust", "ms/ends in trust", " trust", "trust", "127.0.0.1  trust", "127.0.0.1 TRUST", "127.0.0.1 \xe2\x9c\x93", "dir", "win", "notrust", big, "nosuchhost.invalid", "sr", "MS", "127.0.0.1/my db"};
		for (size_t i = 0; i < sizeof n / sizeof *n; i++) con(n[i], 300);
	} else if (!strcmp(sc, "gone")) {   /* a line's server read, then the line removed */
		put(conf, f);
		con("ms", 3000);
		printf("picker with the line: %s\n", picked());
		put(conf, "other mssql 127.0.0.1 sa - trust pass=x\n");
		printf("picker, line removed: %s\n", picked());
		con("ms/master", 500);
		printf("picker after picking ms/master: %s\n", picked());
		con("ms", 500);
		printf("picker after picking ms: %s\n", picked());
	} else if (!strcmp(sc, "typo")) {   /* a live session with a temp table, then a mistyped name */
		put(conf, f);
		con("ms/tempdb", 100);
		sql_key(&e, KEY_F5);
		spin(1500);
		printf("after F5: status %s\n", sql_status(&e, e.buf));
		con(argc > 2 ? argv[2] : "mss/tempdb", 300);
		con("ms/tempdb", 100);
		sql_key(&e, KEY_F5);
		spin(1500);
		for (Win *w = e.wins; w; w = w->next) if (w->buf->nonumber) { static char r[4096]; size_t z = text_len(w->buf->text), a = z > 300 ? z - 300 : 0; r[text_read(w->buf->text, a, r, z - a)] = 0; printf("second F5 (create table #t again): %s\n", r); }
	} else if (!strcmp(sc, "lab")) {   /* the Kerberos lab, under Wine: p207 lab "HOST[ trust]" HOST/db */
		con(argv[2], 5000);
		printf("picker: %s\n", picked());
		con(argv[3], 100);
		sql_key(&e, KEY_F5);
		spin(4000);
		printf("after F5: msg %s | status %s\n", e.msg, sql_status(&e, e.buf));
		for (Win *w = e.wins; w; w = w->next) if (w->buf->nonumber) { static char r[4096]; r[text_read(w->buf->text, 0, r, sizeof r - 1)] = 0; printf("results:\n%s\n", r); }
		printf("picker: %s\n", picked());
	} else if (!strcmp(sc, "host")) {   /* with the host's line made an sa login (mk.sh SA=1): certificate, trust, the picker */
		put(conf, f);
		con("127.0.0.1:1433", 3000);
		printf("picker: %s\n", picked());
		con("127.0.0.1:1433 trust", 3000);
		printf("picker: %s\n", picked());
		con("127.0.0.1:1433/tempdb", 100);   /* as a picked item: no word */
		sql_key(&e, KEY_F5);
		spin(1500);
		printf("after F5: msg %s | status %s\n", e.msg, sql_status(&e, e.buf));
		con("127.0.0.1:1433", 3000);   /* typed again without the word */
		printf("picker: %s\n", picked());
	}
	return 0;
}
