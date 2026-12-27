/* reviewer's probe for PR 336 (not a test of the PR): copy to tests/ and run
   make -s test TESTS=rv336.  Needs SQL Server as src/sql/README.md says. */
#include <arpa/inet.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>
#include "check.h"
#include "core.h"
#include "keys.h"
#include "loop.h"
#include "sql.h"

static Editor e;
static void put(const char *path, const char *s)
{
	FILE *f = fopen(path, "w");
	CHECK(f && fputs(s, f) >= 0 && !fclose(f) && !chmod(path, 0600));
}
static void one(void *ctx, const char *schema, const char *table, const char *column) { (void)ctx, (void)schema, (void)table, (void)column; }
static int tables(void) { return sql_catalog(&e, e.buf, NULL, one, NULL); }
static void turns(int ms) { for (long long t = loop_now() + ms * 1000000LL; loop_now() < t;) loop_once(5); }
static int mute;
static int logins(void)
{
	int n = 0;
	for (int c; (c = accept(mute, NULL, NULL)) >= 0; n++) close(c);
	return n;
}
static void show(const char *path)
{
	if (access(path, F_OK)) put(path, "select 1\n");
	CHECK(!core_edit_file(&e, path, 0) && (*e.msg = 0, sql_status(&e, e.buf)));
}
static int child(const char *host, const char *inst)
{
	int slow = !strcmp(host, "slow"), late = !strcmp(host, "localhost");
	usleep(slow ? 500000 : late ? 1500000 : 0);
	return slow || sql_host(host, inst);
}
static const char *line(void)   /* the cursor's line in the current buffer */
{
	static char b[400];
	size_t n = text_line_len(e.buf->text, e.win->cur.line);
	if (n > sizeof b - 1) n = sizeof b - 1;
	text_read(e.buf->text, text_line_start(e.buf->text, e.win->cur.line), b, n), b[n] = 0;
	return b;
}

int main(int argc, char **argv)
{
	if (argc == 4 && !strcmp(argv[1], "--sql-host")) return child(argv[2], argv[3]);
	const char *sa = getenv("SQL_SA_PASSWORD");
	char dir[] = "/tmp/rv336XXXXXX", f[2048];
	CHECK(sa && mkdtemp(dir) && !chdir(dir) && !mkdir("homeros", 0700) && !mkdir("ms", 0700) && !mkdir("dead", 0700) && !mkdir("sl", 0700) && !mkdir("late", 0700));
	setenv("XDG_CONFIG_HOME", dir, 1), setenv("XDG_STATE_HOME", dir, 1);
	struct sockaddr_in a = { .sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_ANY) };
	socklen_t al = sizeof a;
	CHECK((mute = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0)) >= 0 && !bind(mute, (struct sockaddr *)&a, al) && !listen(mute, 8) && !getsockname(mute, (struct sockaddr *)&a, &al));
	snprintf(f, sizeof f, "ms mssql 127.0.0.1 sa master trust pass=%s\ndead mssql 127.0.0.1:%d sa master trust pass=x\nsl mssql slow sa master trust pass=%s\nlate mssql localhost sa master trust pass=%s\n"
		"dir %s/ms ms\ndir %s/dead dead\ndir %s/sl sl\ndir %s/late late\n", sa, ntohs(a.sin_port), sa, sa, dir, dir, dir, dir);
	put("homeros/sql", f), put("ms/a.sql", "select 1\n");
	CHECK(!core_open(&e, "ms/a.sql"));

	/* A: an unasked login that failed, then R in the explorer on that server, then the file shown again */
	int n = 0;
	show("dead/a.sql");
	for (int i = 0; i < 500 && !(n = logins()); i++) loop_once(10);
	turns(300);
	printf("A: unasked logins at the first show: %d (st failed now)\n", n + logins());
	Buf *q = e.buf;
	CHECK(sql_key(&e, KEY_F8) == 1);
	Buf *xb = e.buf;
	for (long l = 0; l < text_lines(xb->text) && (e.win->cur.line = l, strncmp(line(), "\xe2\x96\xb8 dead", 8)); l++) ;
	printf("A: explorer cursor on: %s\n", line());
	for (int k = 1; k <= 3; k++) {
		int r = sql_key(&e, 'R');
		turns(400);
		int mine = logins();
		CHECK(!core_buf_goto(&e, q->nr));
		*e.msg = 0, sql_status(&e, e.buf), turns(600);
		printf("A: R #%d (rc %d): logins by the explorer itself %d, then by showing the file again %d\n", k, r, mine, logins());
		CHECK(!core_buf_goto(&e, xb->nr));
	}

	/* B: :Use's list asked for while the lookup is out, and the lookup fails */
	CHECK(!core_buf_goto(&e, q->nr));
	show("sl/a.sql");
	turns(50);
	*e.msg = 0;
	int r = sql_use(&e, "");
	printf("B: sql_use rc %d, message at once: \"%s\"\n", r, e.msg);
	*e.msg = 0;
	turns(1200);
	printf("B: message after the lookup failed: \"%s\"\n", e.msg);

	/* C: F5 at once while the lookup is out (child answers after 1.5 s) */
	show("late/a.sql");
	long long t0 = loop_now();
	CHECK(sql_key(&e, KEY_F5) == 1);
	long long t1 = 0;
	for (int i = 0; i < 1000 && !tables(); i++) loop_once(10);
	t1 = loop_now();
	printf("C: F5 at open: tables %d after %.0f ms, status \"%s\"\n", tables(), (double)(t1 - t0) / 1e6, sql_status(&e, e.buf));
	return 0;
}
