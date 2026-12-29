/* The popup's names from the buffer's connection (sql_catalog), as
   SSMS's IntelliSense: none before a login, after one a table's columns
   after Q., the tables after FROM and schema., the statement's tables'
   columns elsewhere, in buffers that never name them; none after :Connect
   to a connection not logged in.  Needs the test PostgreSQL server
   (test_sql.c). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include "check.h"
#include "core.h"
#include "keys.h"
#include "loop.h"
#include "snip.h"
#include "sql.h"

static Editor e;

static void feed(int k) { if (e.ks.pending || !snip_key(&e, k, 0)) keys_feed(&e, k, 0); }   /* as main.c */

static void put(const char *path, const char *s)
{
	FILE *f = fopen(path, "w");
	CHECK(f && fputs(s, f) >= 0 && !fclose(f) && !chmod(path, 0600));
}

/* the popup after keys k typed at the end of path's text (NULL: the
   current buffer's) */
static const char *after(const char *path, const char *k)
{
	static char b[4096];
	CHECK(!path || !core_edit_file(&e, path, 0));
	sql_status(&e, e.buf);   /* a drawing asks for the buffer's connection first */
	feed('G'), feed('A');
	for (; *k; k++) feed(*k);
	b[0] = 0;
	for (int i = 0; i < e.npum; i++) strcat(strcat(b, e.pum[i].word), " ");
	feed(KEY_ESC), feed('u');   /* unchanged again, so the buffer can be left */
	return b;
}

