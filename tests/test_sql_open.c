/* requirements (design/FEATURES.md): F5.3 */
/* The names for completion read as soon as a .sql file shows, with no F5
   (Davy, 2026-12-25), as design/specs/SqlCat.tla has it: the server looked
   up in a child first, a failed login never tried again unasked, and a
   lookup whose connection :Connect replaced left unheard. */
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
/* logins the mute server has seen since the last call; each is ended */
static int logins(void)
{
	int n = 0;
	for (int c; (c = accept(mute, NULL, NULL)) >= 0; n++) close(c);
	return n;
}
static void show(const char *path)
{
	CHECK(!access(path, F_OK) || (put(path, "select 1\n"), 1));
	long long t = loop_now();
	CHECK(!core_edit_file(&e, path, 0) && (*e.msg = 0, sql_status(&e, e.buf)) && loop_now() - t < 300000000);
}

/* children run since the last call */
static long asked(void)
{
	struct stat s;
	return stat("asked", &s) ? 0 : (unlink("asked"), (long)s.st_size);
}
/* R in the explorer on the server of name */
static void again(const char *name)
{
	char b[400] = "";
	Buf *q = e.buf;
	CHECK(sql_key(&e, KEY_F8) == 1 && text_read(e.buf->text, 0, b, sizeof b - 1) && strstr(b, name));
	core_goto(&e, text_line_of(e.buf->text, (size_t)(strstr(b, name) - b)), 0);
	CHECK(sql_key(&e, 'R') == 1 && !core_buf_goto(&e, q->nr));
}

/* the child: "slow.invalid" is not found after 0.5 s, 127.0.0.2 at once, "localhost" is after 1.5 s */
static int child(int argc, char **argv)
{
	const char *host = argv[2];
	int slow = !strcmp(host, "slow.invalid"), late = !strcmp(host, "localhost");
	FILE *f = fopen("asked", "a");
	CHECK(f && fputc('.', f) == '.' && !fclose(f));
	usleep(slow ? 500000 : late ? 1500000 : 0);
	return !strcmp(host, "127.0.0.2") || sql_host(argc, argv);
}

int main(int argc, char **argv)
{
	if (argc == 4 && !strcmp(argv[1], "--sql-host")) return child(argc, argv);
	const char *sa = getenv("SQL_SA_PASSWORD");
	if (!sa) { fprintf(stderr, "test_sql_open: SQL_SA_PASSWORD: start the test server as src/sql/README.md says\n"); return 1; }
	char dir[] = "/tmp/sql_openXXXXXX", f[1024];
	CHECK(mkdtemp(dir) && !chdir(dir) && !mkdir("homeros", 0700) && !mkdir("ms", 0700) && !mkdir("dead", 0700) && !mkdir("sl", 0700) && !mkdir("no", 0700));
	setenv("XDG_CONFIG_HOME", dir, 1), setenv("XDG_STATE_HOME", dir, 1);
	struct sockaddr_in a = { .sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_ANY) };
	socklen_t al = sizeof a;
	CHECK((mute = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0)) >= 0 && !bind(mute, (struct sockaddr *)&a, al) && !listen(mute, 8) && !getsockname(mute, (struct sockaddr *)&a, &al));
	static const char conf[] = "ms mssql 127.0.0.1 sa master trust pass=%s\ndead mssql 127.0.0.1:%d sa master trust pass=x\nsl mssql %s sa master trust pass=%s\nno mssql 127.0.0.2:%d sa master trust pass=x\n"
		"dir %s/ms ms\ndir %s/dead dead\ndir %s/sl sl\ndir %s/no no\n";
	snprintf(f, sizeof f, conf, sa, ntohs(a.sin_port), "slow.invalid", sa, ntohs(a.sin_port), dir, dir, dir, dir);
	put("homeros/sql", f), put("ms/a.sql", "select 1\n");
	CHECK(!core_open(&e, "ms/a.sql") && !tables());

	/* a program whose main never asked sql_host starts no child, which
	   would be that program again */
	show("sl/z.sql"), turns(500);
	CHECK(!asked() && sql_host(argc, argv) == -1);
	char *no[] = { argv[0], "--sql-host", "slow.invalid", "", NULL };
	CHECK(sql_host(4, no) == 1);
	no[2] = "127.0.0.1", no[3] = "NOSUCH";
	CHECK(sql_host(4, no) == 1);

	/* no F5: the tables come, with no message, the buffer not logged in */
	show("ms/a.sql");
	for (int i = 0; i < 1000 && !tables(); i++) loop_once(10);
	CHECK(tables() > 0 && !strcmp(sql_status(&e, e.buf), "ms") && !*e.msg);

	/* a login that fails is not tried again by another file, nor by a
	   turn of the loop, nor by R in the explorer (whose login is its
	   own), only by :Connect or F5 */
	int n = 0;
	show("dead/a.sql");
	for (int i = 0; i < 500 && !(n = logins()); i++) loop_once(10);
	CHECK(n == 1);
	turns(200), show("dead/b.sql"), turns(300), show("dead/a.sql"), turns(300);
	CHECK(!logins() && !tables() && !*e.msg);
	again("dead"), turns(300), n = logins();
	show("dead/a.sql"), turns(300);
	CHECK(n == 1 && !logins());
	CHECK(!sql_connect(&e, "dead"));
	show("dead/a.sql"), turns(500);
	CHECK(logins() == 1);
	CHECK(sql_key(&e, KEY_F5) == 1);
	turns(500);
	CHECK(logins() == 1);   /* the session's own: it never logged in, so no names are asked for */

	/* a server that is not found is asked for once and not dialled; a list
	   that waited for it says why it does not come */
	asked(), show("no/a.sql"), turns(500);
	show("no/a.sql"), turns(300);
	CHECK(asked() == 1 && !logins());
	show("sl/a.sql");
	CHECK(!sql_use(&e, ""));
	turns(1000);
	CHECK(!strcmp(e.msg, "sql: sl: unknown host slow.invalid"));
	CHECK(!sql_connect(&e, "sl") && asked() == 1);

	/* a server that is slow to find is asked for in the child, and one no
	   longer meant is not taken for the new one's */
	show("sl/a.sql");
	turns(100);
	snprintf(f, sizeof f, conf, sa, ntohs(a.sin_port), "localhost", sa, ntohs(a.sin_port), dir, dir, dir, dir);
	put("homeros/sql", f);
	CHECK(asked() == 1 && !sql_connect(&e, "sl"));
	show("sl/a.sql");
	for (int i = 0; i < 1000 && !tables(); i++) loop_once(10);
	CHECK(tables() > 0);
	puts("test_sql_open: the names come when the file shows, one login each");
	return 0;
}
