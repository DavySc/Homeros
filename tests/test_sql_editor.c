/* requirements (design/FEATURES.md): F5.3, F3.9 */
/* SQL buffers in the editor (sql.h) against the test servers (see
   test_sql.c): F5 on the whole buffer and on a selection, GO batches and
   GO n, the grids then their messages, Alt+Break, the
   results split opened and closed, the folder's connection and :Connect,
   the connections file's refusals, and the catalog. */
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <sys/stat.h>
#ifdef _WIN32   /* src/sql/check.sh builds it for Windows (make win) */
#include <winsock2.h>
#include <direct.h>
#define SHUT_RDWR SD_SEND   /* the server closes it then; SD_BOTH reports no FD_CLOSE (Wine) */
typedef int socklen_t;
#define mkdir(p, m) _mkdir(p)
#define setenv(k, v, o) _putenv_s(k, v)
#define TMP getenv("TEMP")
#else
#include <arpa/inet.h>
#include <sys/socket.h>
#define TMP "/tmp"
#endif
#include "check.h"
#include "core.h"
#include "file.h"
#include "keys.h"
#include "loop.h"
#include "lsp.h"
#include "sql.h"
#include "text.h"
#include "grid.h"
#include "tools.h"

static Editor e;
static char res[1 << 16];

/* the buffer shown below the query, as text: its last 64 KB */
static const char *results(void)
{
	Win *w = e.wins;
	while (w && !w->buf->nonumber) w = w->next;
	size_t z = w ? text_len(w->buf->text) : 0, a = z > sizeof res - 1 ? z - (sizeof res - 1) : 0;
	size_t n = w ? text_read(w->buf->text, a, res, z - a) : 0;
	res[n] = 0;
	return res;
}

static int tran;   /* until's turns that showed TRAN or kept :q */

/* runs the loop until the results hold s */
static const char *until(const char *s)
{
	const char *t;
	for (int i = 0; i < 3000 && !strstr(results(), s); i++) loop_once(10), tran += ((t = sql_status(&e, e.buf)) && strstr(t, "TRAN")) || sql_txn(&e);
	if (!strstr(res, s)) fprintf(stderr, "results:\n%s\nwant: %s\n", res, s);
	return res;
}

/* runs the loop until the message holds s */
static int told(const char *s)
{
	for (int i = 0; i < 1000 && !strstr(e.msg, s); i++) loop_once(10);
	if (!strstr(e.msg, s)) fprintf(stderr, "message: %s\nwant: %s\n", e.msg, s);
	return !!strstr(e.msg, s);
}

/* the pieces after line l's end (Buf.eol), joined */
static const char *beside(size_t l)
{
	static char t[512];
	const VirtText *v;
	*t = 0;
	for (int i = 0, n = e.buf->eol ? e.buf->eol(e.buf, l, &v) : 0; i < n; i++) strcat(t, v[i].s);
	return t;
}

/* Enter on the results' first line holding s, down lines below it: what sql_key says */
static int enter_at(const char *s, size_t down)
{
	const char *m = strstr(results(), s);
	Win *w = e.wins;
	while (w && !w->buf->nonumber) w = w->next;
	if (!m || !w || core_win_goto(&e, 'w', core_buf_shown(&e, w->buf->nr))) return -1;
	core_goto(&e, text_line_of(w->buf->text, text_len(w->buf->text) - strlen(res) + (size_t)(m - res)) + down, 0);
	return sql_key(&e, KEY_ENTER);
}

static const char *text_of(const Buf *b)   /* b's text, its first 64 KB */
{
	static char t[1 << 16];
	return t[text_read(b->text, 0, t, sizeof t - 1)] = 0, t;
}

static void typed(const char *s)   /* keys as main.c gives them */
{
	for (; *s; s++) keys_input(&e, (unsigned char)*s, 0);
}

static void put(const char *path, const char *s, int mode)
{
	FILE *f = fopen(path, "w");
	CHECK(f && fputs(s, f) >= 0 && !fclose(f) && !chmod(path, (mode_t)mode));
}

/* F5 until the session takes it (a cancel answered), at most 3 s: 1 taken */
static int f5_once_idle(void)
{
	for (int i = 0; i < 300; i++) {
		e.msg[0] = 0;
		if (sql_key(&e, KEY_F5) == 1 && !e.msg[0]) return 1;
		loop_once(10);
	}
	return 0;
}


/* the columns of a table named hcat as "schema.hcat.column " */
static void hcat(void *ctx, const SqlName *n)
{
	char *o = ctx;
	if (n->part && n->pkind == 'c') snprintf(o + strlen(o), 256 - strlen(o), "%s.%s.%s ", n->schema, n->name, n->part);
}
/* the tables hcat alone */
static void htab(void *ctx, const SqlName *n)
{
	char *o = ctx;
	if (!strcasecmp(n->name, "hcat")) snprintf(o + strlen(o), 256 - strlen(o), "%s.%s ", n->schema, n->name);
}

/* the screen's text after a redraw, each row's cells' bytes */
static Grid g;
static const char *screen(void)
{
	static char t[1 << 14];
	size_t n = 0;
	CHECK(!grid_resize(&g, 24, 100));
	core_draw(&e, NULL, &g), tools_draw(&e, &g);   /* as main.c draws */
	for (int i = 0; i < g.rows * g.cols && n + 5 < sizeof t; i++) memcpy(t + n, g.c[i].ch, g.c[i].len < 5 ? g.c[i].len : 0), n += g.c[i].len < 5 ? g.c[i].len : 0;
	return t[n] = 0, t;
}

/* the picker's item name: its face, its detail into *d; -3 none */
static int item(const char *name, const char **d)
{
	const char *n;
	int f;
	for (int i = 0; (n = sql_pick(&e, i, d, &f)); i++) if (!strcmp(n, name)) return f;
	return -3;
}

/* the face of the first cell s is drawn from, after a redraw; -1 not drawn */
static int face_of(const char *s)
{
	screen();
	for (int i = 0, n = g.rows * g.cols; i < n; i++) {
		size_t k = 0;
		for (int j = i; j < n && s[k] && g.c[j].len && !memcmp(g.c[j].ch, s + k, g.c[j].len); j++) k += g.c[j].len;
		if (!s[k]) return g.c[i].face;
	}
	return -1;
}

/* the row of the screen's last box corner, after a redraw */
static int bottom(void)
{
	int r = -1;
	screen();
	for (int i = 0; i < g.rows * g.cols; i++) if (g.c[i].len == 3 && !memcmp(g.c[i].ch, "\xe2\x95\xb0", 3)) r = i / g.cols;
	return r;
}

/* the picker's "N more (Tab)" under server's databases: N, -1 none */
static int more(const char *server)
{
	const char *n, *d, *last = "";
	int f, m = -1;
	for (int i = 0; (n = sql_pick(&e, i, &d, &f)); i++)
		if (f != -1) last = n;
		else if (!strncmp(last, server, strlen(server)) && last[strlen(server)] == '/' && sscanf(n + strspn(n, " "), "\xe2\x94\x94 %d more (Tab)", &m) == 1) return m;
	return -1;
}

/* the items an empty prompt shows: all but those for Tab or a prompt */
static int shown(void)
{
	const char *d;
	int f, n = 0;
	for (int i = 0; sql_pick(&e, i, &d, &f); i++) n += f != -2;
	return n;
}

/* the picker's count, shown/all, as drawn */
static const char *count(void)
{
	static char c[32];
	const char *s = strstr(screen(), " Connections ");
	for (s = s ? strchr(s, '/') : NULL; s && s[-1] >= '0' && s[-1] <= '9';) s--;
	snprintf(c, sizeof c, "%.*s", s ? (int)strcspn(s, " ") : 0, s ? s : "");
	return c;
}

/* the connections picker's items, each followed by a space */
static const char *picked(void)
{
	static char t[4096];
	const char *n, *d;
	int f;
	*t = 0;
	for (int i = 0; (n = sql_pick(&e, i, &d, &f)) && strlen(t) + strlen(n) + 2 < sizeof t; i++) if (f != -1) strcat(strcat(t, n), " ");   /* not a heading */
	return t;
}

/* the catalog of the current buffer's connection gives hcat's columns as want (5 s at most) */
static int catalog(const char *want)
{
	char o[256];
	for (int i = 0; i < 500; i++, loop_once(10)) if (sql_catalog(&e, e.buf, "", "hcat", hcat, (*o = 0, o)) >= 0 && !strcmp(o, want)) return 1;
	fprintf(stderr, "hcat: \"%s\", not \"%s\"\n", o, want);
	return 0;
}

/* the connections to port cut, as by a network that goes */
static void cut(int port)
{
	struct sockaddr_in a;
	for (int fd = 3; fd < 1 << 16; fd++) {   /* a SOCKET on Windows */
		socklen_t n = sizeof a;
		if (!getpeername(fd, (struct sockaddr *)&a, &n) && a.sin_family == AF_INET && ntohs(a.sin_port) == port) shutdown(fd, SHUT_RDWR);
	}
}

/* path holding sql, opened and run to its end */
static const char *f5(const char *path, const char *sql)
{
	put(path, sql, 0600);
	CHECK(!core_edit_file(&e, path, 0) && sql_key(&e, KEY_F5) == 1);
	return until("Completion time");
}

/* the one number a query answers on SQL Server */
static int number(const char *sql) { return atoi(strstr(f5("ms/v.sql", sql), "\n1 \xe2\x94\x82 ") + 6); }

/* a one-column, one-row set (ASCII, under sql.c's CAP) as the results lay
   it out: the names on their rule, the row, its count */
static const char *one(const char *name, const char *val)
{
	static char o[512];
	size_t w = strlen(name) > strlen(val) ? strlen(name) : strlen(val), n = 0;
	n += (size_t)snprintf(o + n, sizeof o - n, "  \xe2\x94\x82 %-*s\n\xe2\x94\x80\xe2\x94\x80\xe2\x94\xbc", (int)w, name);
	for (size_t i = 0; i <= w; i++) n += (size_t)snprintf(o + n, sizeof o - n, "\xe2\x94\x80");
	snprintf(o + n, sizeof o - n, "\n1 \xe2\x94\x82 %s\n(1 row)\n", val);
	return o;
}

/* the Messages rule */
#define MSGS "\xe2\x94\x80\xe2\x94\x80 Messages \xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\n"

static int nwins(void) { int n = 0; for (Win *w = e.wins; w; w = w->next) n++; return n; }

/* sql_def on name, the cursor put on its first place in the buffer; what came of it: the buffer opened, or NULL and e.msg */
static Buf *def(const char *name)
{
	Buf *q = e.buf;
	const char *t = text_of(q);
	size_t at = (size_t)(strstr(t, name) - t), l = text_line_of(q->text, at);
	core_goto(&e, l, at - text_line_start(q->text, l)), *e.msg = 0;
	CHECK(sql_def(&e) == 1);
	for (int i = 0; i < 1000 && !*e.msg; i++) loop_once(10);
	return e.buf != q ? e.buf : NULL;
}

/* Oracle in the editor: F5, a block's output, Enter on an error, a
   transaction kept, K, gd, completion's catalog, what it lacks */
static void oracle(const char *conf, const char *pass)
{
	char f[1024];
	const char *d;
	snprintf(f, sizeof f, "ora oracle 127.0.0.1 system FREEPDB1 trust pass=%s\noi oracle 127.0.0.1\\I system FREEPDB1 pass=x\nop oracle 127.0.0.1 system FREEPDB1\nobad oracle 127.0.0.1 hnobody FREEPDB1 trust pass=x\ndir ~/ora ora\n", pass);
	put(conf, f, 0600);
	CHECK(!mkdir("ora", 0700));
	CHECK(strstr(f5("ora/a.sql", "select 1 as one from dual;\nbegin dbms_output.put_line('said'); end;\n/\n"), one("ONE", "1")) && strstr(res, "said\n") && !strstr(res, "ORA-"));
	CHECK(item("ora \xe2\x9c\x93", &d) != -3 && strstr(d, "Oracle 23.") && item("op", &d) != -3 && strstr(d, "password needed") && sql_connect(&e, "oi") && strstr(e.msg, "sql: oi: Oracle has no named instances"));
	CHECK(!sql_plan(&e, 0) && strstr(e.msg, "Oracle shows no query plans yet"));
	put("ora/b.sql", "select 1 from dual\n", 0600);
	CHECK(!core_edit_file(&e, "ora/b.sql", 0) && !sql_connect(&e, "obad") && sql_key(&e, KEY_F5) == 1 && strstr(until("pass= on its line"), "ORA-01017") && strstr(res, "pass= on its line"));
	/* the error's place, counted from the run's first character */
	f5("ora/e.sql", "select '\xc3\xa9' as x from dual;\nselect nosuch from dual\n");
	Buf *q = e.buf;
	CHECK(strstr(res, "ORA-00904") && enter_at("(at character ", 0) == 1 && e.buf == q && e.win->line == 1 && e.win->col == 7);
	/* a schema's things, its names in capitals, quoted, and behind a synonym */
	CHECK(strstr(f5("ora/m.sql", "begin execute immediate 'drop user hed cascade'; exception when others then null; end;\n/\nbegin execute immediate 'drop user hk cascade'; exception when others then null; end;\n/\nbegin execute immediate 'drop table system.hview'; exception when others then null; end;\n/\ncreate user hed no authentication quota unlimited on users;\n"
		"create table hed.hcat (k number(9) primary key, \"v w\" varchar2(9 char) default 'x' not null, b date);\ncreate or replace synonym hed_s for hed.hcat;\n"
		"create or replace view hed.hview as select k from hcat;\ncreate or replace procedure hed.\"h p\"(a in number, b out varchar2) is\nbegin\n  b := 'it''s';\nend;\n/\n"
		"create package hed.hk is procedure q; end;\n/\ncreate sequence hed.hseq;\ncreate type hed.htype as object (a number);\n/\ncreate user hk no authentication quota unlimited on users;\ncreate table hk.q (a number);\ncreate table hview (a number);\ncreate or replace package hed is x number; end;\n/\n")   /* names that take the ones asked for, if misread */, "Completion time") && !strstr(res, "ORA-"));
	/* a transaction: TRAN on the status line, :Disconnect refused until it ends */
	tran = 0, f5("ora/t.sql", "insert into hed.hcat (k) values (1)\n");
	CHECK(strstr(res, "(1 row affected)") && tran && sql_txn(&e) && strstr(sql_status(&e, e.buf), "TRAN") && sql_disconnect(&e) && strstr(e.msg, "transaction"));
	f5("ora/t.sql", "rollback\n");
	CHECK(!sql_txn(&e) && !sql_disconnect(&e));
	CHECK(f5("ora/t.sql", "select 1 as one from dual\n") && catalog("HED.HCAT.K HED.HCAT.v w HED.HCAT.B "));
#ifndef _WIN32   /* Oracle closes a half-closed connection only once the sleep is over (cut) */
	/* the connection cut in a run: the statements that finished */
	f5("ora/cut.sql", "select 1 as one from dual;\nselect 2 as two from dual;\n");
	CHECK(!text_insert(e.buf->text, text_len(e.buf->text), "begin dbms_session.sleep(20); end;\n/\n", 37) && sql_key(&e, KEY_F5) == 1 && !strstr(results(), "TWO") && strstr(until("TWO"), "TWO"));
	for (int i = 0; i < 50; i++) loop_once(10);
	cut(1521);
	CHECK(strstr(until("undone"), "\n2 statements finished. The next one may or may not have been carried out. Anything not committed is undone.\n"));
#endif
	/* K: the table through its synonym, a procedure's arguments; no such name: empty sets */
	put("ora/k.sql", "select * from hed_s;\nselect * from hed.hview;\ncall hed.\"h p\"(1);\nselect * from hnone;\ncall hed.hk.q();\nselect hed.hseq, hed.htype from dual;\n", 0600);
	CHECK(!core_edit_file(&e, "ora/k.sql", 0) && (core_goto(&e, 0, 15), sql_key(&e, 'K') == 1));
	until("Completion time");
	CHECK(strstr(res, "HCAT") && strstr(res, "VARCHAR2(9)") && strstr(res, "NUMBER(9,0)") && strstr(res, "primary key") && strstr(res, "UNIQUE") && !strstr(res, "ORA-"));
	CHECK((core_goto(&e, 2, 11), sql_key(&e, 'K') == 1) && strstr(until("Completion time"), "PROCEDURE") && strstr(res, "OUT") && !strstr(res, "ORA-"));
	/* gd: the server's own text, in its schema's words, which runs as it is */
	q = e.buf;
	CHECK(def("h p") && strstr(text_of(e.buf), "ALTER SESSION SET CURRENT_SCHEMA = \"SYSTEM\";\n") && strstr(text_of(e.buf), "\"HED\".\"h p\"") && strstr(text_of(e.buf), "b := 'it''s';\nend;\n/\n"));
	CHECK(sql_key(&e, KEY_F5) == 1 && until("Completion time") && !strstr(res, "ORA-") && !strstr(res, "PLS-") && !sql_disconnect(&e) && !core_buf_goto(&e, q->nr));
	CHECK(def("hview") && strstr(text_of(e.buf), "\"HED\".\"HVIEW\"") && !core_buf_goto(&e, q->nr));
	CHECK(def("hed_s") && strstr(text_of(e.buf), "CREATE TABLE \"HED\".\"HCAT\"") && !core_buf_goto(&e, q->nr));
	CHECK(def("hk.q") && strstr(text_of(e.buf), "PACKAGE \"HED\".\"HK\"") && !core_buf_goto(&e, q->nr));
	CHECK(def("hseq") && strstr(text_of(e.buf), "CREATE SEQUENCE") && !core_buf_goto(&e, q->nr));
	CHECK(def("htype") && strstr(text_of(e.buf), "TYPE \"HED\".\"HTYPE\"") && !core_buf_goto(&e, q->nr));
	CHECK(!def("hnone") && strstr(e.msg, "no definition of hnone on ora"));
	f5("ora/c.sql", "alter session set current_schema = hed;\nselect * from hview;\n");
	CHECK((core_goto(&e, 1, 15), sql_key(&e, 'K') == 1) && strstr(until("Completion time"), "VIEW") && !strstr(res, "TABLE") && !strstr(res, "ORA-"));   /* the session's schema, not the login's */
	CHECK(strstr(f5("ora/z.sql", "drop user hed cascade;\ndrop user hk cascade;\ndrop table system.hview;\ndrop package system.hed;\ndrop synonym hed_s;\n"), "Completion time") && !strstr(res, "ORA-"));
}