int main(int argc, char **argv)
{
	int host = sql_host(argc, argv);   /* the names' child is this program */
	if (host >= 0) return host;
	const char *pg = getenv("SQL_PG_PASSWORD");
	if (!pg) { fprintf(stderr, "test_snip_sql: SQL_PG_PASSWORD: start the test server as src/sql/README.md says\n"); return 1; }
	char dir[] = "/tmp/snip_sqlXXXXXX", f[1024];
	CHECK(mkdtemp(dir) && !chdir(dir) && !mkdir("homeros", 0700) && !mkdir("ora", 0700) && !mkdir("db2", 0700) && !mkdir("ms", 0700) && !mkdir("w", 0700) && !mkdir("s", 0700) && !mkdir("b", 0700));
	setenv("XDG_CONFIG_HOME", dir, 1);
	snprintf(f, sizeof f, "pg pg 127.0.0.1 postgres postgres trust pass=%s\npg2 pg 127.0.0.1 postgres template1 trust pass=%s\nmk pg 127.0.0.1 postgres postgres trust pass=%s\nw pg 127.0.0.1 postgres template1 trust pass=%s\ns pg 127.0.0.1 postgres postgres trust pass=%s\nb pg 127.0.0.1 postgres postgres trust pass=%s\ndir %s pg\ndir %s/w w\ndir %s/s s\ndir %s/b b\no oracle 127.0.0.1:1 me X pass=x\ni db2 127.0.0.1:1 me - pass=x\nm mssql 127.0.0.1:1 me X trust pass=x\ndir %s/ora o\ndir %s/db2 i\ndir %s/ms m\n", pg, pg, pg, pg, pg, pg, dir, dir, dir, dir, dir, dir, dir);
	put("homeros/sql", f);
	put("make.sql", "begin; drop table if exists scat; create table scat (k int, zone int, qty_left int); drop table if exists scat_only; create table scat_only (v int); "
	    "create schema if not exists sc2; drop table if exists sc2.\"Order\", sc2.twin, twin; create table sc2.\"Order\" (\"Group\" int, \"MiXed\" int, plain int); create table sc2.twin (theirs int); create table twin (mine int); create or replace view scat_view as select 1 as one; create or replace procedure scat_run() language sql as 'select 1'; drop table if exists made; create table made (id int generated always as identity, name text, twice text generated always as (name || name) stored, note text); create schema if not exists \"Sc 3\"; create table if not exists \"Sc 3\".solo (i int); commit; begin\n");
	CHECK(!mkdir("homeros/snippets", 0700));
	put("homeros/snippets/sql.md", "```sql\n-- one : o\nselect * from ${1:tab}\n```\n```sql\n-- solo : s\n${1:tab}\n```\n```sql\n-- run : r\ncall ${1:proc}\n```\n```sql\n-- ins : i\ninsert into ${1:tab} (${2*, :${2:col}}) values (${2*, :@${2:col}})\n```\n");
	put("s/q.sql", "\n"), put("b/q.sql", "\n");
	put("q.sql", "select * from app a join scat d on d");
	put("r.sql", "select * from scat where");
	/* the tables first, on a connection of their own (its last BEGIN shows they are committed): a file shown reads the catalog, once */
	CHECK(!core_open(&e, "make.sql") && !sql_connect(&e, "mk") && sql_key(&e, KEY_F5) == 1);
	for (int i = 0; i < 3000 && !sql_txn(&e); i++) loop_once(10);
	CHECK(sql_txn(&e));
	CHECK(!strcmp(after("q.sql", "."), ""));   /* no login yet: the file has no columns of scat */
	/* a list that waits for the server does not open in the buffer gone to */
	put("t.txt", "t\n"), put("w/q.sql", "select * from s x where x");
	CHECK(!core_edit_file(&e, "w/q.sql", 0) && sql_status(&e, e.buf));
	feed('A'), feed('.');
	CHECK(!e.pum && !core_edit_file(&e, "t.txt", 1));
	for (long long t = loop_now(); loop_now() - t < 200000000LL;) loop_once(20);
	CHECK(!e.pum && !core_edit_file(&e, "q.sql", 1));
	feed(KEY_ESC);
	CHECK(!core_edit_file(&e, "r.sql", 0) && sql_key(&e, KEY_F5) == 1);
	/* a snippet that is one blank, emptied: it has ended, and no list comes */
	CHECK(!core_edit_file(&e, "b/q.sql", 0) && sql_status(&e, e.buf) && !snip_insert(&e, "solo") && e.ks.visual && !e.pum);
	feed(KEY_BS);
	for (long long t = loop_now(); loop_now() - t < 300000000LL;) loop_once(20);
	CHECK(!e.pum && e.mode == MODE_INSERT);
	feed(KEY_ESC), feed('u');
	/* a snippet's blank reached before the names are there gets them when
	   they come, with no key more */
	CHECK(!core_edit_file(&e, "s/q.sql", 0) && sql_status(&e, e.buf) && !snip_insert(&e, "one") && e.ks.visual && !e.pum);
	for (int i = 0; i < 3000 && !e.pum; i++) loop_once(10);
	CHECK(e.pum && !strcmp(e.pum[0].kind, "Table") && e.ks.visual);
	feed(KEY_ESC), feed('u');
	int n = 0;
	for (int i = 0; i < 3000 && !strstr(after("q.sql", "."), "zone"); i++) loop_once(10), n = i;   /* the login and the catalog: 3 s was too short under CI's load (PR 270's run) */
	CHECK(!strcmp(after("q.sql", "."), "k zone qty_left "));
	/* an edit and a pause make the index again; the catalog stays in it */
	CHECK(!core_edit_file(&e, "q.sql", 0));
	feed('O');
	for (const char *k = "select 1 from other_one"; *k; k++) feed(*k);
	feed(KEY_ESC);
	for (long long t = loop_now(); loop_now() - t < 1200000000LL;) loop_once(100);
	CHECK(!strcmp(after(NULL, "."), "k zone qty_left "));
	feed('u');
	/* another buffer on the connection, and a switch back */
	CHECK(strstr(after("r.sql", " qty"), "qty_left "));
	CHECK(!strcmp(after(NULL, "\nfrom scat_o"), "scat_only "));
	CHECK(!strcmp(after(NULL, "\nfrom public.scat_o"), "scat_only "));
	/* names as a query must write them: "" where Postgres needs them, the
	   schema public's tables do without; one name in two schemas, two tables */
	CHECK(!strcmp(after("r.sql", "\nfrom ord"), "sc2.\"Order\" "));
	CHECK(!strcmp(after(NULL, "\nfrom sc2.ord"), "\"Order\" "));
	CHECK(!strcmp(after(NULL, "\nfrom sc2.\"Order\" as o where o."), "\"Group\" \"MiXed\" plain "));
	CHECK(!strcmp(after(NULL, "\nfrom twi"), "twin sc2.twin "));
	CHECK(!strcmp(after(NULL, "\nfrom sol"), "\"Sc 3\".solo "));
	CHECK(!strcmp(after(NULL, "\nfrom sc2.twin as t where t."), "theirs "));
	CHECK(!strcmp(after(NULL, "\nfrom public.twin as t where t."), "mine "));
	CHECK(!strcmp(after("q.sql", "."), "k zone qty_left "));
	/* a view and a procedure at a blank */
	CHECK(!core_edit_file(&e, "s/q.sql", 0) && sql_status(&e, e.buf));
	for (const char *const *w = (const char *const[]){ "one", "scat_view", "run", "scat_run", NULL }; *w; w += 2) {
		CHECK(!snip_insert(&e, w[0]) && e.pum);
		int i = 0;
		while (i < e.npum && strcmp(e.pum[i].word, w[1])) i++;
		CHECK(i < e.npum);
		feed(KEY_ESC), feed('u');
	}
	/* ON CONFLICT's row, a join's USING */
	CHECK(!strcmp(after("q.sql", ";\ninsert into public.twin (mine) values (1) on conflict (mine) do update set mine = excluded."), "mine "));
	CHECK(!strncmp(after(NULL, ";\nselect * from scat_only join public.twin using (m"), "mine ", 5));
	/* a [ is no quote in Postgres, a " is */
	put("arr.sql", "create table arr (idx int);\nselect * from arr where tags[");
	CHECK(!core_edit_file(&e, "arr.sql", 0) && sql_status(&e, e.buf));
	feed('G'), feed('A'), feed('i'), feed('d'), feed(25);
	size_t len;
	const char *got = (const char *)core_line(&e, 1, &len);
	CHECK(len >= 32 && !memcmp(got, "select * from arr where tags[idx", 32));
	feed(KEY_ESC), feed('u');
	/* '*' in a snippet: the columns but those only the server fills */
	put("made.sql", "\n");
	CHECK(!core_edit_file(&e, "made.sql", 0) && sql_status(&e, e.buf) && !snip_insert(&e, "ins"));
	for (const char *k = "made\t*\t"; *k; k++) feed(*k);
	got = (const char *)core_line(&e, 0, &len);
	CHECK(len == 51 && !memcmp(got, "insert into made (name, note) values (@name, @note)", 51));
	feed(KEY_ESC), feed('u');
	/* Oracle and Db2 for i fold a bare name to capitals: small letters need
	   "", capitals none (from the file: neither server is there) */
	static const char low[] = "create table t1 (PLAIN int, \"Mixed\" int, \"ORDER\" int);\nselect * from t1 o where o";
	put("ora/q.sql", low), put("db2/q.sql", low);
	CHECK(!strcmp(after("ora/q.sql", "."), "plain \"Mixed\" \"ORDER\" "));
	CHECK(!strcmp(after("db2/q.sql", "."), "plain \"Mixed\" \"ORDER\" "));
	/* SQL Server folds none and quotes with [] */
	put("ms/q.sql", low);
	CHECK(!strcmp(after("ms/q.sql", "."), "PLAIN Mixed [ORDER] "));
	put("ms/a.sql", "create table arr (idx int);\nselect * from arr where [");
	CHECK(!core_edit_file(&e, "ms/a.sql", 0) && sql_status(&e, e.buf));
	feed('G'), feed('A'), feed('i'), feed('d'), feed(25);
	got = (const char *)core_line(&e, 1, &len);
	CHECK(len == 27 && !memcmp(got, "select * from arr where idx", 27));   /* the [ goes with it */
	feed(KEY_ESC), feed('u');
	/* each server's own words, the common first, none of T-SQL's; its functions */
	CHECK(!strcmp(after("ora/q.sql", " rowt"), "rowtype ") && !strcmp(after(NULL, " nolock"), "") && strstr(after(NULL, " varc"), "varchar2 ") && !strcmp(after(NULL, " lista"), "listagg "));
	CHECK(!strcmp(after("db2/q.sql", " varchar_f"), "varchar_format varchar_format_binary ") && !strcmp(after(NULL, " signa"), "signal ") && !strcmp(after(NULL, " varchar2"), ""));
	CHECK(!strncmp(after("q.sql", " val"), "values valid value ", 19) && !strcmp(after(NULL, " timestampt"), "timestamptz ") && !strcmp(after(NULL, " nolock"), ""));
	CHECK(!core_edit_file(&e, "q.sql", 0));
	/* :Connect to a connection with no login yet: none of pg's columns */
	CHECK(!sql_connect(&e, "pg2"));
	CHECK(!strcmp(after(NULL, "."), ""));
	printf("test_snip_sql: the connection's columns after a login (%d loop turns)\n", n);
	core_free(&e);
	return 0;
}
