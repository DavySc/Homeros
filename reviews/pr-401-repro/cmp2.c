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
	static const char *const L[] = {
		"a mssql 127.0.0.1 sa master trust pass=%s",          /* 0 first */
		"a mssql 127.0.0.1 sa master trust pass=%s",          /* 1 unchanged */
		"a mssql 127.0.0.1 sa master trust color=red pass=%s", /* 2 color only */
		"a mssql 127.0.0.1 sa master color=blue trust pass=%s", /* 3 color, order */
		"a   mssql\t127.0.0.1  sa master trust pass=%s",       /* 4 spacing only */
		"a mssql 127.0.0.1 sa msdb trust pass=%s",             /* 5 database */
		"a mssql 127.0.0.1 sa msdb trust pass=%s",             /* 6 unchanged */
		"a mssql localhost sa msdb trust pass=%s",             /* 7 host */
		"a mssql localhost:1433 sa msdb trust pass=%s",        /* 8 port written, the same */
		"a mssql localhost,1433 sa msdb trust pass=%s",        /* 9 comma form */
		"a mssql localhost\\X:1433 sa msdb trust pass=%s",     /* 10 instance with a port: same server */
		"a mssql localhost:1433 sa msdb trust pass=%s",        /* 11 back */
		"a mssql localhost:1 sa msdb trust pass=%s",           /* 12 port */
		"a mssql localhost:1433 sa msdb trust pass=%s",        /* 13 back */
		"a mssql localhost:1433 nobody msdb trust pass=%s",    /* 14 user */
		"a mssql localhost:1433 sa msdb trust pass=%s",        /* 15 back */
		"a mssql localhost:1433 sa msdb trust pass=%sx",       /* 16 password */
		"a mssql localhost:1433 sa msdb trust pass=%s",        /* 17 back */
		"a mssql localhost:1433 sa msdb pass=%s",              /* 18 trust gone */
		"a mssql localhost:1433 sa msdb trust pass=%s",        /* 19 back */
		"a pg localhost:1433 sa msdb trust pass=%s",           /* 20 kind, port kept */
		"a mssql localhost:1433 sa msdb trust pass=%s",        /* 21 back */
		"a mssql localhost:1433 sa - trust pass=%s",           /* 22 database - */
		"a mssql localhost:1433 sa master trust pass=%s",      /* 23 master named: sa's default too */
		"a mssql localhost:1433 sa master trust pass=%s",      /* 24 unchanged */
		"a mssql localhost:1433 sa master pass=%s",            /* 25 trust gone: the login fails */
		"a mssql localhost:1 sa master pass=%s",               /* 26 then the port, as the test does */
	};
	put("ms/c.sql", "declare @n int = isnull(cast(session_context(N'n') as int), 0) + 1; exec sp_set_session_context N'n', @n; select @n as runs, db_name() as d\n", 0600);
	CHECK(!core_edit_file(&e, "ms/c.sql", 0));
	Buf *c1 = NULL, *c2 = NULL;
	for (size_t i = 0; i < sizeof L / sizeof *L; i++) {
		char l[512], g[2048];
		snprintf(l, sizeof l, L[i], sa);
		snprintf(g, sizeof g, "%s\nb mssql 127.0.0.1 sa tempdb trust pass=%s\n", l, sa);
		put(conf, g, 0600);
		*e.msg = 0;
		int r = sql_compare(&e, "a b");
		if (!c1 && !r) c1 = e.wins->next->buf, c2 = e.wins->next->next->buf;
		for (int k = 0; !r && k < 1500 && !(strstr(text_of(c1), "Completion time") && strstr(text_of(c2), "Completion time")); k++) loop_once(10);
		char t[400];
		snprintf(t, sizeof t, "%s", r ? e.msg : text_of(c1));
		for (char *p = t; *p; p++) if (*p == '\n') *p = '/';
		char *ct = strstr(t, "Completion"); if (ct) *ct = 0;
		char *pw = strstr(l, "pass="); if (pw) pw[5] = 0;
		printf("%2zu %-52s | %s || b: %.40s\n", i, l, t, r ? "" : strstr(text_of(c2), "\n1 ") ? strstr(text_of(c2), "\n1 ") + 1 : "?");
	}
	fflush(stdout);
	_exit(0);
}