int main(int argc, char **argv)
{
	int host = sql_host(argc, argv);   /* the names' child is this program */
	if (host >= 0) return host;
	const char *sa = getenv("SQL_SA_PASSWORD"), *pg = getenv("SQL_PG_PASSWORD"), *ora = getenv("SQL_ORA_PASSWORD");
	if (!sa || !pg || !ora) { fprintf(stderr, "test_sql_editor: SQL_SA_PASSWORD, SQL_PG_PASSWORD and SQL_ORA_PASSWORD: start the test servers as src/sql/README.md says\n"); return 1; }
	char dir[512], conf[4096], f[4096];
	snprintf(dir, sizeof dir, "%s/sql_editorXXXXXX", TMP);
	CHECK(mkdtemp(dir) && !chdir(dir) && !mkdir("homeros", 0700) && !mkdir("ms", 0700) && !mkdir("pg", 0700));
	CHECK(!mkdir("ms/deep", 0700) && !mkdir("msx", 0700) && !mkdir("a b", 0700));
	setenv("XDG_CONFIG_HOME", dir, 1);
	setenv("HOME", dir, 1), setenv("USERPROFILE", dir, 1);   /* ~ (Windows: USERPROFILE) */
	setenv("XDG_STATE_HOME", dir, 1);   /* the picker's recent servers */
	snprintf(conf, sizeof conf, "%s/homeros/sql", dir);
	/* no connections file, then one that others can read with a password in it */
	put("ms/a.sql", "select 1 as one\ngo\nprint 'between'\ngo 2\nselect 2 as two\n", 0600);
	CHECK(!core_open(&e, "ms/a.sql"));
	CHECK(sql_key(&e, KEY_F5) == 1 && strstr(e.msg, "no connections file"));
	CHECK((*e.msg = 0, !sql_connect(&e, "")) && strstr(e.msg, "no connections file") && tools_key(&e, KEY_ESC) && tools_key(&e, KEY_ESC));   /* the picker says why it is empty */
	/* the longest dir line wins wherever it is; ~ is HOME; a folder with a
	   space; Postgres's port by default */
	snprintf(f, sizeof f, "ms mssql 127.0.0.1 sa master trust pass=%s\npg pg 127.0.0.1 postgres postgres trust pass=%s\n"
		"dir %s/ms/deep pg\ndir ~/ms ms\ndir %s/pg pg\ndir  %s/a b   ms \n"
		"bad mssql 127.0.0.1:99999 sa master pass=x\nletters mssql 127.0.0.1:1433x sa master pass=x\nnopass mssql 127.0.0.1 sa master trust\nnopw mssql 127.0.0.1 sa master\nv6 mssql [::1]:1433 sa master pass=x\n"
		"cs mssql 127.0.0.1 sa hcs trust pass=%s\nlim pg 127.0.0.1 hlim postgres trust pass=%s\nnohost mssql nohost.invalid sa master pass=x\n"
		"sp mssql 127.0.0.1 hsp master trust pass=Ho meros 1 x\r\nbypass=x mssql 127.0.0.1 hpw master trust\tpass=Ho pass=1  \n"
		"notrust mssql 127.0.0.1 sa master pass=%s\nnt mssql 127.0.0.1 sa - pass=%s\nnopa mssql 127.0.0.1 sa master trust\nbadpw mssql 127.0.0.1 sa master trust pass=x\n"
		"# group  Production \nsrv mssql 127.0.0.1 sa - trust color=red pass=%s\npink mssql 127.0.0.1 sa master color=pink pass=x\npgs pg 127.0.0.1 postgres - trust pass=%s\nsrvx mssql nohost.invalid sa - pass=x\n#old mssql 10.0.0.1 sa master pass=x\nhalf mssql 127.0.0.1 sa\npgms mssql 127.0.0.1 sa - trust pass=%s\nfresh mssql 127.0.0.1 sa tempdb trust pass=%s\n", sa, pg, dir, dir, dir, sa, pg, sa, sa, sa, pg, sa, sa);
	put(conf, f, 0644);
#ifndef _WIN32   /* there the profile is the user's (sql.c, as libpq) */
	CHECK(sql_key(&e, KEY_F5) == 1 && strstr(e.msg, "others can read it"));
	CHECK(!chmod(conf, 0600));
#endif
	/* the whole buffer: batches in order, GO 2 twice, the split below */
	CHECK(sql_key(&e, KEY_F5) == 1 && nwins() == 2 && e.win == e.wins);
	/* from the first line: the login's own messages are not shown; each
	   grid's messages after it, as they come */
	char want[1024];
	snprintf(want, sizeof want, "%s\n" MSGS "(1 row affected)\nbetween\nbetween\n\n", one("one", "1"));
	snprintf(want + strlen(want), sizeof want - strlen(want), "%s\n" MSGS "(1 row affected)\n\nCompletion time: ", one("two", "2"));
	CHECK(!strncmp(until("Completion time"), want, strlen(want)));
	/* the status line: SSMS's, its rows, its time, the connection */
	CHECK(e.wins->next && strstr(e.wins->next->buf->status, "\xe2\x9c\x93 Query executed successfully \xc2\xb7 2 rows \xc2\xb7 00:00:0") && strstr(e.wins->next->buf->status, " \xc2\xb7 ms / master"));
	CHECK(e.wins->next && e.wins->next->buf->nomodifiable && e.wins->next->line == text_lines(e.wins->next->buf->text) - 1);   /* the window follows the end */
	/* a selection: only its lines run, on the same connection */
	core_goto(&e, 4, 0);
	keys_visual(&e, 'V', 4);
	int h = e.win->h;
	core_zoom(&e);   /* over the results: F5 shows them again */
	CHECK(e.win->h > h && sql_key(&e, KEY_F5) == 1 && e.win->h == h);
	CHECK(!strncmp(until("Completion time"), one("two", "2"), strlen(one("two", "2"))) && strstr(res, "(1 row affected)\n\nCompletion time"));
	keys_feed(&e, KEY_ESC, 0);
	/* SPC r closes the results and opens them again, the cursor staying in the query */
	CHECK(!sql_results(&e) && nwins() == 1 && !e.buf->nonumber);
	CHECK(!sql_results(&e) && nwins() == 2 && !e.buf->nonumber);
	/* results in another frame: F5 writes there, the cursor and the frame
	   stay (Davy, 2026-12-06); SPC r still shows them here */
	CHECK(!core_win_goto(&e, 'w', 2) && !core_win_to_tab(&e, 0) && e.tab != e.tabs);
	core_tab_enter(&e, e.tabs);
	Buf *q = e.buf, *r = e.tabs->next->wins->buf;
	CHECK(nwins() == 1 && sql_key(&e, KEY_F5) == 1 && nwins() == 1 && e.buf == q && e.tab == e.tabs && !text_len(r->text));
	core_tab_enter(&e, e.tabs->next);
	CHECK(strstr(until("Completion time"), one("two", "2")) && e.tabs->next->wins->buf == r);
	core_tab_enter(&e, e.tabs);
	CHECK(!sql_results(&e) && nwins() == 2 && e.buf == q && !core_tabclose(&e, e.tabs->next));
	/* the results a frame's second window; the terminal's tab pages are not
	   seen at once, so there F5 splits here; another frame on another
	   buffer does not count */
	CHECK(!core_win_goto(&e, 'w', 2) && !core_win_to_tab(&e, 0) && !core_new(&e, 0) && !core_win_move(&e, 'r', 1) && e.wins->next->buf == r);
	core_tab_enter(&e, e.tabs);
	CHECK(sql_key(&e, KEY_F5) == 1 && nwins() == 1 && e.buf == q);
	core_tab_enter(&e, e.tabs->next);
	CHECK(strstr(until("Completion time"), one("two", "2")));
	core_tab_enter(&e, e.tabs);
	e.tabline = 1;
	CHECK(sql_key(&e, KEY_F5) == 1 && nwins() == 2 && e.buf == q && strstr(until("Completion time"), one("two", "2")));
	e.tabline = 0;
	CHECK(!core_tabclose(&e, e.tabs->next) && !core_tabnew(&e, "") && (core_tab_enter(&e, e.tabs), !core_win_goto(&e, 'w', 2)) && !core_close(&e, 0));
	CHECK(sql_key(&e, KEY_F5) == 1 && nwins() == 2 && e.buf == q && strstr(until("Completion time"), one("two", "2")) && !core_tabclose(&e, e.tabs->next));
	/* Alt+Break: the run ends, SSMS's line, and the connection runs the next */
	put("ms/b.sql", "select top 3000000 a.object_id from sys.all_objects a, sys.all_objects b, sys.all_objects c\n", 0600);
	CHECK(!core_edit_file(&e, "ms/b.sql", 0) && sql_key(&e, KEY_F5) == 1);
	for (int i = 0; i < 20; i++) loop_once(10);
	CHECK(sql_key(&e, KEY_BREAK) == 1 && strstr(until("cancelled by user"), "Query was cancelled by user.\n"));
	for (int i = 0; i < 300 && !strstr(e.wins->next->buf->status, "canceled"); i++) loop_once(10);
	CHECK(!strncmp(e.wins->next->buf->status, "Query was canceled by user \xc2\xb7 ", 30));
	for (int i = 0; i < 100; i++) loop_once(10);
	CHECK(!core_edit_file(&e, "ms/a.sql", 0) && sql_key(&e, KEY_F5) == 1 && strstr(until("Completion time"), one("two", "2")));
	/* a refused GO line: the batches before it run, the text between them
	   and it does not (sqlcmd, measured), the line is named */
	put("ms/c.sql", "select 3 as three\ngo\nselect 4\ngo x\n", 0600);
	CHECK(!core_edit_file(&e, "ms/c.sql", 0) && sql_key(&e, KEY_F5) == 1 && strstr(e.msg, "line 4"));
	CHECK(strstr(until("Completion time"), one("three", "3")) && !strstr(res, "4\n"));
	/* the folder's connection is Postgres's; :Connect names another */
	put("pg/d.sql", "select 'pg' as x; select 1/0\n", 0600);
	CHECK(!core_edit_file(&e, "pg/d.sql", 0) && sql_key(&e, KEY_F5) == 1);
	CHECK(strstr(until("Completion time"), one("x", "pg")) && strstr(res, "\n(SELECT 1)\nERROR 22012: division by zero\n"));
	/* Enter on an error: the line the server names, counted from its batch's
	   first; Postgres's position in characters, not bytes; a procedure's
	   line is its own */
	put("pg/p.sql", "select '\xc3\xa9' as x;\nselect nosuch\n", 0600);
	CHECK(!core_edit_file(&e, "pg/p.sql", 0) && sql_key(&e, KEY_F5) == 1 && strstr(until("Completion time"), "(at character 25)"));
	q = e.buf;
	CHECK(enter_at("(at character 25)", 0) == 1 && e.buf == q && e.win->line == 1 && e.win->col == 7 && !sql_disconnect(&e));   /* Windows's loop watches 64 at most */
	CHECK(!sql_plan(&e, 0) && strstr(until("Completion time"), "(at character 8)"));   /* EXPLAIN's prefix not counted */
	CHECK(enter_at("(at character 8)", 0) == 1 && e.buf == q && e.win->line == 1 && e.win->col == 7);
	CHECK(sql_key(&e, KEY_F5) == 1 && strstr(until("Completion time"), "(at character 25)") && !sql_disconnect(&e));   /* F5 after it: nothing taken off */
	put("ms/m.sql", "print 'Msg 1, Level 1, State 1, Line 3'\nselect 1 as a\ngo\n\nselect 2 as b\nselect * from [nosuch, Line 9 (at character 3)]\ngo\ncreate procedure #p as select 1/0\ngo\nexec #p\n", 0600);
	CHECK(!core_edit_file(&e, "ms/m.sql", 0) && sql_key(&e, KEY_F5) == 1 && strstr(until("Completion time"), "Msg 208, Level 16, State 1, Line 3\n"));
	q = e.buf;
	CHECK(enter_at("Msg 208", 1) == 1 && e.buf == q && e.win->line == 5 && e.win->col == 0);
	CHECK(strstr(results(), "Msg 8134, Level 16, State 1, Procedure #p, Line 1\n") && enter_at("Msg 8134", 0) == 1 && strstr(e.msg, "procedure") && e.buf != q);
	CHECK(enter_at("(1 row)", 0) == 0 && enter_at("Msg 1, Level", 0) == 0);   /* not an error's line: a PRINT's */
	CHECK(!core_only(&e) && enter_at("Msg 208", 0) == 1 && e.buf == q && e.win->line == 5 && nwins() == 1);   /* the query shown nowhere: this window */
	core_goto(&e, 3, 0);   /* a later run's batches, not the last run's */
	keys_visual(&e, 'V', 5);
	CHECK(sql_key(&e, KEY_F5) == 1 && strstr(until("Completion time"), "Line 3\n") && !strstr(res, "Msg 1, Level"));
	keys_feed(&e, KEY_ESC, 0);
	CHECK(enter_at("Msg 208", 0) == 1 && e.buf == q && e.win->line == 5 && !sql_disconnect(&e));
	/* an error that is its batch's first line; the query's own window
	   before the previous one; with the query gone Enter is not taken */
	put("ms/m2.sql", "print 'a'\ngo\nselect * from nosuch\ngo\nraiserror('x\ny (at character 3)', 16, 1)\n", 0600);
	CHECK(!core_edit_file(&e, "ms/m2.sql", 0) && sql_key(&e, KEY_F5) == 1 && strstr(until("Completion time"), "a\nMsg 208"));
	q = e.buf;
	CHECK(enter_at("y (at character 3)", 0) == 0);   /* Postgres's form, SQL Server's error */
	CHECK(!core_win_goto(&e, 'w', 2) && !core_new(&e, 0) && nwins() == 3);   /* a scratch window below the results: the previous one */
	CHECK(enter_at("Msg 208", 0) == 1 && e.buf == q && e.win->line == 2 && e.wins->next->next->buf != q);
	CHECK(!core_win_goto(&e, 'w', 3) && !core_close(&e, 1) && !core_buf_delete(&e, q->nr, 1) && nwins() == 1 && enter_at("Msg 208", 0) == 0 && !sql_disconnect(&e));
	/* SPC l: the selection's estimated plan as a tree, nothing run (SSMS's
	   Ctrl+L); SPC L: F5 brings the actual plan too (Ctrl+M), the grid as
	   it was; a cancel still turns the plans off */
	put("ms/pl.sql", "create table ##pl (a int)\ninsert ##pl values (1)\ngo\nupdate ##pl set a = 2\nselect a from ##pl\n"
		"select top 3000000 a.object_id from sys.all_objects a, sys.all_objects b, sys.all_objects c\n", 0600);
	CHECK(!core_edit_file(&e, "ms/pl.sql", 0));
	core_goto(&e, 0, 0), keys_visual(&e, 'V', 1);
	CHECK(sql_key(&e, KEY_F5) == 1 && until("Completion time"));
	keys_feed(&e, KEY_ESC, 0), core_goto(&e, 3, 0), keys_visual(&e, 'V', 4);
	CHECK(!sql_plan(&e, 0) && strstr(until("Completion time"), "Query 1: Query cost (relative to the batch): ") && !strstr(res, "affected"));
	CHECK(strstr(res, "\nupdate ##pl set a = 2\nCost  Est rows  Operator\n  0%         1  UPDATE\n") && strstr(res, "Table Update (Update)  [##pl]\n") && strstr(res, "Query 2: ") && strstr(res, "\n100%         1    Table Scan  [##pl]\n") && !strstr(res, "100%         1    Table Update"));   /* an operator's own cost */
	keys_feed(&e, KEY_ESC, 0), core_goto(&e, 4, 0), keys_visual(&e, 'V', 4);
	CHECK(sql_key(&e, KEY_F5) == 1 && strstr(until("Completion time"), "\n1 \xe2\x94\x82 1\n"));   /* the UPDATE did not run */
	keys_feed(&e, KEY_ESC, 0), core_goto(&e, 3, 0), keys_visual(&e, 'V', 4);
	CHECK(!sql_plan(&e, 1) && strstr(e.msg, "actual plan") && sql_key(&e, KEY_F5) == 1 && strstr(until("Completion time"), "(1 row affected)") && strstr(res, "\n1 \xe2\x94\x82 2\n"));
	CHECK(strstr(res, "Cost  Est rows  Act rows  Operator\n") && strstr(res, "Table Scan  [##pl]\n") && !strstr(res, "Showplan"));
	keys_feed(&e, KEY_ESC, 0), core_goto(&e, 5, 0), keys_visual(&e, 'V', 5);
	CHECK(sql_key(&e, KEY_F5) == 1);
	for (int i = 0; i < 20; i++) loop_once(10);
	CHECK(sql_key(&e, KEY_BREAK) == 1 && until("cancelled by user"));
	for (int i = 0; i < 300 && !strstr(e.wins->next->buf->status, "canceled"); i++) loop_once(10);
	keys_feed(&e, KEY_ESC, 0), core_goto(&e, 4, 0), keys_visual(&e, 'V', 4);
	CHECK(!sql_plan(&e, 1) && strstr(e.msg, "no plan") && sql_key(&e, KEY_F5) == 1 && strstr(until("Completion time"), "\n1 \xe2\x94\x82 2\n") && !strstr(res, "Query 1:"));
	keys_feed(&e, KEY_ESC, 0);
	CHECK(!sql_disconnect(&e));
	/* SPC l runs nothing however the run starts or ends (PR 230's review):
	   the run a :Declare prompt's answer starts; one after a drop mid-run,
	   whose SET the new login never saw; on PostgreSQL, refused */
	put("ms/pd.sql", "select @v as v\n", 0600);
	CHECK(!core_edit_file(&e, "ms/pd.sql", 0) && !sql_plan(&e, 0) && e.mode == MODE_CMDLINE);
	typed("int = 5\r");
	CHECK(strstr(until("Completion time"), "Query 1:") && !strstr(res, "\n1 \xe2\x94\x82 5\n") && !sql_disconnect(&e));
	static char pe[200 * 12 + 19];
	for (int i = 0; i < 200; i++) memcpy(pe + 12 * i, "select 1\ngo\n", 12);
	put("ms/pe.sql", strcpy(pe + 2400, "select 7 as seven\n") - 2400, 0600);
	CHECK(!core_edit_file(&e, "ms/pe.sql", 0) && !sql_plan(&e, 0) && until("Query 1:") && !sql_disconnect(&e));
	core_goto(&e, 400, 0), keys_visual(&e, 'V', 400);
	CHECK(!sql_plan(&e, 0) && strstr(until("Completion time"), "Query 1:") && !strstr(res, "\n1 \xe2\x94\x82 7\n"));
	keys_feed(&e, KEY_ESC, 0);
	CHECK(!sql_disconnect(&e));
	/* PostgreSQL (pgAdmin's EXPLAIN, JSON): SPC l explains each statement
	   in a transaction rolled back, nothing run; SPC L: F5 brings ANALYZE's
	   plan, its changes rolled back (Davy, 2026-12-06), in a savepoint
	   inside a transaction already open; in a failed one left as it is */
	CHECK(strstr(f5("pg/p0.sql", "drop table if exists hpl; create table hpl (a int); insert into hpl values (1)\n"), "Completion") && !sql_disconnect(&e));
	put("pg/pl.sql", "update hpl set a = a + 1;\nselect a from hpl where a > 0;\n", 0600);
	tran = 0;   /* a plan's own BEGIN is not Davy's, up to its ROLLBACK's answer: no turn below shows TRAN */
	CHECK(!core_edit_file(&e, "pg/pl.sql", 0) && !sql_plan(&e, 0) && strstr(until("Completion time"), "Query 1: Total cost ") && !strstr(res, "Query 3"));
	CHECK(strstr(res, "\nupdate hpl set a = a + 1;\nCost  Est rows  Operator\n") && strstr(res, "  update\n") && !strstr(res, "EXPLAIN") && strstr(res, "ModifyTable (Update)  hpl\n") && strstr(res, "Query 2: ") && strstr(res, "Seq Scan  hpl\n") && !strstr(res, "BEGIN") && !strstr(res, "ROLLBACK"));
	core_goto(&e, 1, 16), keys_visual(&e, 'v', 1);   /* the selection's statements only, cut to it */
	CHECK(!sql_plan(&e, 0) && strstr(until("Completion time"), "Query 1: ") && strstr(res, "\nselect a from hpl\nCost") && !strstr(res, "Query 2"));
	keys_feed(&e, KEY_ESC, 0);
	CHECK(!sql_plan(&e, 1) && strstr(e.msg, "rolled back") && sql_key(&e, KEY_F5) == 1 && strstr(until("Completion time"), "Act rows") && !sql_disconnect(&e));
	CHECK(strstr(f5("pg/p1.sql", "select a from hpl\n"), "\n1 \xe2\x94\x82 1\n") && !sql_disconnect(&e));   /* neither ran: the UPDATE rolled back */
#define SET(t) (!text_delete(e.buf->text, 0, text_len(e.buf->text)) && !text_insert(e.buf->text, 0, t, strlen(t)))
	put("pg/p3.sql", "explain select 1\n", 0600);   /* SPC L before any run: Postgres's word */
	CHECK(!core_edit_file(&e, "pg/p3.sql", 0) && !sql_plan(&e, 1) && strstr(e.msg, "rolled back") && !sql_plan(&e, 1));
	CHECK(strstr(f5("pg/p3.sql", "explain select 1\n"), "QUERY PLAN") && strstr(res, "Result") && !strstr(res, "Total cost"));   /* F5's own EXPLAIN: its rows */
	CHECK(SET("select 1/0;\n") && !sql_plan(&e, 0) && strstr(until("Completion time"), "division by zero"));   /* an error in a plan's run: our BEGIN rolled back still */
	CHECK(SET("select 2 as two\n") && sql_key(&e, KEY_F5) == 1 && strstr(until("Completion time"), "\n1 \xe2\x94\x82 2\n") && !strstr(res, "25P02") && !sql_disconnect(&e));
	CHECK(SET("create view hv as select 1\n") && !sql_plan(&e, 0) && strstr(e.msg, "no statement"));   /* Bombus passes over it: said */
	CHECK(SET("select pg_sleep(0.5)\n") && !sql_plan(&e, 1) && sql_key(&e, KEY_F5) == 1 && until("Completion time") && !sql_plan(&e, 1) && !tran);
	put("pg/p2.sql", "begin;\n", 0600);
	CHECK(!core_edit_file(&e, "pg/p2.sql", 0) && sql_key(&e, KEY_F5) == 1 && until("Completion time") && strstr(sql_status(&e, e.buf), "\xe2\x9c\x93 TRAN"));
	CHECK(sql_disconnect(&e) && strstr(e.msg, "transaction is open") && sql_connect(&e, "ms") && strstr(e.msg, "transaction is open") && strstr(sql_status(&e, e.buf), "\xe2\x9c\x93 TRAN"));
	CHECK(SET("update hpl set a = 5;\n") && !sql_plan(&e, 1) && sql_key(&e, KEY_F5) == 1 && strstr(until("Completion time"), "Act rows") && !strstr(res, "ERROR") && !strstr(res, "WARNING"));
	CHECK(SET("select a from hpl; select 1/0\n") && !sql_plan(&e, 1) && sql_key(&e, KEY_F5) == 1 && strstr(until("Completion time"), "\n1 \xe2\x94\x82 1\n"));   /* the transaction open, the UPDATE undone; now failed */
	CHECK(!sql_plan(&e, 0) && strstr(until("Completion time"), "25P02") && strstr(sql_status(&e, e.buf), " TRAN"));   /* EXPLAIN fails there, the transaction left as it was: failed, still open */
	CHECK(SET("rollback to homeros\n") && sql_key(&e, KEY_F5) == 1 && strstr(until("Completion time"), "savepoint \"homeros\" does not exist"));   /* SPC L's savepoint released */
	CHECK(SET("rollback\n") && sql_key(&e, KEY_F5) == 1 && until("Completion time") && !strstr(res, "no transaction in progress") && !strstr(sql_status(&e, e.buf), "TRAN") && !sql_disconnect(&e));
	/* SPC m r: a function that writes is counted and rolled back; no results
	   opened, the ones there kept; the counts of a text since changed,
	   cancelled or failed are not shown */
	CHECK(SET("create table if not exists hcnt (a int); delete from hcnt; create or replace function hcnt_f() returns setof int language sql as 'insert into hcnt values (1) returning a';\n") && sql_key(&e, KEY_F5) == 1 && strstr(until("Completion time"), "(CREATE FUNCTION)"));
	CHECK(SET("select 1;\nselect * from hcnt_f() f\nwhere f = 1\nand f = 2;\n") && (core_goto(&e, 0, 0), sql_count(&e, "") < 0) && strstr(e.msg, "no SELECT from a table") && (core_goto(&e, 3, 0), !sql_count(&e, "")) && sql_count(&e, "") && strstr(e.msg, "a query is running") && told("rows after each step"));
	CHECK(!strcmp(beside(1), "  1 row") && !strcmp(beside(2), "               1") && !strcmp(beside(3), "                0  drops 1") && !*beside(0) && strstr(results(), "(CREATE FUNCTION)") && !strstr(sql_status(&e, e.buf), "TRAN"));
	CHECK(!sql_count(&e, "f = 2") && told("sql: f = 2") && strstr(beside(1), "0 rows  there is none") && !sql_count(&e, "") && told("rows after") && !strcmp(beside(1), "  1 row") && (e.buf->tick++, !*beside(1)) && (e.buf->tick--, *beside(1)) && !sql_count(&e, "") && !*beside(1));   /* off is from every row only */
	/* a condition too long is refused, not cut; a line shows its first 16 pieces */
	char why[257];
	memset(why, '1', 256), why[256] = 0;
	CHECK(sql_count(&e, why) < 0 && strstr(e.msg, "condition is too long"));
	CHECK(SET("select * from hcnt where 1=1 and 2=2 and 3=3 and 4=4 and 5=5 and 6=6 and 7=7 and 8=8 and 9=9 and 0=0 and 1=1 and 2=2 and 3=3 and 4=4 and 5=5 and 6=6 and 7=7 and 8=8\n") && (core_goto(&e, 0, 0), !sql_count(&e, "")) && told("rows after") && e.buf->eol(e.buf, 0, &(const VirtText *){ 0 }) == 16 && !sql_count(&e, ""));
	CHECK(SET("select count(*) from hcnt\n") && sql_key(&e, KEY_F5) == 1 && strstr(until("Completion time"), "\n1 \xe2\x94\x82 0\n"));
	CHECK(SET("select * from pg_sleep(0.3)\n") && (core_goto(&e, 0, 0), !sql_count(&e, "")) && !text_insert(e.buf->text, 0, " ", 1) && (e.buf->tick++, told("the text changed while")) && !*beside(0));
	CHECK(SET("select * from pg_sleep(20)\n") && !sql_count(&e, "") && (loop_once(50), sql_key(&e, KEY_BREAK) == 1) && told("counting cancelled") && !*beside(0));
	CHECK(SET("select * from hcnt where a / 0 = 1 and nope = 1\n") && !sql_count(&e, "") && told("\"nope\" does not exist") && !*beside(0));
	CHECK(SET("select 1\n\n\n") && (core_goto(&e, 2, 0), sql_count(&e, "") < 0) && strstr(e.msg, "no statement under the cursor"));
	/* SPC m p: each value now and new, nothing changed, a function that writes
	   refused by the server; in a transaction too, which stays open */
	CHECK(SET("begin; insert into hcnt values (1), (null);\n") && sql_key(&e, KEY_F5) == 1 && until("Completion time"));
	CHECK(SET("update hcnt h set a = a + 1 from (values (1), (2)) v (n) where a = 1;\n") && (core_goto(&e, 0, 0), !sql_preview(&e)) && strstr(until("Completion time"), "(2 rows") && strstr(res, "matches") && strstr(res, "new a") && strstr(res, "\n1 \xe2\x94\x82 2       \xe2\x94\x82 1 \xe2\x94\x82 2     \xe2\x94\x82 1\n"));
	CHECK(SET("delete from hcnt where exists (select hcnt_f())\n") && !sql_preview(&e) && strstr(until("Completion time"), "cannot execute INSERT in a read-only transaction") && enter_at("cannot execute", 0) == 1 && strstr(e.msg, "a preview's") && !core_win_goto(&e, 'w', 1) && strstr(sql_status(&e, e.buf), " TRAN"));
	CHECK(SET("select sum(a) s, count(*) n from hcnt\n") && sql_key(&e, KEY_F5) == 1 && strstr(until("Completion time"), "\n1 \xe2\x94\x82 1 \xe2\x94\x82 2\n"));
	CHECK(SET("rollback\n") && sql_key(&e, KEY_F5) == 1 && until("Completion time") && !strstr(sql_status(&e, e.buf), "TRAN"));
	CHECK(SET("delete from hcnt where exists (select hcnt_f())\n") && !sql_preview(&e) && until("Completion time") && (SET("insert into hcnt values (3)\n")) && sql_key(&e, KEY_F5) == 1 && strstr(until("Completion time"), "(INSERT 0 1)"));   /* READ ONLY ends with it */
	CHECK(SET("select 1\n") && sql_preview(&e) < 0 && strstr(e.msg, "no UPDATE or DELETE"));
	CHECK(SET("drop function hcnt_f; drop table hcnt\n") && sql_key(&e, KEY_F5) == 1 && until("Completion time") && !sql_disconnect(&e));
	/* K on PostgreSQL: psql's \\d in sp_help's sets */
	CHECK(SET("drop schema if exists \"S x\" cascade; create schema \"S x\"; create table \"S x\".\"T \"\"q\" (a int not null default 7 constraint ck check (a > 0), d int, b_\xc3\xa9 text); alter table \"S x\".\"T \"\"q\" drop column d; create index ix on \"S x\".\"T \"\"q\" (b_\xc3\xa9);\n"
		"select a from \"S x\".\"T \"\"q\" t\n") && sql_key(&e, KEY_F5) == 1 && strstr(until("Completion time"), "Completion"));
	CHECK((core_goto(&e, 1, 15), sql_key(&e, 'K') == 1) && strstr(until("Completion time"), "\n1 \xe2\x94\x82 S x   \xe2\x94\x82 T \"q \xe2\x94\x82 table\n"));   /* the sets whole: the dropped column and the system ones left out */
	CHECK(strstr(res, "\n  \xe2\x94\x82 Column_name \xe2\x94\x82 Type    \xe2\x94\x82 Nullable \xe2\x94\x82 Default\n\xe2\x94\x80\xe2\x94\x80\xe2\x94\xbc") && strstr(res, "\n1 \xe2\x94\x82 a           \xe2\x94\x82 integer \xe2\x94\x82 no       \xe2\x94\x82 7\n2 \xe2\x94\x82 b_\xc3\xa9         \xe2\x94\x82 text    \xe2\x94\x82 yes      \xe2\x94\x82 NULL\n(2 rows)\n"));
	CHECK(strstr(res, "\n1 \xe2\x94\x82 \"S x\".ix   \xe2\x94\x82 CREATE INDEX ix ON \"S x\".\"T \"\"q\" USING") && strstr(res, "\n1 \xe2\x94\x82 ck              \xe2\x94\x82 CHECK ((a > 0))\n"));
	CHECK((core_goto(&e, 1, 7), sql_key(&e, 'K') == 1) && strstr(until("Completion time"), "relation \"a\" does not exist") && enter_at("does not exist", 0) == 1 && strstr(e.msg, "K's query") && !core_win_goto(&e, 'w', 1));
	CHECK(SET("select nope\n") && sql_key(&e, KEY_F5) == 1 && strstr(until("Completion time"), "(at character 8)") && enter_at("does not exist", 0) == 1 && e.buf->path && strstr(e.buf->path, "p2.sql") && e.win->col == 7 && !sql_disconnect(&e));   /* F5's again Davy's */
	/* gd on PostgreSQL: a function's own CREATE OR REPLACE, a view's made so */
	CHECK(SET("create or replace function hkf(x int) returns int language sql as E'select x\\r\\n+ 1';\ncreate or replace view hkv as select 1 as one;\nselect hkf(1) from hkv\n") && sql_key(&e, KEY_F5) == 1 && strstr(until("Completion time"), "Completion") && !text_insert(e.buf->text, text_len(e.buf->text), "select a.b.c.d\n", 15));
	Buf *pq = e.buf;
	CHECK((core_goto(&e, 2, 8), *e.msg = 0, sql_def(&e) == 1));
	for (int i = 0; i < 300 && !*e.msg; i++) loop_once(10);
	CHECK(strstr(e.buf->path, "pg/hkf.sql") && strstr(text_of(e.buf), "SELECT set_config('search_path', '\"$user\", public', false);\nCREATE OR REPLACE FUNCTION public.hkf(x integer)") == text_of(e.buf) && strstr(text_of(e.buf), "select x\n+ 1"));   /* the server's CRLF as a file's lines */
	CHECK(!core_buf_goto(&e, pq->nr) && (core_goto(&e, 2, 20), *e.msg = 0, sql_def(&e) == 1));
	for (int i = 0; i < 300 && !*e.msg; i++) loop_once(10);
	CHECK(strstr(e.buf->path, "pg/hkv.sql") && !strcmp(text_of(e.buf), "SELECT set_config('search_path', '\"$user\", public', false);\nCREATE OR REPLACE VIEW public.hkv AS\n SELECT 1 AS one;\n") && sql_key(&e, KEY_F5) == 1 && strstr(until("Completion time"), "Completion") && !strstr(res, "ERROR") && !sql_disconnect(&e));
	CHECK(!core_buf_goto(&e, pq->nr) && (core_goto(&e, 3, 7), *e.msg = 0, sql_def(&e) == 1));   /* the server's error */
	for (int i = 0; i < 300 && !*e.msg; i++) loop_once(10);
	CHECK(e.buf == pq && strstr(e.msg, "dotted names"));
	/* a view off the path named with its schema, its body's names read on
	   that path (a public.hkt without wh would refuse it): F5 there changes it, not one in public */
	CHECK(SET("create table if not exists public.hkt (other int);\nset search_path = \"S x\";\ncreate table if not exists hkt (wh int);\ncreate or replace view hkb as select wh from hkt;\ncreate or replace view hkw as select 2 as two;\n") && sql_key(&e, KEY_F5) == 1 && strstr(until("Completion time"), "Completion"));
	CHECK((core_goto(&e, 4, 23), *e.msg = 0, sql_def(&e) == 1));
	for (int i = 0; i < 300 && !*e.msg; i++) loop_once(10);
	CHECK(strstr(e.buf->path, "pg/hkw.sql") && !strcmp(text_of(e.buf), "SELECT set_config('search_path', '\"S x\"', false);\nCREATE OR REPLACE VIEW \"S x\".hkw AS\n SELECT 2 AS two;\n") && sql_key(&e, KEY_F5) == 1 && strstr(until("Completion time"), "Completion") && !strstr(res, "ERROR") && !sql_disconnect(&e));
	CHECK(strstr(f5("pg/hkw2.sql", "select to_regclass('public.hkw') is null as ok\n"), one("ok", "t")) && !sql_disconnect(&e) && !core_buf_goto(&e, pq->nr));
	CHECK(SET("select 1 from \"S x\".hkb\n") && (core_goto(&e, 0, 22), *e.msg = 0, sql_def(&e) == 1));
	for (int i = 0; i < 300 && !*e.msg; i++) loop_once(10);
	CHECK(strstr(e.buf->path, "pg/S x.hkb.sql") && strstr(text_of(e.buf), "SELECT set_config('search_path', '\"S x\"', false);\nCREATE OR REPLACE VIEW \"S x\".hkb AS\n SELECT wh\n") == text_of(e.buf) && sql_key(&e, KEY_F5) == 1 && strstr(until("Completion time"), "Completion") && !strstr(res, "ERROR") && !sql_disconnect(&e));
	/* an empty path (pg_dump's own first line sets one) taken back as it was:
	   SET cannot say it */
	CHECK(!core_buf_goto(&e, pq->nr) && SET("create or replace view public.hke as select 3 as three;\nset search_path = '';\nselect 1 from public.hke\n") && sql_key(&e, KEY_F5) == 1 && strstr(until("Completion time"), "Completion") && (core_goto(&e, 2, 22), *e.msg = 0, sql_def(&e) == 1));
	for (int i = 0; i < 300 && !*e.msg; i++) loop_once(10);
	CHECK(strstr(e.buf->path, "pg/public.hke.sql") && strstr(text_of(e.buf), "SELECT set_config('search_path', '\"\"', false);\nCREATE OR REPLACE VIEW public.hke") == text_of(e.buf) && sql_key(&e, KEY_F5) == 1 && strstr(until("Completion time"), "Completion") && !strstr(res, "ERROR") && !sql_disconnect(&e) && !core_buf_goto(&e, pq->nr));
	/* Enter on an F5 error after a gd: the query's place still */
	CHECK(!core_buf_goto(&e, pq->nr) && SET("select nope;\nselect 1 from public.hkv\n") && sql_key(&e, KEY_F5) == 1 && strstr(until("Completion time"), "(at character 8)"));
	CHECK((core_goto(&e, 1, 15), *e.msg = 0, sql_def(&e) == 1));
	for (int i = 0; i < 300 && !*e.msg; i++) loop_once(10);
	CHECK(strstr(e.msg, "public.hkv from pg") && !core_buf_goto(&e, pq->nr) && enter_at("does not exist", 0) == 1 && e.buf == pq && e.win->line == 0 && e.win->col == 7 && !sql_disconnect(&e));
	/* gd and K first in a buffer: the dialect known before the query is chosen */
	put("pg/first.sql", "select 1 from hkv\n", 0600);
	CHECK(!core_edit_file(&e, "pg/first.sql", 0) && (core_goto(&e, 0, 15), *e.msg = 0, sql_def(&e) == 1));
	for (int i = 0; i < 300 && !*e.msg; i++) loop_once(10);
	CHECK(strstr(e.msg, "there already") && !core_edit_file(&e, "pg/first.sql", 0) && !sql_disconnect(&e));
	put("pg/first2.sql", "select 1 from hkv\n", 0600);
	CHECK(!core_edit_file(&e, "pg/first2.sql", 0) && (core_goto(&e, 0, 15), sql_key(&e, 'K') == 1) && strstr(until("Completion time"), "Column_name") && !strstr(res, "ERROR") && !sql_disconnect(&e));
	/* the name as a file's: quotes dropped, what a file name cannot hold as _; a lone CR kept; a materialized view has none */
	CHECK(!core_buf_goto(&e, pq->nr) && SET("create or replace function \"hk:\"\"x\"() returns int language sql as E'select 1 --a\\rb\\n';\ncreate materialized view if not exists hkm as select 1 as one;\nselect \"hk:\"\"x\"() from hkm\n") && sql_key(&e, KEY_F5) == 1 && strstr(until("Completion time"), "Completion") && !strstr(res, "ERROR"));
	CHECK((core_goto(&e, 2, 8), *e.msg = 0, sql_def(&e) == 1));
	for (int i = 0; i < 300 && !*e.msg; i++) loop_once(10);
	CHECK(strstr(e.buf->path, "pg/hk_x.sql") && strstr(text_of(e.buf), "select 1 --a\rb\n") && !core_buf_goto(&e, pq->nr) && (core_goto(&e, 2, 25), *e.msg = 0, sql_def(&e) == 1));
	for (int i = 0; i < 300 && !*e.msg; i++) loop_once(10);
	CHECK(e.buf == pq && strstr(e.msg, "no definition of hkm on pg") && !sql_disconnect(&e));
#undef SET
	CHECK(!core_edit_file(&e, "pg/d.sql", 0) && !sql_connect(&e, "ms") && strstr(e.msg, "ms"));
	/* one session's batches across dialects: Postgres's list, then GO's grown on it */
	CHECK(!text_delete(e.buf->text, 0, text_len(e.buf->text)) && !text_insert(e.buf->text, 0, "select 1\ngo\nselect 2\ngo\nselect 3 as three\n", 42));
	CHECK(sql_key(&e, KEY_F5) == 1 && strstr(until("Completion time"), "three") && !sql_connect(&e, "pg") && sql_key(&e, KEY_F5) == 1 && until("Completion time"));
	CHECK(!sql_connect(&e, "ms") && sql_key(&e, KEY_F5) == 1 && strstr(until("Completion time"), "three") && !sql_disconnect(&e));
	CHECK(!text_delete(e.buf->text, 0, text_len(e.buf->text)) && !text_insert(e.buf->text, 0, "select 'pg' as x; select 1/0\n", 29));
	put("pg/e.sql", "select @@version v\n", 0600);
	CHECK(!core_edit_file(&e, "pg/e.sql", 0) && !sql_connect(&e, "ms") && sql_key(&e, KEY_F5) == 1 && strstr(until("Completion time"), "Microsoft SQL Server"));
	/* a run sends the text as it was at F5: an edit while batch 1 waits
	   does not reach batch 2 (SqlSess.tla's Snapshot) */
	put("ms/f.sql", "waitfor delay '00:00:00.5'\ngo\nselect 1042 as id\n", 0600);
	CHECK(!core_edit_file(&e, "ms/f.sql", 0) && sql_key(&e, KEY_F5) == 1);
	for (int i = 0; i < 10; i++) loop_once(10);
	CHECK(!text_insert(e.buf->text, 40, "  ", 2));   /* "select 104  2 as id" */
	CHECK(strstr(until("Completion time"), one("id", "1042")));
	/* F5 while the server has not answered a cancel says so; the session
	   then runs the next F5 on the same connection (#t still there) */
	put("ms/g.sql", "create table #t (x int)\nselect top 3000000 a.object_id from sys.all_objects a, sys.all_objects b, sys.all_objects c\nselect count(*) n from #t\n", 0600);
	CHECK(!core_edit_file(&e, "ms/g.sql", 0));
	keys_visual(&e, 'V', 0);
	CHECK(sql_key(&e, KEY_F5) == 1 && strstr(until("Completion time"), "Completion"));
	keys_feed(&e, KEY_ESC, 0);
	core_goto(&e, 1, 0);
	keys_visual(&e, 'V', 1);
	CHECK(sql_key(&e, KEY_F5) == 1);
	keys_feed(&e, KEY_ESC, 0);
	for (int i = 0; i < 20; i++) loop_once(10);
	CHECK(sql_key(&e, KEY_BREAK) == 1 && sql_key(&e, KEY_F5) == 1 && strstr(e.msg, "not answered the cancel"));
	core_goto(&e, 2, 0);
	keys_visual(&e, 'V', 2);
	CHECK(f5_once_idle());
	keys_feed(&e, KEY_ESC, 0);
	CHECK(strstr(until("Completion time"), one("n", "0")));
	/* Alt+Break while logging in drops the connection; F5 then logs in again */
	CHECK(!core_edit_file(&e, "ms/c.sql", 0) && !sql_connect(&e, "ms") && sql_key(&e, KEY_F5) == 1);
	CHECK(sql_key(&e, KEY_BREAK) == 1);
	CHECK(sql_key(&e, KEY_F5) == 1 && strstr(until("Completion time"), "three"));
	/* a cancelled run sends none of its later batches */
	put("ms/o.sql", "select top 3000000 a.object_id from sys.all_objects a, sys.all_objects b, sys.all_objects c\ngo\nselect 77 as late\n", 0600);
	CHECK(!core_edit_file(&e, "ms/o.sql", 0) && sql_key(&e, KEY_F5) == 1);
	for (int i = 0; i < 20; i++) loop_once(10);
	CHECK(sql_key(&e, KEY_F5) == 1 && strstr(e.msg, "a query is running"));   /* a second F5 waits for the first run */
	/* Ctrl-C cancels as Alt+Break; while that cancel waits, and with no
	   run, it is Vim's */
	CHECK(sql_key(&e, KEY_CTRL_C) == 1 && sql_key(&e, KEY_CTRL_C) == 0);
	for (int i = 0; i < 100; i++) loop_once(10);
	CHECK(!strstr(results(), "late") && strstr(results(), "Query was cancelled by user.\n") && sql_key(&e, KEY_CTRL_C) == 0);
	/* the cancel ends with its answer: the next run sends all its batches */
	CHECK(!text_delete(e.buf->text, 0, text_len(e.buf->text)) && !text_insert(e.buf->text, 0, "select 1 as a\ngo\nselect 2 as b\ngo\nselect 3 as c\n", 48));
	CHECK(f5_once_idle() && strstr(until("Completion time"), one("c", "3")));
	/* Postgres: F5 waits for the cancel's own connection to close */
	put("pg/h.sql", "select g from generate_series(1, 20000000) g\n", 0600);
	CHECK(!core_edit_file(&e, "pg/h.sql", 0) && sql_key(&e, KEY_F5) == 1);
	for (int i = 0; i < 30; i++) loop_once(10);
	CHECK(sql_key(&e, KEY_BREAK) == 1 && !text_delete(e.buf->text, 0, text_len(e.buf->text)) && !text_insert(e.buf->text, 0, "select 7 as seven\n", 18));
	CHECK(f5_once_idle() && strstr(until("Completion time"), one("seven", "7")));
	/* a connection the server ends: its line, and the next F5 logs in again */
	put("pg/i.sql", "select pg_terminate_backend(pg_backend_pid())\n", 0600);
	CHECK(!core_edit_file(&e, "pg/i.sql", 0) && sql_key(&e, KEY_F5) == 1);
	until("terminat");
	for (int i = 0; i < 50; i++) loop_once(10);
	CHECK(!text_delete(e.buf->text, 0, text_len(e.buf->text)) && !text_insert(e.buf->text, 0, "select 5 as five\n", 17));
	CHECK(sql_key(&e, KEY_F5) == 1 && strstr(until("1 row)"), one("five", "5")));
	/* the connection cut in a run: the batches that finished, GO's times
	   counted; in K's query, or between runs, none is said */
	put("ms/cut.sql", "select 1 as a\ngo 2\nwaitfor delay '0:0:20'\ngo 2\nselect 3 as c\n", 0600);
	CHECK(!core_edit_file(&e, "ms/cut.sql", 0) && sql_key(&e, KEY_F5) == 1);
	for (int i = 0; i < 100; i++) loop_once(10);
	cut(1433);
	CHECK(strstr(until("undone"), "\n2 of 5 batches finished. Batch 3 may or may not have been carried out. Anything not committed is undone.\n") && !strstr(res, "\xe2\x94\x82 c\n"));
	CHECK(!text_delete(e.buf->text, 0, text_len(e.buf->text)) && !text_insert(e.buf->text, 0, "select 1 from sys.objects\n", 26) && (core_goto(&e, 0, 15), sql_key(&e, 'K') == 1) && until("Completion time") && sql_key(&e, 'K') == 1);
	cut(1433);
	for (int i = 0; i < 50; i++) loop_once(10);
	CHECK(strstr(results(), "closed the connection") && !strstr(res, "undone"));
	CHECK(sql_key(&e, KEY_F5) == 1 && until("Completion time"));
	cut(1433);
	for (int i = 0; i < 50; i++) loop_once(10);
	CHECK(!strstr(results(), "undone"));
	/* and when Davy closes it: :Disconnect or :Connect in a run is no success */
	for (int i = 0; i < 2; i++) {
		put("ms/cut2.sql", "waitfor delay '0:0:20'\n", 0600);
		CHECK(!core_edit_file(&e, "ms/cut2.sql", 1) && !sql_connect(&e, "ms") && sql_key(&e, KEY_F5) == 1);
		for (int k = 0; k < 100; k++) loop_once(10);
		CHECK(!(i ? sql_connect(&e, "pg") : sql_disconnect(&e)) && strstr(results(), "\n0 of 1 batch finished. Batch 1 may ") && strstr(e.wins->next->buf->status, "completed with errors"));
	}
	/* GO 0 runs its batch no time (sqlcmd) */
	put("ms/j.sql", "select 9 as nine\ngo 0\nselect 8 as eight\n", 0600);
	CHECK(!core_edit_file(&e, "ms/j.sql", 0) && sql_key(&e, KEY_F5) == 1 && strstr(until("Completion time"), "eight") && !strstr(res, "nine"));
	/* a v selection ends on its last character whole */
	put("ms/k.sql", "select N'caf\xc3\xa9' as x\n", 0600);
	CHECK(!core_edit_file(&e, "ms/k.sql", 0));
	keys_visual(&e, 'v', 0);
	core_goto(&e, 0, 12);
	CHECK(sql_key(&e, KEY_F5) == 1);
	keys_feed(&e, KEY_ESC, 0);
	CHECK(strstr(until("Completion time"), "Unclosed quotation mark after the character string 'caf\xc3\xa9'"));
	/* only what the buffer shows is sent: not a Ctrl-V block's whole lines,
	   not a batch cut at a NUL or with a byte that is not UTF-8 (U+FFFD is) */
	put("ms/kb.sql", "select 1 as a\n -- \xef\xbf\xbd\n, 2 as b\n", 0600);
	CHECK(!core_edit_file(&e, "ms/kb.sql", 0));
	keys_visual(&e, 22, 0);
	CHECK(sql_key(&e, KEY_F5) == 1 && strstr(e.msg, "not a Ctrl-V block"));
	keys_feed(&e, KEY_ESC, 0);
	static const struct { size_t n; const char *s, *line; } bad[] = {   /* and what Neovim's UTF-8 takes: overlong, a surrogate, past U+10FFFF */
		{ 1, "\0", "byte 00" }, { 1, "\xe9", "byte E9" }, { 2, "\xc0\xa7", "byte C0" }, { 2, "\xc0\x80", "byte C0" }, { 3, "\xe0\x80\xaf", "byte E0" },
		{ 3, "\xed\xa0\x80", "byte ED" }, { 3, "\xed\xbf\xbf", "byte ED" }, { 4, "\xf0\x8f\xbf\xbf", "byte F0" }, { 4, "\xf4\x90\x80\x80", "byte F4" },
	};
	for (size_t i = 0; i < 2 * sizeof bad / sizeof *bad; i++) {   /* the whole buffer, then line 2 selected */
		size_t k = i / 2;
		CHECK(!text_insert(e.buf->text, 14, bad[k].s, bad[k].n));
		core_goto(&e, 1, 0);
		if (i % 2) keys_visual(&e, 'V', 1);
		CHECK(sql_key(&e, KEY_F5) == 1 && strstr(e.msg, "line 2 has the ") && strstr(e.msg, bad[k].line));
		keys_feed(&e, KEY_ESC, 0);
		CHECK(!text_delete(e.buf->text, 14, bad[k].n));
	}
	CHECK(!text_insert(e.buf->text, 14, "\xe9", 1) && !sql_connect(&e, "pg") && sql_key(&e, KEY_F5) == 1 && strstr(e.msg, "byte E9"));
	CHECK(!text_delete(e.buf->text, 14, 1) && !sql_connect(&e, "ms"));
	CHECK(sql_key(&e, KEY_F5) == 1 && strstr(until("Completion time"), "\xe2\x94\x82 a \xe2\x94\x82 b\n"));
	/* from the results, whatever is selected there, the whole query again */
	CHECK(!core_win_goto(&e, 'j', 1) && e.buf->nonumber);
	keys_visual(&e, 22, 0);
	CHECK(sql_key(&e, KEY_F5) == 1 && !strstr(e.msg, "Ctrl-V") && strstr(until("Completion time"), "\xe2\x94\x82 a \xe2\x94\x82 b\n"));
	keys_feed(&e, KEY_ESC, 0);
	CHECK(!core_win_goto(&e, 'k', 1) && !sql_disconnect(&e));
	/* the server's own copy of the batch is the buffer, byte for byte */
	static const char *const sent[][2] = {
		{ "ms/sent.sql", "select text from sys.dm_exec_requests cross apply sys.dm_exec_sql_text(sql_handle) where session_id = @@spid\n/*\t\\t \xc3\xa9 e\xcc\x81 \xf0\x9f\x90\xb8 \xef\xbf\xbd \xed\x9f\xbf \xee\x80\x80 \xf4\x8f\xbf\xbf \xe0\xa0\x80 \x7f\x01 */  \n" },
		{ "pg/sent.sql", "select current_query()\n/*\t\\t \xc3\xa9 e\xcc\x81 \xf0\x9f\x90\xb8 \xef\xbf\xbd \xed\x9f\xbf \xee\x80\x80 \xf4\x8f\xbf\xbf \xe0\xa0\x80 \x7f\x01 */  \n" },
	};
	for (int i = 0; i < 2; i++) {
		CHECK(strstr(f5(sent[i][0], sent[i][1]), "Completion") && enter_at("\n1 \xe2\x94\x82 select", 1) == 0);
		core_goto(&e, e.win->line, 5);
		CHECK(sql_key(&e, KEY_ENTER) == 1 && !strncmp(text_of(e.buf), sent[i][1], strlen(sent[i][1])) && !core_close(&e, 1) && !core_win_goto(&e, 'k', 1) && !sql_disconnect(&e));
	}
	/* the folders: the longest dir line, ~, a folder with spaces, /ms not holding /msx */
	put("ms/deep/l.sql", "select version() v\n", 0600);
	CHECK(!core_edit_file(&e, "ms/deep/l.sql", 0) && sql_key(&e, KEY_F5) == 1 && strstr(until("Completion time"), "PostgreSQL"));
	put("a b/m.sql", "select @@version v\n", 0600);
	CHECK(!core_edit_file(&e, "a b/m.sql", 0) && sql_key(&e, KEY_F5) == 1 && strstr(until("Completion time"), "Microsoft SQL Server"));
	put("msx/n.sql", "select 1\n", 0600);
	CHECK(!core_edit_file(&e, "msx/n.sql", 0) && sql_key(&e, KEY_F5) == 1 && strstr(e.msg, "no connection for this folder"));
	/* a wrong port, no password, an IPv6 address */
	CHECK(sql_connect(&e, "bad") && strstr(e.msg, "port in 127.0.0.1:99999") && sql_connect(&e, "letters") && strstr(e.msg, "port in 127.0.0.1:1433x"));
	/* no pass=: asked for on the message line, a dot for each character,
	   kept for this run; Esc drops the answer; a failed login forgets it */
	CHECK(!sql_connect(&e, "nopass") && strstr(e.msg, "Password for sa on nopass (kept for this run only, never written) "));
	typed("x");
	CHECK(strstr(e.msg, "written) \xe2\x80\xa2") && (keys_input(&e, KEY_ESC, 0), !*e.msg) && !sql_status(&e, e.buf) && !sql_connect(&e, "nopass"));
	typed("wr"), keys_input(&e, 0xf6, 0), typed("ng");   /* keys come as code points */
	CHECK(strstr(e.msg, "written) \xe2\x80\xa2\xe2\x80\xa2\xe2\x80\xa2\xe2\x80\xa2\xe2\x80\xa2") && !strstr(e.msg, "\xe2\x80\xa2\xe2\x80\xa2\xe2\x80\xa2\xe2\x80\xa2\xe2\x80\xa2\xe2\x80\xa2") && !strstr(e.msg, "wr\xc3\xb6ng") && !strstr(e.msg, "ng"));   /* a dot a character, BS takes one */
	keys_input(&e, KEY_BS, 0);
	CHECK(!strstr(e.msg, "\xe2\x80\xa2\xe2\x80\xa2\xe2\x80\xa2\xe2\x80\xa2\xe2\x80\xa2"));
	typed("x\r");
	CHECK(!strcmp(sql_status(&e, e.buf), "nopass") && sql_key(&e, KEY_F5) == 1 && strstr(until("pass= on its line"), "Login failed") && !sql_connect(&e, "nopass") && strstr(e.msg, "Password for sa on nopass"));
	typed(sa), typed("\r");
	CHECK(!strstr(e.msg, sa) && sql_key(&e, KEY_F5) == 1 && strstr(until("Completion time"), "1 \xe2\x94\x82") && !sql_disconnect(&e));
	CHECK(!sql_connect(&e, "nopass") && !strcmp(sql_status(&e, e.buf), "nopass"));   /* kept: not asked again */
	/* kept under the line's name, matched whole: nopa (nopass's start) asked
	   for; Ctrl-C drops the prompt; more than its 256 bytes typed and taken
	   back; nopa/master's answer kept for nopa */
	CHECK(!sql_connect(&e, "nopa/master") && strstr(e.msg, "Password for sa on nopa/master") && (keys_input(&e, KEY_CTRL_C, 0), !*e.msg) && !sql_connect(&e, "nopa/master"));
	for (int i = 0; i < 300; i++) keys_input(&e, 'x', 0);
	for (int i = 0; i < 300; i++) keys_input(&e, KEY_BS, 0);
	CHECK(!strstr(e.msg, "\xe2\x80\xa2"));
	typed(sa), typed("\r");
	CHECK(!strcmp(sql_status(&e, e.buf), "nopa/master") && !sql_connect(&e, "nopa") && !strcmp(sql_status(&e, e.buf), "nopa"));
	/* a typed password is not the file's: its mode no matter */
	CHECK(!chmod(conf, 0644) && !sql_connect(&e, "nopass") && !strcmp(sql_status(&e, e.buf), "nopass") && sql_key(&e, KEY_F5) == 1 && strstr(until("Completion time"), "1 \xe2\x94\x82") && !sql_disconnect(&e) && !chmod(conf, 0600));
	CHECK(!sql_connect(&e, "v6") && strstr(e.msg, "(::1)"));
	/* pass= takes the rest of the line: a password with spaces, on a CRLF line */
	CHECK(strstr(f5("ms/sp.sql", "if suser_id('hsp') is null create login hsp with password = 'Ho meros 1 x', check_policy = off\n"), "Completion"));
	CHECK(!sql_disconnect(&e));
	put("ms/sq.sql", "select suser_name() as who\n", 0600);
	CHECK(!core_edit_file(&e, "ms/sq.sql", 0) && !sql_connect(&e, "sp") && sql_key(&e, KEY_F5) == 1 && !strncmp(until("Completion time"), one("who", "hsp"), strlen(one("who", "hsp"))));
	/* a name holding pass=, a tab before pass=, the first pass= wins, trailing spaces kept */
	CHECK(strstr(f5("ms/sp2.sql", "if suser_id('hpw') is null create login hpw with password = 'Ho pass=1  ', check_policy = off\n"), "Completion"));
	CHECK(!sql_disconnect(&e));
	CHECK(!core_edit_file(&e, "ms/sq.sql", 0) && !sql_connect(&e, "bypass=x") && sql_key(&e, KEY_F5) == 1 && !strncmp(until("Completion time"), one("who", "hpw"), strlen(one("who", "hpw"))));
	/* without trust the server's own certificate is refused */
	CHECK(!core_edit_file(&e, "ms/sq.sql", 0) && !sql_connect(&e, "notrust") && sql_key(&e, KEY_F5) == 1 && strstr(until("add trust"), "certificate verify failed") && strstr(until("add trust"), "add trust to its line"));
	/* SPC r from the results: closed, the cursor back in the query */
	CHECK(!core_edit_file(&e, "ms/a.sql", 0) && sql_key(&e, KEY_F5) == 1 && until("Completion time"));
	core_win_goto(&e, 'w', 2);
	CHECK(e.buf->nomodifiable && !sql_results(&e) && nwins() == 1 && e.buf->path && strstr(e.buf->path, "a.sql"));
	/* F5 from the results runs their query */
	CHECK(!sql_results(&e) && !core_win_goto(&e, 'w', 2) && sql_key(&e, KEY_F5) == 1 && strstr(until("Completion time"), one("two", "2")));
	core_win_goto(&e, 'w', 1);
	/* no room for the split: F5 says so and runs nothing, and the next F5 runs */
	CHECK(!core_only(&e));
	for (int i = 0; i < 30 && !core_split(&e, 0, 0); i++);
	e.msg[0] = 0;
	CHECK(sql_key(&e, KEY_F5) == 1 && e.msg[0] && !strstr(e.msg, "running"));
	CHECK(!core_only(&e) && sql_key(&e, KEY_F5) == 1 && strstr(until("Completion time"), one("two", "2")));
	/* :Disconnect ends the session (its temp table goes); F5 logs in again */
	put("ms/p.sql", "create table #d (x int)\n", 0600);
	CHECK(!core_edit_file(&e, "ms/p.sql", 0) && sql_key(&e, KEY_F5) == 1 && until("Completion time"));
	CHECK(!sql_disconnect(&e) && strstr(e.msg, "disconnected from ms") && sql_disconnect(&e) && strstr(e.msg, "not connected"));
	CHECK(!text_delete(e.buf->text, 0, text_len(e.buf->text)) && !text_insert(e.buf->text, 0, "select * from #d\n", 17));
	CHECK(sql_key(&e, KEY_F5) == 1 && strstr(until("Completion time"), "Invalid object name '#d'"));
	/* an open transaction (step 6, Davy 2026-12-06): TRAN on the status
	   line, :Disconnect refused until COMMIT or ROLLBACK (SSMS asks before
	   it goes; Vim's E37 refuses) */
	CHECK(!text_delete(e.buf->text, 0, text_len(e.buf->text)) && !text_insert(e.buf->text, 0, "begin tran\n", 11));
	CHECK(sql_key(&e, KEY_F5) == 1 && until("Completion time") && !strcmp(sql_status(&e, e.buf), "ms \xe2\x9c\x93 TRAN") && strstr(screen(), " ms \xe2\x9c\x93 TRAN "));
	CHECK(sql_disconnect(&e) && strstr(e.msg, "transaction is open") && !strcmp(sql_status(&e, e.buf), "ms \xe2\x9c\x93 TRAN"));
	CHECK(sql_connect(&e, "ms") && strstr(e.msg, "transaction is open") && sql_connect(&e, "cs") && !strcmp(sql_status(&e, e.buf), "ms \xe2\x9c\x93 TRAN"));   /* :Connect keeps it too */
	CHECK(!core_only(&e) && core_close(&e, 0) && !e.quit && strstr(e.msg, "p.sql\" holds an open transaction"));   /* :q keeps it */
	CHECK(!core_edit_file(&e, "ms/a.sql", 0) && core_close(&e, 0) && !e.quit && strstr(e.msg, "p.sql\" holds an open transaction") && !core_edit_file(&e, "ms/p.sql", 0));   /* hidden too */
	CHECK(!core_close(&e, 1) && e.quit);   /* :q! goes; the server rolls it back */
	e.quit = 0;
	CHECK(!text_delete(e.buf->text, 0, text_len(e.buf->text)) && !text_insert(e.buf->text, 0, "rollback\n", 9));
	CHECK(sql_key(&e, KEY_F5) == 1 && until("Completion time") && !strcmp(sql_status(&e, e.buf), "ms \xe2\x9c\x93") && !sql_disconnect(&e));
	/* K: the object under the cursor described (SSMS's Alt+F1, sp_help):
	   the lexer's name (tsql.h) with its schema, brackets and a closer
	   doubled, master..t; up to its last part (h of h.*); none in a
	   comment; a quote in it doubled */
	CHECK(strstr(f5("ms/hk.sql", "drop table if exists [hk' t], [hk a]]b_\xc3\xa9$]; create table [hk' t] (id int primary key, nm varchar(9) null); create table [hk a]]b_\xc3\xa9$] (x int)\n"
		"select h.* from dbo.[hk' t] h -- hkx\nselect x from master..[hk a]]b_\xc3\xa9$]\nGO\n  dbo.[hk' t]\n"), "Completion"));
	core_goto(&e, 1, 16);
	CHECK(sql_key(&e, 'K') == 1 && strstr(until("Completion time"), "Column_name") && strstr(res, "hk' t") && strstr(res, "varchar") && strstr(res, "index_name") && !strstr(res, "Msg "));
	core_goto(&e, 2, 14);
	CHECK(sql_key(&e, 'K') == 1 && strstr(until("Completion time"), "Column_name") && strstr(res, "hk a]b_\xc3\xa9$") && !strstr(res, "Msg "));
	core_goto(&e, 1, 7);   /* not an object: the server's word; Enter: it is sp_help's line */
	CHECK(sql_key(&e, 'K') == 1 && strstr(until("Completion time"), "The object 'h' does not") && enter_at("Msg 15009", 0) == 1 && strstr(e.msg, "procedure") && !core_win_goto(&e, 'w', 1));
	core_goto(&e, 1, 34);
	CHECK(sql_key(&e, 'K') == 1 && strstr(e.msg, "name under the cursor"));
	core_goto(&e, 1, 6);
	CHECK(sql_key(&e, 'K') == 1 && strstr(e.msg, "name under the cursor"));
	typed("rK");   /* a K typed is text: after r, in Insert mode */
	CHECK(strstr(text_of(e.buf), "selectKh.*"));
	typed("iK\x1b");
	CHECK(strstr(text_of(e.buf), "selectKKh.*"));
	typed("uu");
	core_goto(&e, 4, 0), keys_visual(&e, 'V', 4);   /* the selection, without its blanks and V's line break */
	CHECK(sql_key(&e, 'K') == 1 && strstr(until("Completion time"), "Column_name") && strstr(res, "hk' t") && !strstr(res, "Msg "));
	keys_feed(&e, KEY_ESC, 0);
	core_goto(&e, 1, 16);   /* while F5 runs: refused; after SPC l: no plan */
	CHECK(sql_key(&e, KEY_F5) == 1 && sql_key(&e, 'K') == 1 && strstr(e.msg, "a query is running") && until("Completion time"));
	CHECK(!sql_plan(&e, 0) && strstr(until("Completion time"), "Query 1:") && sql_key(&e, 'K') == 1 && strstr(until("Completion time"), "Column_name") && !strstr(res, "Query 1:"));
	/* its name is sent as shown too, or not at all: C0 A7 is no quote */
	CHECK(!text_insert(e.buf->text, 0, "select 1\nselect 1 from [h\xc0\xa7;--]\n\n\n\n", 35));
	core_goto(&e, 1, 16);
	CHECK(sql_key(&e, 'K') == 1 && strstr(e.msg, "line 2 has the byte C0"));
	CHECK((*e.msg = 0, sql_def(&e)) == 1 && strstr(e.msg, "line 2 has the byte C0"));
	CHECK(!text_delete(e.buf->text, 9, 26) && sql_key(&e, KEY_F5) == 1 && strstr(until("(No column name)"), "(No column name)") && until("Completion time") && !sql_disconnect(&e));   /* F5 is F5 again */
	/* gd: a procedure's or view's definition from the server in a .sql
	   buffer of its own beside the query, named for it, on the query's
	   connection: CREATE OR ALTER (SSMS's Modify) */
	put("ms/gd.sql", "exec master..sp_executesql N'drop procedure if exists dbo.hkp'\nuse tempdb\ngo\ndrop procedure if exists dbo.hkp, [hk/q]\ngo\n-- the proc\nCREATE procedure dbo.hkp as select 1 as one\ngo\nexec dbo.[hkp]\ngo\ncreate procedure [hk/q] as select 2\n", 0600);
	CHECK(!core_edit_file(&e, "ms/gd.sql", 0) && !sql_connect(&e, "ms") && sql_key(&e, KEY_F5) == 1 && strstr(until("Completion time"), "Completion"));   /* the session in tempdb, its line's database master */
	Buf *gq = e.buf;
	core_goto(&e, 8, 6);
	*e.msg = 0, typed("gd");   /* the key, through lsp_go */
	for (int i = 0; i < 300 && !*e.msg; i++) loop_once(10);
	CHECK(e.buf != gq && strstr(e.buf->path, "ms/dbo.hkp.sql") && !strcmp(text_of(e.buf), "USE [tempdb]\nGO\n-- the proc\nCREATE OR ALTER procedure dbo.hkp as select 1 as one\n") && strstr(e.msg, "dbo.[hkp] from ms") && !strncmp(sql_status(&e, e.buf), "ms", 2) && strstr(results(), "Completion time") && !strstr(res, "the proc"));   /* the results as they were */
	CHECK(sql_key(&e, KEY_F5) == 1 && strstr(until("Completion time"), "Completion") && !strstr(res, "Msg ") && !sql_disconnect(&e));   /* it runs: in tempdb */
	CHECK(strstr(f5("ms/gdw.sql", "select case when object_id('master.dbo.hkp') is null and object_id('tempdb.dbo.hkp') is not null then 'tempdb' else 'wrong' end as w\n"), one("w", "tempdb")) && !sql_disconnect(&e));
	CHECK(!core_buf_goto(&e, gq->nr));
	*e.msg = 0, typed("\x1d");   /* CTRL-]: the same */
	for (int i = 0; i < 300 && !*e.msg; i++) loop_once(10);
	CHECK(strstr(e.buf->path, "ms/dbo.hkp.sql") && strstr(e.msg, "there already"));
	CHECK(!core_buf_goto(&e, gq->nr) && (core_goto(&e, 8, 0), *e.msg = 0, sql_def(&e) == 1));   /* exec: no object */
	for (int i = 0; i < 300 && !*e.msg; i++) loop_once(10);
	CHECK(e.buf == gq && strstr(e.msg, "no definition of exec on ms"));
	put("ms/hk_q.sql", "mine\n", 0600);   /* a file there: opened as it is; / is no folder */
	CHECK((core_goto(&e, 10, 18), *e.msg = 0, sql_def(&e) == 1));
	for (int i = 0; i < 300 && !*e.msg; i++) loop_once(10);
	CHECK(strstr(e.buf->path, "ms/hk_q.sql") && !strcmp(text_of(e.buf), "mine\n") && strstr(e.msg, "there already") && !core_buf_goto(&e, gq->nr));
	core_goto(&e, 5, 5);   /* a comment */
	CHECK(sql_def(&e) == 1 && strstr(e.msg, "gd opens the definition of the name under the cursor") && !sql_disconnect(&e));
	/* a name outside the code page (N''; the server keeps OR ALTER as blanks); PostgreSQL's from a buffer in SQL Server's folder: checked in its dialect */
	CHECK(strstr(f5("ms/gdu.sql", "use tempdb\ngo\ncreate or alter procedure dbo.[hk\xcf\x80] as select 3\ngo\nexec dbo.[hk\xcf\x80]\n"), "Completion") && (core_goto(&e, 4, 6), *e.msg = 0, sql_def(&e) == 1));
	for (int i = 0; i < 300 && !*e.msg; i++) loop_once(10);
	CHECK(strstr(e.buf->path, "ms/dbo.hk\xcf\x80.sql") && strstr(text_of(e.buf), "USE [tempdb]\nGO\ncreate OR ALTER   procedure dbo.[hk\xcf\x80]") && !core_edit_file(&e, "ms/gdu.sql", 0) && !sql_disconnect(&e));
	put("ms/pgq.sql", "select 1 from public.hkv\n", 0600);
	CHECK(!core_edit_file(&e, "ms/pgq.sql", 0) && !sql_connect(&e, "pg") && (core_goto(&e, 0, 15), *e.msg = 0, sql_def(&e) == 1));
	for (int i = 0; i < 300 && !*e.msg; i++) loop_once(10);
	int nd = -1;
	for (int i = 0; i < 100; i++) loop_once(10);
	CHECK(strstr(e.buf->path, "ms/public.hkv.sql") && !strncmp(sql_status(&e, e.buf), "pg", 2) && (lsp_diags(e.buf->lsp, &nd), nd > 0) && !core_edit_file(&e, "ms/pgq.sql", 0) && !sql_disconnect(&e));   /* checked again once its dialect is known: none without it */
	put("ms/hk.txt", "hkx\n", 0600);   /* elsewhere K is not ours */
	CHECK(!core_edit_file(&e, "ms/hk.txt", 0) && !sql_key(&e, 'K') && !sql_def(&e));
	typed("gd");   /* the language server's, as before */
	CHECK(strstr(e.msg, "textDocument/definition"));
	/* F5 on a server that cannot be opened says why */
	CHECK(!core_edit_file(&e, "ms/a.sql", 0) && !sql_connect(&e, "nohost") && sql_key(&e, KEY_F5) == 1 && strstr(until("Check the host"), "nohost.invalid") && strstr(until("Check the host"), "Check the host on its line"));
	CHECK(!strncmp(e.wins->next->buf->status, "\xe2\x9c\x97 Query completed with errors", 31));
	CHECK(!sql_connect(&e, "badpw") && sql_key(&e, KEY_F5) == 1 && strstr(until("pass= on its line"), "Login failed"));
	CHECK(!strncmp(e.wins->next->buf->status, "\xe2\x9c\x97 Query completed with errors", 31));
	/* the catalog (completion's): read when a session on the connection
	   logs in, on a connection of its own, closed once read; the columns
	   in their order, names with a tab or a backslash whole; one per connection,
	   kept; :Connect drops it; a failed read is tried
	   at the next login; only .sql buffers; never a message */
#define PCAT "public.hcat.k public.hcat.b public.hcat.v w public.hcat.t\tab public.hcat.a\\b "
#define HCAT "dbo.hcat.k dbo.hcat.b dbo.hcat.v w dbo.hcat.t\tab dbo.hcat.a\\b "
	char cat[256];
	const char *users = "select count(*) n from sys.dm_exec_sessions where is_user_process = 1 and program_name <> 'SQLServerCEIP'\n";   /* the server's own telemetry comes and goes */
	CHECK(strstr(f5("ms/q.sql", "drop table if exists hca\ncreate table hca (y int)\ndrop table if exists hcb\ncreate table hcb (y int)\ndrop table if exists hcat\ncreate table hcat (k int, b int, [v w] nvarchar(9), [t\tab] int, [a\\b] int)\n"), "Completion"));
	CHECK(catalog(HCAT));
	for (int i = 0; i < 50; i++) loop_once(10);
	int n = number(users), same = 0;
	CHECK(strstr(f5("ms/v.sql", "drop table if exists hcat3\n"), "Completion"));
	for (int i = 0; i < 100; i++) loop_once(10);
	for (int i = 0; i < 100 && !same; i++) same = number(users) == n;
	CHECK(same);
	/* another buffer's login reads nothing, once per connection: a column that no word told of stays unseen */
	CHECK(strstr(f5("ms/v.sql", "exec('al' + 'ter table hcat add z int')\n"), "Completion") && !strstr(res, "Msg"));
	CHECK(strstr(f5("ms/r0.sql", "select 1 as one\n"), "Completion"));
	for (int i = 0; i < 100; i++) loop_once(10);
	CHECK(!core_edit_file(&e, "ms/q.sql", 0) && catalog(HCAT) && strstr(f5("ms/r1.sql", "exec('al' + 'ter table hcat drop column z')\n"), "Completion") && !strstr(res, "Msg") && !core_edit_file(&e, "ms/q.sql", 0));
	/* the count is the table's alone (hca before it, hcb after it), a whole name, never empty */
	CHECK(sql_catalog(&e, e.buf, "", "hca", hcat, cat) == 2 && sql_catalog(&e, e.buf, "", "hcb", hcat, cat) == 2 && !sql_catalog(&e, e.buf, "", "", hcat, cat) && !sql_catalog(&e, e.buf, "", "hc", hcat, cat));
	CHECK(sql_catalog(&e, e.buf, "", NULL, htab, (*cat = 0, cat)) > 0 && !strcmp(cat, "dbo.hcat "));   /* the tables, once each */
	/* another buffer's ALTER, in a transaction: read again only once it is
	   committed, and never without names meanwhile (Davy, 2026-12-23) */
	CHECK(strstr(f5("ms/r.sql", "begin tran\nalter table hcat add z int\n"), "Completion"));
	for (int i = 0; i < 100; i++) loop_once(10);
	CHECK(catalog(HCAT) && strstr(f5("ms/r.sql", "commit\n"), "Completion") && sql_catalog(&e, e.buf, "", "hcat", hcat, (*cat = 0, cat)) >= 5 && catalog(HCAT "dbo.hcat.z "));
	/* sp_rename and SELECT INTO change names too */
	CHECK(strstr(f5("ms/r.sql", "exec sp_rename 'hcat.z', 'zz', 'COLUMN'\n"), "Completion") && catalog(HCAT "dbo.hcat.zz "));
	CHECK(strstr(f5("ms/r.sql", "drop table if exists hold exec sp_rename 'hcat', 'hold'\n"), "Completion") && catalog(""));
	CHECK(strstr(f5("ms/r.sql", "select k, b into hcat from hold\n"), "Completion") && catalog("dbo.hcat.k dbo.hcat.b "));
	CHECK(strstr(f5("ms/r.sql", "drop table hcat exec sp_rename 'hold', 'hcat' exec sp_rename 'hcat.zz', 'z', 'COLUMN'\n"), "Completion") && catalog(HCAT "dbo.hcat.z "));
	CHECK(!core_edit_file(&e, "ms/a.sql", 0) && !sql_connect(&e, "ms") && sql_catalog(&e, e.buf, "", "hcat", hcat, (*cat = 0, cat)) <= 0 && !*cat);
	CHECK(!core_edit_file(&e, "ms/q.sql", 0) && sql_catalog(&e, e.buf, "", "hcat", hcat, cat) <= 0);
	CHECK(!core_edit_file(&e, "ms/a.sql", 0) && sql_key(&e, KEY_F5) == 1 && until("Completion time") && catalog(HCAT "dbo.hcat.z "));
	snprintf(f, sizeof f, "drop table if exists hcat; create table hcat (k int, b int, \"v w\" text, \"t\tab\" int, \"a\\b\" int);"
		" do $$ begin create role hlim login; exception when duplicate_object then null; end $$;"
		" alter role hlim password '%s' connection limit 1; alter role hlim reset statement_timeout; grant select on hcat to hlim\n", pg);
	CHECK(strstr(f5("pg/s.sql", f), "Completion") && catalog(PCAT));
	CHECK(sql_catalog(&e, e.buf, "", NULL, htab, (*cat = 0, cat)) > 0 && !strcmp(cat, "public.hcat "));
	/* the ALTER of a transaction, which Postgres lets nobody wait for: read at the COMMIT's run */
	CHECK(strstr(f5("pg/s.sql", "begin; alter table hcat add z int\n"), "Completion"));
	for (long long t = loop_now(); loop_now() - t < 1000000000;) loop_once(10);
	CHECK(catalog(PCAT) && strstr(f5("pg/s.sql", "commit\n"), "Completion") && catalog(PCAT "public.hcat.z "));
	CHECK(strstr(f5("pg/s.sql", "alter table hcat drop z\n"), "Completion") && catalog(PCAT));
	CHECK(!core_edit_file(&e, "ms/q.sql", 0) && sql_catalog(&e, e.buf, "", "hcat", hcat, (*cat = 0, cat)) > 0 && !strcmp(cat, HCAT "dbo.hcat.z "));
	put("pg/t.sql", "select 1 as one\n", 0600);
	CHECK(!core_edit_file(&e, "pg/t.sql", 0) && !sql_connect(&e, "lim") && sql_key(&e, KEY_F5) == 1 && until("Completion time"));
	for (int i = 0; i < 100; i++) loop_once(10);
	CHECK(!sql_catalog(&e, e.buf, "", "hcat", hcat, cat));   /* its one connection is the session's */
	CHECK(strstr(f5("pg/u.sql", "alter role hlim connection limit 2\n"), "Completion"));
	CHECK(!core_edit_file(&e, "pg/t.sql", 0) && !sql_disconnect(&e) && sql_key(&e, KEY_F5) == 1 && until("Completion time"));
	CHECK(catalog(PCAT));
	/* read again in vain, no connection left or its query timed out: the names stay */
	CHECK(strstr(f5("pg/t.sql", "create temp table if not exists hx (i int)\n"), "Completion") && catalog(PCAT));
	for (int k = 0; k < 2; k++) {
		CHECK(strstr(f5(k ? "pg/u1.sql" : "pg/u0.sql", k ? "alter role hlim connection limit 2; alter role hlim set statement_timeout = 1\n" : "alter role hlim connection limit 1\n"), "Completion"));
		CHECK(!core_edit_file(&e, "pg/t.sql", 0) && sql_key(&e, KEY_F5) == 1 && until("Completion time"));
		for (int i = 0; i < 100; i++) loop_once(10);
		CHECK(catalog(PCAT));
	}
	/* and are read at the next login, as that read failed */
	CHECK(strstr(f5("pg/u2.sql", "alter role hlim reset statement_timeout; alter table hcat add z int\n"), "Completion"));
	CHECK(!core_edit_file(&e, "pg/t.sql", 0) && catalog(PCAT) && !sql_disconnect(&e) && strstr(f5("pg/t.sql", "select 1 as one\n"), "Completion") && catalog(PCAT "public.hcat.z "));

	CHECK(strstr(f5("ms/w.sql", "if db_id('hcs') is null create database hcs collate Latin1_General_CS_AS\n"), "Completion"));
	CHECK(strstr(f5("ms/x.sql", "drop table if exists hcs.dbo.hcat\ncreate table hcs.dbo.hcat (K int)\n"), "Completion"));
	/* the same name in a second schema: each table its own, both found */
	CHECK(strstr(f5("ms/x2.sql", "use hcs\nif schema_id('hz') is null exec('create schema hz')\ndrop table if exists hz.hcat\ncreate table hz.hcat (Q int)\n"), "Completion") && !sql_disconnect(&e));
	put("ms/xc.sql", "select 1 as one\n", 0600);
	CHECK(!core_edit_file(&e, "ms/xc.sql", 0) && !sql_connect(&e, "cs") && sql_key(&e, KEY_F5) == 1 && until("Completion time"));
	CHECK(catalog("dbo.hcat.K hz.hcat.Q "));
	CHECK(sql_catalog(&e, e.buf, "", NULL, htab, (*cat = 0, cat)) > 2 && !strcmp(cat, "dbo.hcat hz.hcat "));
	/* INSERT INTO reads nothing again: another connection's column stays unseen, until a run with a CREATE */
	CHECK(strstr(f5("ms/x3.sql", "alter table hcs.dbo.hcat add W int\n"), "Completion"));
	CHECK(!core_edit_file(&e, "ms/xc.sql", 0) && strstr(f5("ms/xc.sql", "select 1 as recreate insert into hcat (K) values (1)\n"), "Completion"));
	for (int i = 0; i < 100; i++) loop_once(10);
	CHECK(catalog("dbo.hcat.K hz.hcat.Q ") && strstr(f5("ms/xc.sql", "create table #t (i int)\n"), "Completion") && catalog("dbo.hcat.K dbo.hcat.W hz.hcat.Q "));
	/* Windows's loop watches 31 handles, and a read of the names needs one:
	   every other session so far gone (a train's run met the limit at the
	   :Declare case once) */
	Buf *here = e.buf;
	for (Buf *b = e.bufs; b; b = b->next) if (b != here && !core_buf_goto(&e, b->nr)) sql_disconnect(&e);
	CHECK(!core_buf_goto(&e, here->nr));
	/* a RENAME too (Oracle's statement; the word is enough), and another
	   buffer's on the same server's other database */
	CHECK(strstr(f5("ms/x4.sql", "alter table hcs.dbo.hcat add X int\n"), "Completion") && !sql_disconnect(&e));
	CHECK(!core_edit_file(&e, "ms/xc.sql", 0) && strstr(f5("ms/xc.sql", "select 1 as rename\n"), "Completion") && catalog("dbo.hcat.K dbo.hcat.W dbo.hcat.X hz.hcat.Q ") && !sql_disconnect(&e));
	CHECK(!sql_connect(&e, "ms/hcs") && sql_key(&e, KEY_F5) == 1 && until("Completion time") && catalog("dbo.hcat.K dbo.hcat.W dbo.hcat.X hz.hcat.Q "));
	CHECK(strstr(f5("ms/x5.sql", "alter table hcs.dbo.hcat drop column X\n"), "Completion") && !sql_disconnect(&e) && !core_edit_file(&e, "ms/xc.sql", 0) && catalog("dbo.hcat.K dbo.hcat.W hz.hcat.Q "));
	CHECK(!sql_disconnect(&e));
	/* :Compare (Davy, 2026-12-06: the same view across databases): the
	   query on each connection named, each into results of its own, side
	   by side below it in the order named, the cursor staying; once all are
	   in, each laid out again with the widest widths of them all, its rows
	   paired with the others' by key (the first column,
	   10 after 9), a key it lacks an empty line, so a key is on the same
	   line in each: a key some lack has its number marked, a cell that
	   differs is marked, a filler line is (Davy, 2026-12-06: rows matched by
	   a key column) */
	put("ms/cmp.sql", "select top (case db_name() when 'master' then @n else 3 end) row_number() over (order by (select 1)) + case db_name() when 'master' then 0 else 10 end as k, db_name() as d from sys.all_objects\n"
		"select x as k, db_name() as d from (values (1), (1)) v(x)\n", 0600);   /* a key twice: first with first, second with second */
	CHECK(!core_edit_file(&e, "ms/cmp.sql", 0) && !core_only(&e) && sql_compare(&e, "ms") && strstr(e.msg, "2 to 8"));
	Buf *cq = e.buf;
	CHECK(!sql_declare(&e, "@n int = 12"));   /* each run takes the query's values */
	CHECK((*e.msg = 0, !sql_compare(&e, "ms cs")) && e.buf == cq && nwins() == 3);
	Buf *c1 = e.wins->next->buf, *c2 = e.wins->next->next->buf;
	for (int i = 0; i < 500 && !(strstr(c1->status, "rows") && strstr(c2->status, "rows")); i++) loop_once(10);
	CHECK(strstr(c1->status, "14 rows \xc2\xb7 ") && strstr(c1->status, "ms / master") && strstr(c2->status, " 5 rows \xc2\xb7 ") && strstr(c2->status, "cs / hcs"));
#define FILL "   \xe2\x94\x82    \xe2\x94\x82 \n"
	CHECK(strstr(text_of(c1), "\n   \xe2\x94\x82 k  \xe2\x94\x82 d     \n") && strstr(text_of(c1), "\n 1 \xe2\x94\x82 1  \xe2\x94\x82 master\n 2 \xe2\x94\x82 2  \xe2\x94\x82 master\n") && strstr(text_of(c1), "\n12 \xe2\x94\x82 12 \xe2\x94\x82 master\n" FILL "(12 rows)\n"));
	const char *t2 = text_of(c2), *x = strstr(t2, "\xe2\x94\x80\n" FILL FILL FILL FILL FILL FILL FILL FILL FILL FILL " 1 \xe2\x94\x82 11 \xe2\x94\x82 hcs\n 2 \xe2\x94\x82 12 \xe2\x94\x82 hcs\n 3 \xe2\x94\x82 13 \xe2\x94\x82 hcs\n(3 rows)\n");
	CHECK(x && strstr(t2, "\n   \xe2\x94\x82 k  \xe2\x94\x82 d     \n") && strstr(t2, "Completion time") && strstr(t2, "\n1 \xe2\x94\x82 1 \xe2\x94\x82 hcs\n2 \xe2\x94\x82 1 \xe2\x94\x82 hcs\n(2 rows)\n"));
	unsigned char dc[32];
	const char *lf = strstr(x + 1, FILL), *l11 = strstr(x, " 1 \xe2\x94\x82 11"), *l13 = strstr(x, " 3 \xe2\x94\x82 13");
	c2->faces(c2, (size_t)(lf - t2), (size_t)(lf - t2) + 14, dc);
	CHECK(dc[0] == FACE_DIFF_MINUS && dc[13] == FACE_DIFF_MINUS);
	c2->faces(c2, (size_t)(l11 - t2), (size_t)(l11 - t2) + 17, dc);   /* key 11: in both, its d differs */
	CHECK(dc[0] == FACE_LINE_NR && dc[7] == FACE_NONE && dc[14] == FACE_DIFF_DELTA && dc[16] == FACE_DIFF_DELTA);
	c2->faces(c2, (size_t)(l13 - t2), (size_t)(l13 - t2) + 17, dc);   /* key 13: only here */
	CHECK(dc[0] == FACE_DIFF_PLUS && dc[1] == FACE_DIFF_PLUS && dc[7] == FACE_NONE && dc[14] == FACE_NONE);
#undef FILL
	CHECK(!sql_compare(&e, "ms cs") && nwins() == 3 && e.wins->next->buf == c1);   /* again: the same results, this run's alone */
	for (int i = 0; i < 500 && !(strstr(c1->status, "rows") && strstr(c2->status, "rows")); i++) loop_once(10);
	CHECK(strstr(text_of(c1), "(12 rows)\n") && !strstr(strstr(text_of(c1), "(12 rows)\n") + 1, "(12 rows)"));
	t2 = text_of(c2), l11 = strstr(t2, " 1 \xe2\x94\x82 11");
	c2->faces(c2, (size_t)(l11 - t2), (size_t)(l11 - t2) + 17, dc);   /* the marks again */
	CHECK(dc[14] == FACE_DIFF_DELTA);
	/* other names: each run's old connection goes (PR 230's review) */
	CHECK(!sql_compare(&e, "cs ms"));
	for (int i = 0; i < 500 && !(strstr(c1->status, "rows") && strstr(c2->status, "rows")); i++) loop_once(10);
	CHECK(strstr(text_of(c1), "\xe2\x94\x82 hcs\n") && !strstr(text_of(c1), "\xe2\x94\x82 master\n") && strstr(text_of(c2), "\xe2\x94\x82 master\n"));
	/* F5 in the query: its own results, the comparison closed, all of it (Davy, 2026-12-07) */
	CHECK(sql_key(&e, KEY_F5) == 1 && nwins() == 2 && e.buf == cq && strstr(until("Completion time"), "(2 rows)") && e.wins->next->buf != c1 && e.wins->next->buf != c2);
	/* keys of digits and of other text: digits first, so a key both hold
	   pairs whatever order each sends (PR 230's review) */
	CHECK(!text_delete(cq->text, 0, text_len(cq->text)) && !text_insert(cq->text, 0, "select k, 'same' as v from (values ('0'),('1'),('2'),('9'),('19'),('4b'),('6'),('8'),('56'),('78'),('97'),('036'),('270'),('277'),('314'),('327'),('392'),('727'),('7a0'),('803'),('812'),('922'),('a06'),('a9'),('a91'),('b65')) v(k) order by case db_name() when 'master' then k else reverse(k) end\n", 296));
	CHECK(!sql_compare(&e, "ms cs"));
	for (int i = 0; i < 500 && !(strstr(c1->status, "rows") && strstr(c2->status, "rows")); i++) loop_once(10);
	for (int i = 0; i < 2; i++) CHECK(strstr(text_of(i ? c2 : c1), "(26 rows)") && !strstr(text_of(i ? c2 : c1), "\n   \xe2\x94\x82"));   /* no filler */
	/* a line unchanged, or only its color=, keeps its login, with what the
	   session holds; another database, port or no trust logs in anew, each
	   step from a live login (one that failed dials again anyway) */
	static const char *const csline[][2] = {
		{ "127.0.0.1 sa hcs trust", "\xe2\x94\x82 hcs    \xe2\x94\x82 NULL\n" },
		{ "127.0.0.1 sa hcs trust", "\xe2\x94\x82 hcs    \xe2\x94\x82 held\n" },
		{ "127.0.0.1 sa hcs trust color=red", "\xe2\x94\x82 hcs    \xe2\x94\x82 held\n" },
		{ "127.0.0.1 sa tempdb trust", "\xe2\x94\x82 tempdb \xe2\x94\x82 NULL\n" },
		{ "127.0.0.1:1 sa tempdb trust", "refused" },
		{ "127.0.0.1 sa tempdb trust", "\xe2\x94\x82 tempdb \xe2\x94\x82 NULL\n" },
		{ "127.0.0.1 sa tempdb", "certificate verify failed" },
	};
	char csw[8192] = "", *csl;
	FILE *csf = fopen(conf, "r");
	CHECK(csf && fread(csw, 1, sizeof csw - 1, csf) && !fclose(csf) && (csl = strstr(csw, "\ncs mssql 127.0.0.1 sa hcs trust ")));
	static const char csheld[] = "select db_name() as d, session_context(N'h') as h\nexec sp_set_session_context N'h', N'held'\n";
	CHECK(!text_delete(cq->text, 0, text_len(cq->text)) && !text_insert(cq->text, 0, csheld, sizeof csheld - 1));
	for (size_t k = 0; k < sizeof csline / sizeof *csline; k++) {
		snprintf(f, sizeof f, "%.*s\ncs mssql %s %s", (int)(csl - csw), csw, csline[k][0], csl + 33);
		put(conf, f, 0600);
		CHECK(!sql_compare(&e, "cs ms"));
		for (int i = 0; i < 500 && (strstr(c1->status, "Executing") || strstr(c2->status, "Executing")); i++) loop_once(10);
		CHECK(strstr(text_of(c1), csline[k][1]));
	}
	put(conf, csw, 0600);
	/* a transaction a comparison leaves is the comparison's: no TRAN, and
	   :Disconnect and :q end it (F5 in the query cannot reach it) */
	CHECK(!text_delete(cq->text, 0, text_len(cq->text)) && !text_insert(cq->text, 0, "begin tran select 7 as seven\n", 29) && !sql_compare(&e, "ms cs"));
	for (int i = 0; i < 500 && !(strstr(text_of(c1), "Completion") && strstr(text_of(c2), "Completion")); i++) loop_once(10);
	CHECK(strstr(text_of(c1), "seven") && strstr(text_of(c2), "seven") && !strstr(sql_status(&e, cq), "TRAN") && !sql_txn(&e));
	/* :Disconnect in the query logs out of its comparison's connections,
	   which hold logins and may hold transactions (PR 230's review) */
	CHECK(!sql_disconnect(&e) && !core_win_goto(&e, 'w', 2) && sql_disconnect(&e) && strstr(e.msg, "not connected") && !core_win_goto(&e, 'w', 3) && sql_disconnect(&e) && !core_win_goto(&e, 'w', 1) && !core_only(&e));
	put("ms/xd.sql", "select 1 as one\n", 0600);
	CHECK(!core_edit_file(&e, "ms/xd.sql", 0) && !sql_connect(&e, "cs") && sql_key(&e, KEY_F5) == 1 && until("Completion time") && catalog("dbo.hcat.K dbo.hcat.W hz.hcat.Q "));
	CHECK(sql_catalog(&e, e.buf, "", "HCAT", hcat, (*cat = 0, cat)) == 5 && !strcmp(cat, "dbo.hcat.K dbo.hcat.W hz.hcat.Q "));   /* ASCII case ignored, also here */
	put("ms/y.txt", "x\n", 0600);
	CHECK(!core_edit_file(&e, "ms/y.txt", 0) && !sql_catalog(&e, e.buf, "", "hcat", hcat, cat));
	put("msx/o.sql", "select 1\n", 0600);
	CHECK(!core_edit_file(&e, "msx/o.sql", 0) && strcpy(e.msg, "kept") && !sql_catalog(&e, e.buf, "", "hcat", hcat, cat) && !strcmp(e.msg, "kept"));
	/* the status line names the buffer's connection, marked while logged
	   in; the picker lists the file's connections (not a commented or a
	   short line), a live one marked */
	put("ms/cn.sql", "select db_name() as d\n", 0600);
	CHECK(!core_edit_file(&e, "ms/cn.sql", 0) && !strcmp(sql_status(&e, e.buf), "ms") && strstr(screen(), " cn.sql  ms "));
	CHECK(strstr(picked(), "ms/master ") && strstr(picked(), "srv ") && strstr(picked(), "pgs ") && !strstr(picked(), "dir") && !strstr(picked(), "#old") && !strstr(picked(), "half"));
	CHECK(sql_key(&e, KEY_F5) == 1 && strstr(until("Completion time"), "\n1 \xe2\x94\x82 master\n"));
	CHECK(!strcmp(sql_status(&e, e.buf), "ms \xe2\x9c\x93") && strstr(screen(), " ms \xe2\x9c\x93 ") && strstr(picked(), "ms \xe2\x9c\x93 "));
	CHECK(!sql_disconnect(&e) && !strcmp(sql_status(&e, e.buf), "ms"));
	/* a buffer's folder is looked up once: a dir line added later shows
	   at its next F5 or :Connect (src/sql/README.md) */
	CHECK(!core_edit_file(&e, "msx/o.sql", 0) && !sql_status(&e, e.buf));
	FILE *cf = fopen(conf, "a");
	CHECK(cf && fprintf(cf, "dir %s/msx ms\n", dir) > 0 && !fclose(cf) && !sql_status(&e, e.buf) && !strstr(screen(), " o.sql  ms"));
	CHECK(!core_edit_file(&e, "ms/cn.sql", 0));
	/* name/db: that connection with another database; a name is whole */
	CHECK(!sql_connect(&e, "ms/hcs") && sql_key(&e, KEY_F5) == 1 && strstr(until("Completion time"), "\n1 \xe2\x94\x82 hcs\n") && !strcmp(sql_status(&e, e.buf), "ms/hcs \xe2\x9c\x93"));
	/* a name no line has and no host answers leaves the connection (PR 207's review) */
	CHECK(sql_connect(&e, "mss/tempdb") && strstr(e.msg, "sql: mss/tempdb: no line names it, and as a host: unknown host mss") && !strcmp(sql_status(&e, e.buf), "ms/hcs \xe2\x9c\x93"));
	CHECK(!sql_disconnect(&e) && sql_connect(&e, "sr") && strstr(e.msg, "unknown host sr") && !strstr(picked(), " sr "));   /* not srv; not taken */
	/* :Connect alone opens the picker; a server alone logs in to read its
	   databases (not Postgres's templates; not another connection's whose
	   name starts with it), and the picker opens again with them; Enter
	   connects */
	CHECK(strstr(f5("ms/mkdb.sql", "if db_id('my db') is null create database [my db]\n"), "Completion") && !sql_disconnect(&e));
	CHECK(!core_edit_file(&e, "ms/cn.sql", 0) && !sql_connect(&e, "") && !strstr(screen(), "srv/") && (typed("srv"), strstr(screen(), " srv")));
	typed("\r");
	for (int i = 0; i < 300 && !strstr(picked(), "srv/hcs"); i++) loop_once(10);
	CHECK(strstr(picked(), "srv/master ") && strstr(picked(), "srv/hcs ") && strstr(picked(), "srv/my db ") && !strstr(picked(), "pgs/") && !strstr(picked(), "srvx/"));
	CHECK(!strcmp(sql_status(&e, e.buf), "srv") && strstr(screen(), " Connections "));   /* open again */
	typed("srv/hcs\r");
	for (int i = 0; i < 50; i++) loop_once(10);   /* a database of a server alone is no server alone: no picker again */
	CHECK(!strcmp(sql_status(&e, e.buf), "srv/hcs") && !strstr(screen(), " Connections ") && sql_key(&e, KEY_F5) == 1 && strstr(until("Completion time"), "\n1 \xe2\x94\x82 hcs\n"));
	CHECK(strstr(picked(), " srv/hcs \xe2\x9c\x93 ") && !strstr(picked(), " srv/master \xe2\x9c\x93") && !strstr(picked(), " srv \xe2\x9c\x93"));   /* only the live one marked */
	CHECK(!sql_connect(&e, "srv/hcs \xe2\x9c\x93") && !strcmp(sql_status(&e, e.buf), "srv/hcs"));   /* a live item, its mark cut */
	CHECK(sql_disconnect(&e));
	/* a database whose name holds a space, picked and typed */
	CHECK(!sql_connect(&e, "") && (typed("srv/my db\r"), !strcmp(sql_status(&e, e.buf), "srv/my db")) && sql_key(&e, KEY_F5) == 1 && strstr(until("Completion time"), "\n1 \xe2\x94\x82 my db\n") && !sql_disconnect(&e));
	CHECK(!sql_connect(&e, "srv/my db") && sql_key(&e, KEY_F5) == 1 && strstr(until("Completion time"), "\n1 \xe2\x94\x82 my db\n") && !sql_disconnect(&e));
	/* the server alone's own database: SQL Server's default; Postgres's
	   postgres; a key before the list comes, or the terminal open, keeps
	   the picker shut */
	CHECK(!sql_connect(&e, "srv") && sql_key(&e, KEY_F5) == 1 && strstr(until("Completion time"), "\n1 \xe2\x94\x82 master\n") && !sql_disconnect(&e));
	CHECK(!sql_connect(&e, "srv"));
	keys_input(&e, KEY_CTRL_DOT, 0);
	for (int i = 0; i < 100; i++) loop_once(10);   /* the read takes 50 to 80 ms (PR 179's review) */
	CHECK(tools_term() && strstr(picked(), "srv/hcs") && !strstr(screen(), " Connections ") && (keys_input(&e, KEY_CTRL_DOT, 0), !tools_term()) && !strstr(screen(), " Connections "));
	/* a name that starts another's (pg, pgms): each its own server's databases */
	CHECK(!sql_connect(&e, "pgms") && (typed("j"), 1));
	for (int i = 0; i < 300 && !strstr(picked(), "pgms/master"); i++) loop_once(10);
	CHECK(strstr(picked(), " pgms/master ") && strstr(picked(), " pg/postgres ") && !strstr(picked(), " pg/master"));
	CHECK(!sql_connect(&e, "srvx"));   /* a server that cannot be reached: the picker again, its error and the fix (the Connect design) */
	for (int i = 0; i < 500 && !strstr(e.msg, "srvx: "); i++) loop_once(10);
	CHECK(strstr(e.msg, "sql: srvx: ") && strstr(e.msg, "nohost.invalid") && strstr(e.msg, "Check the host on its line") && strstr(screen(), " Connections ") && strstr(screen(), "Check the host") && tools_key(&e, KEY_ESC) && tools_key(&e, KEY_ESC));
	CHECK(!sql_connect(&e, "nt"));
	for (int i = 0; i < 500 && !strstr(e.msg, "nt: "); i++) loop_once(10);
	CHECK(strstr(e.msg, "certificate verify failed") && strstr(e.msg, "add trust to its line") && strstr(screen(), " Connections ") && tools_key(&e, KEY_ESC) && tools_key(&e, KEY_ESC));
	put("pg/cn.sql", "select current_database() as d\n", 0600);
	CHECK(!core_edit_file(&e, "pg/cn.sql", 0) && !sql_connect(&e, "pgs") && (typed("j"), 1));
	for (int i = 0; i < 300 && !strstr(picked(), "pgs/postgres"); i++) loop_once(10);
	CHECK(strstr(picked(), "pgs/postgres ") && !strstr(picked(), "template") && !strstr(screen(), " Connections ") && sql_key(&e, KEY_F5) == 1 && strstr(until("Completion time"), "\n1 \xe2\x94\x82 postgres\n") && !sql_disconnect(&e));
	/* a :Connect since drops the picker's reopening: none over a password prompt (whose keys never reach sql_key) */
	CHECK(!sql_connect(&e, "pgs") && !sql_connect(&e, "nopw") && strstr(e.msg, "Password for sa on nopw"));
	for (int i = 0; i < 300 && !strstr(picked(), "pgs/postgres"); i++) loop_once(10);
	CHECK(strstr(picked(), "pgs/postgres ") && !strstr(screen(), " Connections ") && strstr(e.msg, "Password for sa on nopw") && (keys_input(&e, KEY_ESC, 0), !*e.msg));
	/* the Connect design (Davy, 2026-12-18): the five servers logged in to
	   last first, with the time since, each once, then the file's lines
	   under a heading of their own; a # group heading over its lines; a
	   line's color= its dot; host, kind, version (the login's, kept in the
	   state file) or a password asked; three databases, the rest for Tab
	   or a prompt */
	const char *d;
	char rc[6][64], sr[4096];
	int dot;
	CHECK(item("Recent", &d) == -1 && item("Production", &d) == -1 && item("srv", &d) == FACE_MODE_REPLACE_FG && item("nopw", &d) == FACE_NONE);
	CHECK(item("pgs", &d) >= 0 && strstr(d, "127.0.0.1") && strstr(d, "PostgreSQL 1") && strchr(strstr(d, "PostgreSQL 1"), '.') && item("nopw", &d) >= 0 && strstr(d, "SQL Server  password needed") && item("nopass", &d) >= 0 && !strstr(d, "needed"));
	CHECK(item("srv", &d) >= 0 && strstr(d, "SQL Server 16.") && !strncmp(sql_pick(&e, 0, &d, NULL), "Recent", 6) && !strcmp(sql_pick(&e, 1, &d, NULL), "pgs") && strstr(d, "just now"));
	for (int i = 0; i < 6; i++) snprintf(rc[i], sizeof rc[i], "%s", sql_pick(&e, i + 1, &d, &dot));
	CHECK(dot == -1 && !strcmp(rc[5], "Connections"));
	for (int i = 0; i < 5; i++) for (int j = 0; j < i; j++) CHECK(strcmp(rc[i], rc[j]));
	file_stdpath(sr, sizeof sr, 1, "/sql-recent");   /* the state folder: homeros-data on Windows */
	FILE *sf = fopen(sr, "r");
	CHECK(sf && fgets(sr, sizeof sr, sf) && strstr(sr, "\tpgs\t1") && !fclose(sf));
	CHECK(item("srv/master", &d) == FACE_NONE && item("srv/tempdb", &d) == -2 && more("srv") > 0 && !sql_connect(&e, "") && strstr(screen(), "  just now") && atoi(count()) == shown()
		&& bottom() > 20   /* one box, no preview: its rows the list's */
		&& (typed("srv/temp"), strstr(screen(), "srv/tempdb")) && !strstr(screen(), "Recent") && !strstr(screen(), "more (Tab)"));   /* a prompt: every database, no heading */
	typed("\x17\x17\x17");   /* the prompt empty again: the cursor on Recent's first, not its heading; Tab on the second, srv: its databases all, the cursor kept */
	snprintf(sr, sizeof sr, "%s", count());
	CHECK(*sr && (keys_input(&e, 14, 0), typed("\t"), strcmp(count(), sr)) && item("srv/tempdb", &d) == FACE_NONE && more("srv") < 0 && (typed("\r"), !strcmp(sql_status(&e, e.buf), "srv")) && !strstr(screen(), " Connections "));
	CHECK(!sql_connect(&e, "") && (typed("\r"), !strcmp(sql_status(&e, e.buf), "pgs")));
	CHECK(!sql_connect(&e, "") && (typed("\x0e\x0e\x0e\x0e\x0e\r"), !strcmp(sql_status(&e, e.buf), "ms")));   /* down Recent's five, over the Connections heading to its ms (a heading picked: no connection) */
	CHECK(!sql_connect(&e, "lim") && item("lim/postgres", &d) == -3 && !sql_connect(&e, "") && (typed("lim\t"), !strstr(screen(), "lim/postgres")));   /* :Connect dropped its list: Tab reads it again, the picker as it was */
	for (int i = 0; i < 300 && !strstr(screen(), "lim/postgres"); i++) loop_once(10);
	CHECK(strstr(screen(), "lim/postgres") && strstr(screen(), "> lim ") && tools_key(&e, KEY_ESC) && tools_key(&e, KEY_ESC) && !sql_expand(&e, "lim") && sql_expand(&e, "nosuch") < 0 && (*e.msg = 0, sql_expand(&e, "Edit connections") < 0) && !*e.msg);   /* Tab on Edit, Save, Use: nothing */
	CHECK(sql_connect(&e, "pink") && strstr(e.msg, "color= takes red, peach, green, blue or mauve"));
	/* color=: the status line's connection on that colour's pill; :Use db
	   another database of the server; :Use alone lists them, read first
	   if need be */
	CHECK(!sql_connect(&e, "srv/hcs") && sql_face(&e, e.buf, &dot) == FACE_MODE_REPLACE && dot == FACE_MODE_REPLACE_FG && face_of(" srv/hcs ") != FACE_MODE_REPLACE && face_of("srv/hcs") == FACE_MODE_REPLACE);
	CHECK(!sql_connect(&e, "pgs") && sql_face(&e, e.buf, &dot) == FACE_NONE && dot == FACE_NONE && face_of(" pgs ") == FACE_STATUS_LINE);
	CHECK(!sql_connect(&e, "srv") && (keys_input(&e, ':', 0), typed("Use tempdb\r"), !strcmp(sql_status(&e, e.buf), "srv/tempdb")));
	CHECK((keys_input(&e, ':', 0), typed("Use\r"), strstr(screen(), " srv ")) && strstr(screen(), "msdb") && (typed("msdb\r"), !strcmp(sql_status(&e, e.buf), "srv/msdb")));
	CHECK(!sql_connect(&e, "fresh") && !sql_use(&e, "") && strstr(e.msg, "its databases come in a list"));
	for (int i = 0; i < 300 && !strstr(screen(), "msdb"); i++) loop_once(10);
	CHECK(strstr(screen(), "\xe2\x94\x80 fresh \xe2\x94\x80") && strstr(screen(), "msdb") && (typed("msdb\r"), !strcmp(sql_status(&e, e.buf), "fresh/msdb")));
	CHECK(!core_edit_file(&e, "nc.sql", 0) && sql_use(&e, "x") && strstr(e.msg, ":Connect one first"));
	/* F5 asks for an undeclared @variable on the command line, the file's
	   own DECLARE as its default; Enter runs; the value is kept, before
	   each batch that needs it, on its first line */
	put("ms/pa.sql", "declare @a int = 3\nselect @a * 2 as d, '@b' as [@c] -- @e\nselect 1/0\ngo\nselect 7 + @a as h\n", 0600);
	CHECK(!core_edit_file(&e, "ms/pa.sql", 0));
	core_goto(&e, 1, 0);
	keys_visual(&e, 'V', 4);
	CHECK(sql_key(&e, KEY_F5) == 1 && e.mode == MODE_CMDLINE && e.cmdlen == 18 && !memcmp(e.cmd, "Declare @a int = 3", 18));
	typed("\r");
	CHECK(e.mode == MODE_NORMAL && strstr(until("Completion time"), "\n1 \xe2\x94\x82 6 \xe2\x94\x82 @b\n") && strstr(res, "Line 2") && strstr(res, "\n1 \xe2\x94\x82 10\n"));
	Buf *pa = e.buf;   /* its DECLARE went on the batch's first line: Line 2 is the selection's second */
	CHECK(enter_at("Msg 8134", 0) == 1 && e.buf == pa && e.win->line == 2);
	CHECK(!sql_declare(&e, "@A  int = 5") && !sql_declare(&e, "") && !strcmp(e.msg, "sql: @A int = 5;"));   /* replaced, case ignored */
	core_goto(&e, 1, 0);
	keys_visual(&e, 'V', 1);
	CHECK(sql_key(&e, KEY_F5) == 1 && e.mode != MODE_CMDLINE && strstr(until("Completion time"), MSGS "DECLARE @a int = 5;\n(1 row affected)\n\n  \xe2\x94\x82 d  \xe2\x94\x82 @c\n"));   /* the value that ran, shown */
	/* a value that would hide the batch's first line (select @a came after 7 -- seven on its line), or be sent as other characters: refused, the old one kept */
	static const char *const swallow[] = { "int = 7 -- seven", "int = 7 /* a /* b */", "char(1) = '7", "int = [7", "char(1) = '\xed\xa0\x80'", "char(1) = '\xff'" };
	for (size_t i = 0; i < sizeof swallow / sizeof *swallow; i++) {
		char v[40];
		snprintf(v, sizeof v, "@a %s", swallow[i]);
		CHECK(sql_declare(&e, v) && strstr(e.msg, "leaves a comment or a quote open") && !sql_declare(&e, "") && !strcmp(e.msg, "sql: @A int = 5;"));
	}
	CHECK(!sql_declare(&e, "@a int = 5 -- five\n/* V */"));   /* both ended */
	CHECK(!sql_declare(&e, "@f float = 1e-") && !sql_declare(&e, "@f"));   /* a number to the server */
	core_goto(&e, 1, 0);
	keys_visual(&e, 'V', 1);
	CHECK(sql_key(&e, KEY_F5) == 1 && strstr(until("Completion time"), "\n1 \xe2\x94\x82 10 \xe2\x94\x82 @b\n"));
	CHECK(!sql_declare(&e, "@a") && !sql_declare(&e, "") && !strcmp(e.msg, "sql: nothing declared"));
	/* Esc forgets the F5: a :Declare typed later keeps its value and runs nothing */
	core_goto(&e, 1, 0);
	keys_visual(&e, 'V', 1);
	CHECK(sql_key(&e, KEY_F5) == 1 && e.mode == MODE_CMDLINE);
	typed("\x1b:Declare @a int = 9\r");
	for (int i = 0; i < 50; i++) loop_once(10);
	CHECK(e.mode == MODE_NORMAL && !strstr(results(), " 18 \xe2\x94\x82 @b") && !sql_declare(&e, "") && !strcmp(e.msg, "sql: @a int = 9;"));
	/* the file reloaded while F5 asks: never what now stands at its place */
	CHECK(!sql_declare(&e, "@a"));
	core_goto(&e, 1, 0);
	keys_visual(&e, 'V', 1);
	CHECK(sql_key(&e, KEY_F5) == 1 && e.mode == MODE_CMDLINE);
	put("ms/pa.sql", "declare @a int = 3\nselect @a * 4 as d, '@b' as [@c] -- @e\nselect 1/0\ngo\nselect 7 + @a as h\n", 0600);
	for (int i = 0; i < 300 && !text_has(e.buf->text, 31, "4", 1); i++) loop_once(10);
	CHECK(text_has(e.buf->text, 31, "4", 1));
	typed("\x15" "Declare @a int = 9\r");
	CHECK(e.mode == MODE_NORMAL && strstr(e.msg, "the file changed while F5 asked"));
	CHECK(sql_declare(&e, "a int") && strstr(e.msg, ":Declare @name"));
	char longname[160] = "@";
	memset(longname + 1, 'x', 129);
	CHECK(sql_declare(&e, longname) && strstr(e.msg, ":Declare @name"));   /* 128 bytes at most, as the server's names */
	CHECK(!sql_disconnect(&e));   /* the loop's watches are few: each test's session ends */
	/* F5 on a new line in Insert: the prompt's Esc takes its indent away */
	put("ms/pi.sql", "\tselect @a as a\n", 0600);
	CHECK(!core_edit_file(&e, "ms/pi.sql", 0) && !sql_connect(&e, "ms"));
	typed("o");
	CHECK(text_len(e.buf->text) == 25 && sql_key(&e, KEY_F5) == 1 && e.mode == MODE_CMDLINE && text_len(e.buf->text) == 17 && !strstr(e.msg, "memory"));
	typed("int = 8\r");
	CHECK(strstr(until("Completion time"), one("a", "8")) && !sql_disconnect(&e));
	/* or types a count's text again: all of it is sent */
	put("ms/pj.sql", "select @a as a\nselect 105 as b\n", 0600);
	CHECK(!core_edit_file(&e, "ms/pj.sql", 0) && !sql_connect(&e, "ms"));
	typed("3I ");
	CHECK(sql_key(&e, KEY_F5) == 1 && e.mode == MODE_CMDLINE && text_len(e.buf->text) == 34);
	typed("int = 8\r");
	CHECK(strstr(until("Completion time"), one("b", "105")) && !sql_disconnect(&e));
	/* a DECLARE across lines, with a comment and a ;: typed as one line;
	   a non-ASCII default as its characters; none when the command line
	   cannot hold it or it holds a line break */
	put("ms/pc.sql", "declare @m int -- the id\n\t= 4;\nselect @m as m, @n as n, len(@n) as l, @s as s, (select count(*) from @t) as t, len(@w) as w\n"
		"declare @n nvarchar(20) = N'caf\xc3\xa9 \xe2\x82\xac', @s varchar(9) = 'a\nb', @t table (", 0600);
	FILE *pc = fopen("ms/pc.sql", "a");
	for (int i = 0; i < 40; i++) fprintf(pc, "%scolumn%d int", i ? ", " : "", i);
	fprintf(pc, ")\ndeclare @w varchar(300) = '%0*d'\n", 224, 0);   /* the prompt 252 bytes: as much as keys takes */
	fclose(pc);
	CHECK(!core_edit_file(&e, "ms/pc.sql", 0));
	core_goto(&e, 2, 0);
	keys_visual(&e, 'V', 2);
	CHECK(sql_key(&e, KEY_F5) == 1 && e.mode == MODE_CMDLINE && e.cmdlen == 18 && !memcmp(e.cmd, "Declare @m int = 4", 18));
	typed("\r");
	CHECK(e.mode == MODE_CMDLINE && e.cmdlen == 38 && !memcmp(e.cmd, "Declare @n nvarchar(20) = N'caf\xc3\xa9 \xe2\x82\xac'", 38));
	typed("\r");
	CHECK(e.mode == MODE_CMDLINE && e.cmdlen == 11 && !memcmp(e.cmd, "Declare @s ", 11));
	typed("varchar(9) = 'x'\r");
	CHECK(e.mode == MODE_CMDLINE && e.cmdlen == 11 && !memcmp(e.cmd, "Declare @t ", 11));
	typed("table (x int)\r");
	CHECK(e.mode == MODE_CMDLINE && e.cmdlen == 252 && !memcmp(e.cmd, "Declare @w varchar(300) = '000", 30));
	typed("\r");
	CHECK(strstr(until("Completion time"), "\n1 \xe2\x94\x82 4 \xe2\x94\x82 caf\xc3\xa9 \xe2\x82\xac \xe2\x94\x82 6 \xe2\x94\x82 x \xe2\x94\x82 0 \xe2\x94\x82 224\n") && !sql_disconnect(&e));
	/* one byte more: no default, rather than one typed cut */
	put("ms/pg2.sql", "declare @w varchar(300) = '0000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000"
		"00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000'\nselect @w\n", 0600);
	CHECK(!core_edit_file(&e, "ms/pg2.sql", 0));
	core_goto(&e, 1, 0);
	keys_visual(&e, 'V', 1);
	CHECK(sql_key(&e, KEY_F5) == 1 && e.mode == MODE_CMDLINE && e.cmdlen == 11 && !memcmp(e.cmd, "Declare @w ", 11));
	typed("\x1b");
	/* :Declare is for SQL buffers */
	put("ms/y2.txt", "x\n", 0600);
	CHECK(!core_edit_file(&e, "ms/y2.txt", 0) && sql_declare(&e, "@a int = 1") && strstr(e.msg, "is for a .sql buffer"));
	/* Postgres has no @variables: @x is its abs() */
	CHECK(strstr(f5("pg/pd.sql", "select @n as a from (select -3 as n) t\n"), "\n1 \xe2\x94\x82 3\n") && e.mode != MODE_CMDLINE && !sql_disconnect(&e));
	/* declared after its use: the server's error, nothing asked */
	CHECK(strstr(f5("ms/pb.sql", "select @q as q\ndeclare @q int\n"), "Must declare the scalar variable \"@q\"") && e.mode != MODE_CMDLINE && !sql_disconnect(&e));
	/* the whole file declares it: nothing asked; a procedure's parameters are its own */
	put("ms/pp.sql", "create or alter procedure #hp @x int as select @x as x\ngo\nexec #hp @x = 4\ngo\ndeclare @k int = 6\ngo\nselect @k as k\n", 0600);
	CHECK(!core_edit_file(&e, "ms/pa.sql", 0) && sql_key(&e, KEY_F5) == 1 && e.mode != MODE_CMDLINE && until("Completion time") && !sql_disconnect(&e));
	CHECK(!core_edit_file(&e, "ms/pp.sql", 0));
	keys_visual(&e, 'V', 2);   /* the procedure and its EXEC: nothing asked */
	CHECK(sql_key(&e, KEY_F5) == 1 && e.mode != MODE_CMDLINE && strstr(until("Completion time"), "\n1 \xe2\x94\x82 4\n"));
	typed("\x1b");
	core_goto(&e, 6, 0);   /* a DECLARE after a procedure is still the default */
	keys_visual(&e, 'V', 6);
	CHECK(sql_key(&e, KEY_F5) == 1 && e.mode == MODE_CMDLINE && e.cmdlen == 18 && !memcmp(e.cmd, "Declare @k int = 6", 18));
	typed("\r");
	CHECK(strstr(until("Completion time"), "\n1 \xe2\x94\x82 6\n"));
	/* the grid: a column as wide as its widest value, a longer one cut at
	   40 cells with a ..., a NULL apart from the text 'NULL', a CJK value
	   two cells a character, SSMS's name for a column without one; the faces: the names, the rule, the row
	   numbers, the |s, a NULL, a cut, an error */
	const char *g = f5("ms/z.sql", "select N'NULL' s, null n, replicate(N'x', 50) l, N'\xe6\x97\xa5\xe6\x9c\xac' w, N'\xc3\xa9' e\ngo\nselect 1/0\n");
	CHECK(!strncmp(g, "  \xe2\x94\x82 s    \xe2\x94\x82 n    \xe2\x94\x82 l ", 26) && strstr(g, "\n1 \xe2\x94\x82 NULL \xe2\x94\x82 NULL \xe2\x94\x82 xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx\xe2\x80\xa6 \xe2\x94\x82 \xe6\x97\xa5\xe6\x9c\xac \xe2\x94\x82 \xc3\xa9\n(1 row)\n") && strstr(g, "\n(1 row)\n\n" MSGS "(1 row affected)\n\n  \xe2\x94\x82 (No column name)\n") && strstr(g, "\n(0 rows)\n"));
	Buf *rb = e.wins->next->buf;
	CHECK(!strncmp(rb->status, "\xe2\x9c\x97 Query completed with errors \xc2\xb7 1 row \xc2\xb7 ", 44));
	char st[600];
	snprintf(st, sizeof st, "%s", rb->status);
	for (int i = 0; i < 3; i++) loop_once(10);   /* time goes on: a line made again would show more */
	CHECK(!sql_disconnect(&e) && !strcmp(rb->status, st));   /* the line stays between runs */
	unsigned char fc[256];
	size_t l0 = text_line_start(rb->text, 0), l1 = text_line_start(rb->text, 1), l2 = text_line_start(rb->text, 2), l3 = text_line_start(rb->text, 3);
	rb->faces(rb, l0, l1 - 1, fc);
	CHECK(fc[0] == FACE_PMENU_SEL && fc[l1 - 2 - l0] == FACE_PMENU_SEL);
	rb->faces(rb, l1, l2 - 1, fc);
	CHECK(fc[0] == FACE_ORG_TABLE && fc[l2 - 2 - l1] == FACE_ORG_TABLE);
	rb->faces(rb, l2, l3 - 1, fc);
	CHECK(fc[0] == FACE_LINE_NR && fc[2] == FACE_ORG_TABLE && fc[5] == FACE_NONE && fc[11] == FACE_ORG_TABLE && fc[15] == FACE_DIAG_WARN && fc[18] == FACE_DIAG_WARN
		&& fc[19] == FACE_NONE && fc[24] == FACE_NONE && fc[63] == FACE_NUMBER && fc[66] == FACE_NONE && fc[67] == FACE_ORG_TABLE);
	rb->faces(rb, l2 + 16, l2 + 18, fc);   /* a window that starts inside a span */
	CHECK(fc[0] == FACE_DIAG_WARN && fc[1] == FACE_DIAG_WARN);
	const char *m = strstr(g, "Msg 8134");
	size_t at = text_len(rb->text) - strlen(g) + (size_t)(m - g);
	rb->faces(rb, at, at + 8, fc);
	CHECK(m && fc[0] == FACE_DIAG_ERROR && fc[7] == FACE_DIAG_ERROR);
	m = strstr(g, "Divide by zero");   /* its second line */
	at = text_len(rb->text) - strlen(g) + (size_t)(m - g);
	rb->faces(rb, at, at + 6, fc);
	CHECK(m && fc[0] == FACE_DIAG_ERROR && fc[5] == FACE_DIAG_ERROR);
	/* the row count, the Messages rule, a later grid's names */
	m = strstr(g, "(1 row)\n\n" MSGS);
	at = text_len(rb->text) - strlen(g) + (size_t)(m - g);
	rb->faces(rb, at, at + 10, fc);
	CHECK(fc[0] == FACE_ORG_TABLE && fc[6] == FACE_ORG_TABLE && fc[7] == FACE_NONE && fc[9] == FACE_FUNCTION);
	m = strstr(g, "(No column name)");
	at = text_len(rb->text) - strlen(g) + (size_t)(m - g);
	rb->faces(rb, at, at + 2, fc);
	CHECK(fc[0] == FACE_PMENU_SEL);
	/* Enter on a cell: its whole value in a split (a cut one, a NULL);
	   not on a row number or the names */
	size_t cx = (size_t)(strstr(g, "xxx") - strstr(g, "\n1 ")) - 1;
	CHECK(!core_win_goto(&e, 'j', 1) && e.buf == rb);
	core_goto(&e, 2, cx);
	CHECK(sql_key(&e, KEY_ENTER) == 1 && e.buf != rb && text_len(e.buf->text) == 51 && strstr(screen(), "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx"));   /* all 50 drawn */
	int cv = e.buf->nr, nw = nwins();   /* one Cell value buffer and window */
	CHECK(!core_win_goto(&e, 'w', core_buf_shown(&e, rb->nr)) && e.buf == rb);
	core_goto(&e, 2, 12);
	CHECK(sql_key(&e, KEY_ENTER) == 1 && e.buf->nr == cv && nwins() == nw && text_len(e.buf->text) == 5 && !core_close(&e, 1) && e.buf == rb);
	core_goto(&e, 2, 0);
	CHECK(sql_key(&e, KEY_ENTER) == 0);
	core_goto(&e, 0, 5);
	CHECK(sql_key(&e, KEY_ENTER) == 0 && !core_win_goto(&e, 'k', 1));
	g = f5("ms/z.sql", "select '' as v, 1 as w\n");   /* an empty value: one empty line */
	CHECK(strstr(g, "\n1 \xe2\x94\x82") && !core_win_goto(&e, 'j', 1));
	core_goto(&e, 2, 6);
	CHECK(sql_key(&e, KEY_ENTER) == 1 && text_len(e.buf->text) == 1 && !core_close(&e, 1) && !core_win_goto(&e, 'k', 1));
	/* the same session's next run: no cut value of the last run */
	g = f5("ms/z.sql", "select N'NULL' s, null n, replicate(N'x', 40) l, N'\xe6\x97\xa5\xe6\x9c\xac' w, N'\xc3\xa9' e\n");
	CHECK(!core_win_goto(&e, 'j', 1));
	core_goto(&e, 2, cx);
	CHECK(sql_key(&e, KEY_ENTER) == 1 && text_len(e.buf->text) == 41 && !core_close(&e, 1) && !core_win_goto(&e, 'k', 1));
	CHECK(!sql_disconnect(&e));
	/* two sets in one reply after a message: the second's names in their
	   face (the lines before the first counted once) */
	g = f5("ms/two.sql", "print 'p'; select 1 a; select 2 b\n");
	rb = e.wins->next->buf, m = strstr(g, "\xe2\x94\x82 b");
	at = text_len(rb->text) - strlen(g) + (size_t)(m - g);
	rb->faces(rb, at, at + 4, fc);
	CHECK(m && fc[0] == FACE_PMENU_SEL && fc[3] == FACE_PMENU_SEL);
	CHECK(!sql_disconnect(&e));   /* each session's connection is a watch: Windows waits on 31 at most */
	/* a wide character two cells, a control byte two (^A), in the width;
	   Enter gives a tab back whole */
	g = f5("ms/wide.sql", "select N'\xe6\x97\xa5\xe6\x9c\xac' w, char(1) c,\nN'a' + char(9) + N'b' t\nunion all select N'ab', 'a', 'x'\n");
	CHECK(strstr(g, "\n2 \xe2\x94\x82 ab   \xe2\x94\x82 a  \xe2\x94\x82 x\n"));
	CHECK(!core_win_goto(&e, 'j', 1));
	core_goto(&e, 2, 24);
	CHECK(sql_key(&e, KEY_ENTER) == 1 && text_read(e.buf->text, 0, cat, sizeof cat) == 4 && !memcmp(cat, "a\tb\n", 4) && !core_close(&e, 1) && !core_win_goto(&e, 'k', 1));
	core_goto(&e, 2, 24);
	CHECK(sql_key(&e, KEY_ENTER) == 0);   /* the query's own, on a line that is a row's in the results */
	CHECK(!sql_disconnect(&e));
	/* Postgres's notices between a set's rows wait for its end; its
	   error makes the status line SSMS's error one */
	g = f5("pg/n.sql", "create function pg_temp.n(i int) returns int as $$ begin raise notice 'row %', i; return i; end $$ language plpgsql;\n"
		"select pg_temp.n(g) as v from generate_series(1, 3) g\n");
	CHECK(strstr(g, "\n3 \xe2\x94\x82 3\n(3 rows)\n\n" MSGS "NOTICE 00000: row 1\nNOTICE 00000: row 2\nNOTICE 00000: row 3\n(SELECT 3)\n"));
	CHECK(!sql_disconnect(&e));
	CHECK(strstr(f5("pg/err.sql", "select nope\n"), "nope") && !strncmp(e.wins->next->buf->status, "\xe2\x9c\x97 Query completed with errors", 31));
	rb = e.wins->next->buf, m = strstr(res, "ERROR 42703");
	at = text_len(rb->text) - strlen(res) + (size_t)(m - res);
	rb->faces(rb, at, at + 5, fc);
	CHECK(m && fc[0] == FACE_DIAG_ERROR && fc[4] == FACE_DIAG_ERROR);
	CHECK(!sql_disconnect(&e));
	/* a message comes at once (RAISERROR WITH NOWAIT) while the batch
	   runs, after a set's end; the status line while it runs; a set's
	   rows show while the server waits; Enter is Vim's in insert mode or a half typed command */
	put("ms/nowait.sql", "select 1 x; raiserror('early', 0, 1) with nowait; waitfor delay '00:00:02'\nselect 1 x\n", 0600);
	CHECK(!core_edit_file(&e, "ms/nowait.sql", 0) && sql_key(&e, KEY_F5) == 1);
	CHECK(!strncmp(e.wins->next->buf->status, "Executing query... \xc2\xb7 ms / master", 26));
	CHECK(strstr(until("early"), "(1 row)\n\n" MSGS "(1 row affected)\nearly\n") && !strstr(res, "Completion"));
	until("Completion time");
	CHECK(!sql_disconnect(&e));
	put("pg/trickle.sql", "create function pg_temp.s(i int) returns int as $$ begin if i = 2 then raise notice 'wait'; perform pg_sleep(1); end if; return i; end $$ language plpgsql;\n"
		"select g, pg_temp.s(g) from generate_series(1, 3) g\n", 0600);   /* the notice sends row 1 at once (Postgres flushes for it) */
	CHECK(!core_edit_file(&e, "pg/trickle.sql", 0) && sql_key(&e, KEY_F5) == 1);
	CHECK(strstr(until("\n      1 \xe2\x94\x82 1 "), "\xe2\x94\x82 g ") && !strstr(res, "\n      2 \xe2\x94\x82") && !strstr(res, "Completion"));   /* row 2 comes 1 s later */
	size_t r1 = 0;   /* row 1's line, after the create's message */
	for (const char *q = res; q < strstr(res, "\n      1 \xe2\x94\x82"); q++) r1 += *q == '\n';
	CHECK(!core_win_goto(&e, 'j', 1) && (core_goto(&e, r1 + 1, 10), e.mode = MODE_INSERT, sql_key(&e, KEY_ENTER) == 0) && (e.mode = MODE_NORMAL, e.ks.pending = 1, sql_key(&e, KEY_ENTER) == 0));
	e.ks.pending = 0;
	CHECK(sql_key(&e, KEY_ENTER) == 1 && !core_close(&e, 1) && !core_win_goto(&e, 'k', 1));   /* there it is a cell */
	CHECK(strstr(until("Completion time"), "\n      3 \xe2\x94\x82 3 ") && strstr(res, "\n(3 rows)\n"));
	CHECK(!sql_disconnect(&e));
	/* a connection that dies inside a set, long after its rows began to
	   show: the set ends, its messages and the reason after it */
	put("pg/die.sql", "select g, pg_sleep(0.3 * g), case when g = 2 then pg_terminate_backend(pg_backend_pid()) end, repeat('x', 9000) from generate_series(1, 2) g\n", 0600);
	CHECK(!core_edit_file(&e, "pg/die.sql", 0) && sql_key(&e, KEY_F5) == 1);
	CHECK(strstr(until("57P01"), "\n(2 rows)\n\n" MSGS "FATAL 57P01: terminating connection") && strstr(until("undone"), "\n0 of 1 batch finished. Batch 1 may "));
	/* a long set: the widths from its first 500 rows, a later wider value
	   whole, its row's next cell pushed right (Enter finds it), the row
	   numbers wide enough for 7 digits */
	g = f5("ms/long.sql", "select top 600 case when row_number() over (order by (select 1)) > 500 then N'longer' else N'v' end x, 7 y from sys.all_objects a, sys.all_objects b\n");
	CHECK(strstr(g, "\n    500 \xe2\x94\x82 v \xe2\x94\x82 7\n    501 \xe2\x94\x82 longer \xe2\x94\x82 7\n") && strstr(g, "\n    600 \xe2\x94\x82 longer \xe2\x94\x82 7\n(600 rows)\n"));
	CHECK(!core_win_goto(&e, 'j', 1));
	core_goto(&e, 502, 22);
	CHECK(sql_key(&e, KEY_ENTER) == 1 && text_read(e.buf->text, 0, cat, sizeof cat) == 2 && *cat == '7' && !core_close(&e, 1) && !core_win_goto(&e, 'k', 1));
	/* a name no line has: a SQL Server host on the Windows login (off
	   Windows its error; under Wine SSPI's), alone or with a database;
	   SSMS's host,port; "trust" after it as a line's; the picker lists
	   it, and a picked host/db keeps the word */
	CHECK(!core_edit_file(&e, "ms/cn.sql", 0) && !sql_connect(&e, "127.0.0.1,1433"));   /* off Windows the error comes at once */
	for (int i = 0; i < 300 && !strstr(e.msg, "Windows"); i++) loop_once(10);
	CHECK(strstr(e.msg, "sql: 127.0.0.1,1433: ") && strstr(e.msg, "Windows login") && strstr(screen(), " Connections ") && tools_key(&e, KEY_ESC) && tools_key(&e, KEY_ESC) && strstr(picked(), " 127.0.0.1,1433 "));
	CHECK(!sql_connect(&e, "127.0.0.1/my db trust") && !strcmp(sql_status(&e, e.buf), "127.0.0.1/my db") && strstr(e.msg, "sql: 127.0.0.1/my db (127.0.0.1, trust)") && sql_key(&e, KEY_F5) == 1 && strstr(until("Windows login"), "Windows login"));
	CHECK(!sql_connect(&e, "127.0.0.1/hcs") && strstr(e.msg, "(127.0.0.1, trust)") && !sql_connect(&e, "127.0.0.1,1433/hcs") && strstr(e.msg, "(127.0.0.1)"));   /* the word kept per host */
	/* a host typed again with the word takes it (a self-signed server
	   refused, then trusted); the word after a line's name gives it nothing
	   (PR 207's second review) */
	CHECK(!sql_connect(&e, "127.0.0.1,1433 trust") && strstr(screen(), " Connections ") && tools_key(&e, KEY_ESC) && tools_key(&e, KEY_ESC) && !sql_connect(&e, "127.0.0.1,1433/hcs") && strstr(e.msg, "(127.0.0.1, trust)"));
	CHECK(!sql_connect(&e, "notrust trust") && strstr(e.msg, "sql: notrust (127.0.0.1)"));
	/* no connections file: the picker lists the hosts taken, without a word on the file */
	snprintf(f, sizeof f, "%.4000s.off", conf);
	*e.msg = 0;
	CHECK(!rename(conf, f) && sql_pick(&e, 0, NULL, NULL) && !strstr(e.msg, "no connections file") && !rename(f, conf));
	/* host\INSTANCE asks the host's SQL Browser for the port (none listens
	   here); a port given is used without asking; no name, or PostgreSQL,
	   refused */
	CHECK(!sql_connect(&e, "127.0.0.1\\NOPE"));
	for (int i = 0; i < 300 && !strstr(e.msg, "Browser"); i++) loop_once(10);
	CHECK(strstr(e.msg, "sql: 127.0.0.1\\NOPE: the SQL Browser on 127.0.0.1 did not answer for NOPE") && tools_key(&e, KEY_ESC) && tools_key(&e, KEY_ESC));   /* in the picker again */
	CHECK(!sql_connect(&e, "127.0.0.1\\NOPE,1433"));
	for (int i = 0; i < 300 && !strstr(e.msg, "Windows"); i++) loop_once(10);
	CHECK(strstr(e.msg, "sql: 127.0.0.1\\NOPE,1433: ") && strstr(e.msg, "Windows login") && tools_key(&e, KEY_ESC) && tools_key(&e, KEY_ESC));
	CHECK(sql_connect(&e, "127.0.0.1\\") && strstr(e.msg, "no instance name after the \\"));
	/* a server whose line goes is no host; a line naming a host lists it once */
	snprintf(f, sizeof f, "ms mssql 127.0.0.1 sa master trust pass=%s\n127.0.0.1 mssql 127.0.0.1 sa - trust pass=%s\npi pg 127.0.0.1\\I postgres - trust pass=x\n", sa, sa);
	put(conf, f, 0600);
	CHECK(sql_connect(&e, "pi") && strstr(e.msg, "sql: pi: only SQL Server has named instances"));
	CHECK(!strncmp(picked(), "ms ", 3) && !strstr(picked(), " srv ") && strstr(picked(), " 127.0.0.1 ") && !strstr(strstr(picked(), " 127.0.0.1 ") + 1, " 127.0.0.1 ") && strstr(strstr(picked(), " pi "), " 127.0.0.1,1433 ") && strstr(strstr(picked(), " pi "), " 127.0.0.1,1433 ") < strstr(picked(), " Save "));   /* the hosts after the lines, before their Save, Recent or not */
	/* server management in the editor (Davy, 2026-12-06): after the
	   connections, Save for each host no line names, Use for a connection
	   :Connect set that the folder's is not, then Edit; each opens the file,
	   Save and Use with their line added at its end, which :w keeps */
	CHECK(strstr(picked(), " Save 127.0.0.1,1433 as a connection ") && strstr(picked(), " Save 127.0.0.1\\NOPE as a connection ") && !strstr(picked(), "Save 127.0.0.1 ")
		&& strstr(picked(), " Use 127.0.0.1\\NOPE,1433 for ") && !strcmp(picked() + strlen(picked()) - 17, "Edit connections "));
	char use[600] = "";
	for (int i = 0; sql_pick(&e, i, NULL, NULL); i++) if (!strncmp(sql_pick(&e, i, NULL, NULL), "Use ", 4)) snprintf(use, sizeof use, "%s", sql_pick(&e, i, NULL, NULL));
	CHECK(!strcmp(use, "Use 127.0.0.1\\NOPE,1433 for this folder"));   /* its path at Enter: the buffer's (the Connect design's words) */
	CHECK(!sql_connect(&e, "ms/master") && strstr(picked(), " Use ms/master for ")   /* a database is a connection the folder can use */
		&& !sql_connect(&e, "ms/My Db") && !strstr(picked(), " Use ") && !sql_connect(&e, "127.0.0.1\\NOPE,1433") && tools_key(&e, KEY_ESC) && tools_key(&e, KEY_ESC));   /* a dir line's name is its last word; its error at once, in the picker */
#ifndef _WIN32
	Buf *was = e.buf;   /* a file in the root folder: no folder to name */
	CHECK(!core_edit_file(&e, "/homeros-root.sql", 0) && !sql_connect(&e, "ms") && strstr(picked(), " Save ") && !strstr(picked(), " Use ") && !core_buf_goto(&e, was->nr));
#endif
	f[strlen(f) - 1] = 0;
	put(conf, f, 0600);   /* its last line with no newline gets one */
	Buf *cn = e.buf;
	size_t ln;
	const unsigned char *lt;
	CHECK(!sql_connect(&e, "Save 127.0.0.1,1433 as a connection") && e.buf != cn && e.win->line == 3 && strstr(e.msg, ":w")
		&& (lt = core_line(&e, 3, &ln)) && ln == 45 && !memcmp(lt, "127.0.0.1,1433 mssql 127.0.0.1,1433 - - trust", 45));
	CHECK(!core_write(&e, e.buf, 0) && !core_edit_file(&e, "ms/cn.sql", 0) && e.buf == cn && !strstr(picked(), "Save 127.0.0.1,1433 ") && strstr(picked(), " 127.0.0.1,1433 "));
	struct stat fs;
	CHECK(!stat(conf, &fs));
#ifndef _WIN32
	CHECK(!(fs.st_mode & 077));
#endif
	size_t cd = strlen(cn->full);
	while (cn->full[cd - 1] != '/' && cn->full[cd - 1] != '\\') cd--;   /* Windows's folders end in either */
	snprintf(use + 300, 300, "dir %.*s 127.0.0.1\\NOPE,1433", (int)cd - 1, cn->full);   /* the buffer's folder, its name */
	CHECK(!sql_connect(&e, use) && e.buf != cn && e.win->line == 4 && (lt = core_line(&e, 4, &ln)) && ln == strlen(use + 300) && !memcmp(lt, use + 300, ln));
	CHECK(!core_write(&e, e.buf, 0) && !core_edit_file(&e, "ms/cn.sql", 0) && !strstr(picked(), " Use "));
	/* Edit opens the file as it is, made owner-only; with no file or folder
	   it makes them, the format as comments */
#ifndef _WIN32
	CHECK(!chmod(conf, 0644) && !sql_connect(&e, "Edit connections") && !core_modified(e.buf) && !strstr(e.msg, ":w") && !stat(conf, &fs) && !(fs.st_mode & 077));
#endif
	/* its passwords drawn as dots, three at most, the cursor's line as typed (Neovim's concealcursor "") */
	CHECK(!sql_connect(&e, "Edit connections") && strstr(screen(), "pass=\xe2\x80\xa2\xe2\x80\xa2\xe2\x80\xa2 ") && strstr(screen(), "pass=\xe2\x80\xa2 ") && !strstr(screen(), "pass=Ho") && !strstr(screen(), "pass=x"));
	CHECK(!mkdir("cc", 0700) && !mkdir("cc/homeros", 0700));   /* any file named so; the first pass= after a blank */
	put("cc/homeros/sql", "# c\nbypass=x mssql h u - pass=secret 1\nk mssql h u - pass=ab\n", 0600);
	CHECK(!core_edit_file(&e, "cc/homeros/sql", 0) && strstr(screen(), "bypass=x mssql h u - pass=\xe2\x80\xa2\xe2\x80\xa2\xe2\x80\xa2 ") && strstr(screen(), "pass=\xe2\x80\xa2\xe2\x80\xa2 ") && !strstr(screen(), "secret"));
	snprintf(f, sizeof f, "%s/homeros.off", dir);
	CHECK(!core_edit_file(&e, "ms/cn.sql", 0) && !rename("homeros", f) && !sql_connect(&e, "Edit connections") && e.buf != cn);
	cf = fopen(conf, "r");
	char head[128] = "", hd[64] = "";
	CHECK(cf && fgets(head, sizeof head, cf) && fgets(hd, sizeof hd, cf) && !fclose(cf) && !strncmp(head, "# name  mssql|pg|db2|oracle|clickhouse  host", 44) && !strcmp(hd, "# dir folder name\n") && !stat(conf, &fs));
#ifndef _WIN32
	CHECK(!(fs.st_mode & 077));
#endif
	/* a line that cannot be read: its number and why, not what is in it, last in the picker as a heading, and at :Connect (Davy, 2026-12-29) */
	put(conf, "# c\nk1 ora h u SVC trust pass =secret\nk2 oracle h u pass=secret\n\nk3 oracle h u SVC trust pass =secret\nk4 oracle h\\I u SVC pass=x\ndir /x mssql a b k5\nk5 pg h u d trust color=red pass=x\nk6 pg h u d color=red trust pass =secret\n", 0600);
	CHECK(item("Line 2: its second word is not mssql, pg, db2, oracle or clickhouse", &d) == -1 && item("Line 3: it needs name, kind, host, user and database", &d) == -1 && item("Line 5: pass= takes no space before its =", &d) == -1);
	CHECK(item("k1", &d) == -3 && item("k2", &d) == -3 && item("k3", &d) == -3 && item("k4", &d) == FACE_NONE && item("k5", &d) == FACE_MODE_REPLACE_FG && item("dir", &d) == -3 && item("Line 9: pass= takes no space before its =", &d) == -1 && item("Line 1: its second word is not mssql, pg, db2, oracle or clickhouse", &d) == -3 && item("Line 7: its second word is not mssql, pg, db2, oracle or clickhouse", &d) == -3);
	int lastk = 0, ln1 = 0;   /* the headings after the connections */
	const char *nm;
	for (int i = 0; (nm = sql_pick(&e, i, &d, NULL)); i++) lastk = !strcmp(nm, "k5") ? i : lastk, ln1 = !strncmp(nm, "Line 2: ", 8) ? i : ln1;
	CHECK(lastk < ln1 && sql_connect(&e, "k") < 0 && strstr(e.msg, "sql: k: no line names it"));   /* and k is not k1 */
	CHECK(!strncmp(picked(), "k4 k5 ", 6) && !sql_connect(&e, "") && strstr(screen(), "Line 2: its second word is not mssql, pg, db2, oracle or clickhouse") && !strstr(screen(), "secret") && tools_key(&e, KEY_ESC) && tools_key(&e, KEY_ESC));
	CHECK(sql_connect(&e, "k1") < 0 && strstr(e.msg, "sql: line 2 of ") && strstr(e.msg, ": its second word is not") && sql_connect(&e, "k3/x") < 0 && strstr(e.msg, "sql: line 5 of ") && !strstr(e.msg, "secret"));
	CHECK(sql_connect(&e, "k4") < 0 && strstr(e.msg, "sql: k4: Oracle has no named instances: write host[:port], and the service name after the user"));
#ifndef _WIN32
	/* a name there that cannot be read is not made (x): a link to nowhere
	   would make its target */
	CHECK(!remove(conf) && !symlink("gone", conf) && sql_connect(&e, "Edit connections") < 0 && strstr(e.msg, "could not be made") && access("homeros/gone", F_OK));
#endif
	CHECK(!remove(conf) && !rmdir("homeros") && !rename(f, "homeros"));   /* Windows renames onto no folder */
	for (Buf *b = e.bufs; b; b = b->next) if (!core_buf_goto(&e, b->nr)) sql_disconnect(&e);
	oracle(conf, ora);
	/* not a SQL buffer: F5 is not ours */
	put("x.txt", "x\n", 0600);
	CHECK(!core_edit_file(&e, "x.txt", 0) && !sql_key(&e, KEY_F5));
	core_free(&e);
#ifdef _WIN32   /* winpass.sh's summary line */
	fprintf(stderr, "test_sql_editor: F5, GO, a selection, Alt+Break, the results split, :Connect\n");
#endif
	return 0;
}
