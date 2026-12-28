/* The names read for completion (sql_catalog) from the live test servers
   (test_sql.c): each kind of object, with its parts and their types, as
   the server has them.  Needs all three. */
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
#include "sql.h"
#include "../src/snip/scope.h"

static Editor e;
static char got[8192];

static void put(const char *path, const char *s)
{
	FILE *f = fopen(path, "w");
	CHECK(f && fputs(s, f) >= 0 && !fclose(f) && !chmod(path, 0600));
}

static int nk[128];   /* objects of each kind */
static void add(void *ctx, const SqlName *n)
{
	size_t k = strlen(got);
	(void)ctx;
	nk[n->part ? 0 : (int)n->kind]++;
	if (ctx && (*n->schema && !strcasestr(n->schema, "nm"))) return;
	snprintf(got + k, sizeof got - k, n->part ? " %c %s:%s" : "|%c %s.%s:%s", n->part ? n->pkind : n->kind, n->part ? n->part : n->schema, n->part ? n->type : n->name, n->type);
}
/* the objects named name, in database db */
static const char *names(const char *db, const char *name)
{
	*got = 0;
	sql_catalog(&e, e.buf, db, name, add, NULL);
	return got;
}

/* path's script run, then its names read again, until last is there */
static void script(const char *path, const char *s, const char *last)
{
	put(path, s);
	CHECK(!core_edit_file(&e, path, 0) && sql_key(&e, KEY_F5) == 1);
	for (int i = 0; i < 6000 && !*names("", last); i++) loop_once(10);
	if (!*names("", last)) fprintf(stderr, "%s: %s\n", path, e.msg);
	CHECK(*names("", last));
}
static void is(const char *name, const char *want)
{
	for (int i = 0; i < 500 && strcmp(names("", name), want); i++) loop_once(10);   /* a run before this one left last: a read amid the script */
	if (strcmp(names("", name), want)) fprintf(stderr, "%s: \"%s\"\n   not \"%s\"\n", name, got, want);
	CHECK(!strcmp(got, want));
}

/* the names a query offers at its | or its end (scope.h), without the words */
static void offer(void *ctx, const char *w, const char *kind, const char *menu, int pri, const char *body)
{
	(void)ctx, (void)menu, (void)pri, (void)body;
	if (strcmp(kind, "Function") && (*kind != 'K' || strstr(w, "val") == w + 4) && strlen(got) + strlen(w) + 2 < sizeof got) strcat(strcat(got, w), " ");
}
static int offers(const char *q, const char *want)
{
	static const char *last = "";
	size_t n = strcspn(q, "|");
	if (strcmp(q, last)) {   /* the same text again keeps its index, as in use */
		core_edit(&e, 0, text_len(e.buf->text), q, n);
		if (q[n]) core_edit(&e, n, 0, q + n + 1, strlen(q + n + 1));
		scope_index(e.buf);
	}
	last = q, *got = 0, scope_names(&e, n, n, offer, NULL);
	if (!strstr(got, want)) fprintf(stderr, "%s: \"%s\"\n   without \"%s\"\n", q, got, want);
	return strstr(got, want) != NULL;
}

int main(int argc, char **argv)
{
	int host = sql_host(argc, argv);   /* the names' child is this program */
	if (host >= 0) return host;
	const char *pw[] = { getenv("SQL_SA_PASSWORD"), getenv("SQL_PG_PASSWORD"), getenv("SQL_ORA_PASSWORD") };
	if (!pw[0] || !pw[1] || !pw[2]) { fprintf(stderr, "test_sql_names: SQL_SA_PASSWORD, SQL_PG_PASSWORD, SQL_ORA_PASSWORD: start the test servers as src/sql/README.md says\n"); return 1; }
	char dir[] = "/tmp/sql_namesXXXXXX", f[2048];
	CHECK(mkdtemp(dir) && !chdir(dir) && !mkdir("homeros", 0700) && !mkdir("ms", 0700) && !mkdir("pg", 0700) && !mkdir("ora", 0700) && !mkdir("low", 0700));
	setenv("XDG_CONFIG_HOME", dir, 1), setenv("XDG_STATE_HOME", dir, 1);
	snprintf(f, sizeof f, "ms mssql 127.0.0.1 sa tempdb trust pass=%s\npg pg 127.0.0.1 postgres postgres trust pass=%s\nora oracle 127.0.0.1 system FREEPDB1 trust pass=%s\nlow pg 127.0.0.1 nmlow postgres trust pass=x\ndir %s/ms ms\ndir %s/pg pg\ndir %s/ora ora\ndir %s/low low\n", pw[0], pw[1], pw[2], dir, dir, dir, dir);
	put("homeros/sql", f), put("ms/0.sql", "select 1\n");
	CHECK(!core_open(&e, "ms/0.sql"));

	/* SQL Server: columns and parameters in their order, with types as SSMS writes them */
	script("ms/a.sql", "if schema_id('nm') is null exec('create schema nm')\ngo\n"
		"drop synonym if exists nm.nmsyn; drop synonym if exists nm.nmsyn2; drop procedure if exists nm.nmproc; drop function if exists nm.nmval; drop function if exists nm.nmtab; drop view if exists nm.nmview;\n"
		"drop table if exists nm.nmt; drop type if exists nm.nmtype; drop sequence if exists nm.nmseq; drop table if exists nm.nmlast\ngo\n"
		"create table nm.nmt (z int not null, a nvarchar(10), m varchar(max), d decimal(9, 2), t datetime2(3) not null)\ngo\n"
		"create view nm.nmview as select a, z from nm.nmt\ngo\n"
		"create procedure nm.nmproc @z int, @a nvarchar(5) = null, @o bit output as select 1\ngo\n"
		"create function nm.nmval (@x int) returns decimal(5, 1) as begin return 1 end\ngo\n"
		"create function nm.nmtab (@y int) returns table as return select z, a from nm.nmt\ngo\n"
		"create synonym nm.nmsyn for nm.nmt\ncreate synonym nm.nmsyn2 for nm.nmsyn\ncreate type nm.nmtype from varchar(9)\ncreate sequence nm.nmseq as int\ncreate table nm.nmlast (i int identity, r rowversion, c as i + 1, f datetime2 generated always as row start not null, u datetime2 generated always as row end not null, period for system_time (f, u))\n", "nmlast");
	is("nmlast", "|T nm.nmlast: c i:int not null generated c r:timestamp not null generated c c:int generated c f:datetime2(7) not null generated c u:datetime2(7) not null generated");
	is("nmt", "|T nm.nmt: c z:int not null c a:nvarchar(10) c m:varchar(max) c d:decimal(9, 2) c t:datetime2(3) not null");
	is("NMVIEW", "|V nm.nmview: c a:nvarchar(10) c z:int not null");
	is("nmproc", "|P nm.nmproc: p @z:int p @a:nvarchar(5) p @o:bit");
	is("nmval", "|S nm.nmval:decimal(5, 1) p @x:int");
	is("nmtab", "|F nm.nmtab: p @y:int c z:int not null c a:nvarchar(10)");
	is("nmsyn", "|Y nm.nmsyn:[nm].[nmt]");
	is("nmtype", "|U nm.nmtype:"), is("nmseq", "|Q nm.nmseq:"), is("dbo", "|H .dbo:"), is("master", "|D .master:");
	for (int i = 0; i < 1000 && !*names("", "sp_who"); i++) loop_once(10);   /* the server's own come last */
	is("sp_who", "|P sys.sp_who: p @loginame:sysname");
	CHECK(strstr(names("", "schemata"), "|V INFORMATION_SCHEMA.SCHEMATA: c CATALOG_NAME:nvarchar(128)"));
	/* each object once with no name asked, no parts */
	*got = 0, memset(nk, 0, sizeof nk);
	CHECK(sql_catalog(&e, e.buf, "", NULL, add, &e) > 1000 && !nk[0] && nk['Y'] && strstr(got, "|V nm.nmview:"));
	/* a second run that changes names while the first's read is half way: each still once */
	for (int ms = 0; ms < 200; ms += 20) {
		char q[200], last[20];
		snprintf(last, sizeof last, "nmd%d", ms), snprintf(q, sizeof q, "drop table if exists nm.%s\ncreate table nm.%s (i int)\n", last, last);
		script("ms/a.sql", q, last);
		CHECK(sql_key(&e, KEY_F5) == 1);
		for (long long t = loop_now(); loop_now() - t < ms * 1000000LL;) loop_once(5);
		script("ms/a.sql", q, last);
		for (int i = 0; i < 200; i++) loop_once(5);
		is(last, (snprintf(q, sizeof q, "|T nm.%s: c i:int", last), q));
	}
	CHECK(offers("use ", "master ") && !strstr(got, "nm "));
	/* a synonym's columns are the table's it ends at; TOP's number is no
	   column; GROUP BY takes no name of the list here; a trigger's deleted
	   is its table; an aliased table has no other name */
	CHECK(offers("select * from nm.nmsyn2 s where s.", "z a m d t "));
	CHECK(offers("with c as (select top 5 * from (select 1 a, 2 b) y) select * from c where c.", "a b "));
	CHECK(offers("with c as (select top 5 a = 1, z from nm.nmt) select * from c where c.", "a z "));
	CHECK(offers("select z + 1 as total from nm.nmt group by ", "z a m d t ") && !strstr(got, "total"));
	CHECK(offers("create trigger nm.nmtr on nm.nmt after update as select * from deleted x where x.", "z a m d t "));
	CHECK(offers("select nm.nmt.| from nm.nmt t", "") && !*got && offers("select nm.t.| from nm.nmt t", "") && !*got && offers("select c.| from c", "") && !*got);
	CHECK(*names("TEMPDB", "nmt"));   /* its own, by its name: no other login */
	/* another database, in any case, read when asked for; none of that name */
	put("ms/b.sql", "select 1\n");
	CHECK(sql_catalog(&e, e.buf, "MSDB", "sysjobs", add, NULL) == -1);
	for (int i = 0; i < 3000 && !*names("msdb", "sysjobs"); i++) loop_once(10);
	CHECK(strstr(got, "|T dbo.sysjobs:") && !*names("", "sysjobs") && !sql_catalog(&e, e.buf, "nosuch", "sysjobs", add, NULL));
	CHECK(offers("select * from msdb.dbo.sysjobs j where j.", "job_id "));

	/* PostgreSQL: a routine's OUT and TABLE arguments and row type are columns */
	script("pg/a.sql", "drop schema if exists nm cascade; create schema nm; drop table if exists nmhome; create table nmhome (home int); create table nm.nmhome (away int); create table nm.nmt (z int not null, \"A b\" varchar(9));\n"
		"create function nm.nmval(x int, y text default 'q') returns numeric language sql as 'select 1.0';\n"
		"create function nm.nmtab(x int) returns table (m int, n text) language sql as 'select 1, null::text';\n"
		"create function nm.nmset() returns setof nm.nmt language sql as 'select * from nm.nmt';\n"
		"create procedure nm.nmproc(k int, inout r int) language sql as 'select 1';\n"
		"create type nm.nmtype as enum ('a'); create sequence nm.nmseq; create materialized view nm.nmview as select 1 as one; create table nm.nmlast (i int generated always as identity, d int generated by default as identity, g int generated always as (1) stored);\n", "nmlast");
	is("nmlast", "|T nm.nmlast: c i:integer not null generated c d:integer not null c g:integer generated");
	is("nmt", "|T nm.nmt: c z:integer not null c A b:character varying(9)");
	is("nmval", "|S nm.nmval:numeric p x:integer p y:text");
	CHECK(offers("with c as (update nm.nmt t set z = 1 returning (t).*) select c.", "z \"A b\" "));
	CHECK(offers("select z + 1 as total from nm.nmt group by ", "total "));   /* Postgres's own */
	/* a bare name is the home schema's; a join's USING takes the table before
	   it; a common table expression ends with its parenthesis; a type after :: */
	CHECK(offers("select * from nmhome h where h.", "home "));
	CHECK(offers("select * from nm.nmhome a join nm.nmt b using (|) join nmhome c on true", "z \"A b\" "));
	CHECK(offers("select * from (with nmhome as (select 1 as w) select * from nmhome) x, nmhome y where y.", "home "));
	CHECK(offers("select 'a'::", "nm.nmtype "));
	CHECK(offers("with c as (select z::text, \"A b\"::varchar(9)::text from nm.nmt) select c.", "z \"A b\" "));
	CHECK(offers("select k::int8 from nmfree f where f.", "k ") && !strstr(got, "int8"));
	is("nmtab", "|F nm.nmtab: p x:integer c m:integer c n:text");
	is("nmset", "|F nm.nmset: c z:integer c A b:character varying(9)");
	is("nmproc", "|P nm.nmproc: p k:integer p r:integer");
	is("nmtype", "|U nm.nmtype:"), is("nmseq", "|Q nm.nmseq:"), is("nmview", "|V nm.nmview: c one:integer"), is("public", "|H .public:"), is("template1", "");
	for (int i = 0; i < 1000 && !*names("", "lower"); i++) loop_once(10);
	is("lower", "|B .lower:"), is("generate_series", "|f .generate_series:"), is("int4pl", ""), is("array_in", "");
	CHECK(strstr(names("", "pg_class"), "|T pg_catalog.pg_class: c oid:oid not null c relname:name not null"));

	/* a login that may not read all the catalog: what it may, each time */
	script("pg/b.sql", "do $$ begin if exists (select from pg_roles where rolname = 'nmlow') then drop owned by nmlow; drop role nmlow; end if; end $$;\n"
		"create role nmlow login password 'x'; create schema nmlow authorization nmlow; revoke select on pg_catalog.pg_aggregate from public; drop table if exists nm.nmready; create table nm.nmready (i int);\n", "nmready");
	script("low/a.sql", "create table nmlow.nmnew (i int);\n", "nmnew");
	script("low/a.sql", "create table nmlow.nmnew2 (i int);\n", "nmnew2");
	CHECK(!*names("", "lower"));
	script("pg/c.sql", "grant select on pg_catalog.pg_aggregate to public; drop table nm.nmready; create table nm.nmdone (i int);\n", "nmdone");

	/* Oracle: a package's routines have its name as their schema */
	script("ora/a.sql", "create or replace function nmval(x in number, y varchar2) return number is begin return 1; end;\n/\n"
		"create or replace package nmpk is procedure nmone; procedure nmtwo(z in number, b out varchar2); function nmfun(q date) return varchar2; end;\n/\n"
		"create or replace type nmtype as object (a number);\n/\n"
		"begin for r in (select object_name n, object_type t from user_objects where object_name in ('NMT', 'NMSEQ', 'NMLAST') and object_type in ('TABLE', 'SEQUENCE')) loop execute immediate 'drop ' || r.t || ' ' || r.n; end loop; end;\n/\n"
		"create table nmt (z number(9, 2) not null, a varchar2(7), b number(5));\ncreate sequence nmseq;\ncreate or replace synonym nmsyn for nmt;\ncreate index nmtx on nmt (upper(a));\ncreate table nmlast (i number generated always as identity, v as (1));\n", "nmlast");
	is("nmlast", "|T SYSTEM.NMLAST: c I:NUMBER not null generated c V:NUMBER generated");
	is("nmt", "|T SYSTEM.NMT: c Z:NUMBER(9,2) not null c A:VARCHAR2(7) c B:NUMBER(5)");
	for (int i = 0; i < 1000 && !*names("", "nmseq"); i++) loop_once(10);
	is("nmval", "|S SYSTEM.NMVAL:NUMBER p X:NUMBER p Y:VARCHAR2");
	is("nmpk", "|G SYSTEM.NMPK:"), is("nmone", "|P NMPK.NMONE:"), is("nmtwo", "|P NMPK.NMTWO: p Z:NUMBER p B:VARCHAR2"), is("nmfun", "|S NMPK.NMFUN:VARCHAR2 p Q:DATE");
	is("nmsyn", "|Y SYSTEM.NMSYN:SYSTEM.NMT"), is("nmtype", "|U SYSTEM.NMTYPE:"), is("nmseq", "|Q SYSTEM.NMSEQ:"), is("system", "|H .SYSTEM:");
	for (int i = 0; i < 1000 && !*names("", "upper"); i++) loop_once(10);
	is("upper", "|B .UPPER:"), is("user_tables", "|V SYS.USER_TABLES:");
	is("dbms_output", "|G SYS.DBMS_OUTPUT:"), is("put_line", "|P DBMS_OUTPUT.PUT_LINE: p A:VARCHAR2|P UTL_FILE.PUT_LINE: p FILE:PL/SQL RECORD p BUFFER:VARCHAR2 p AUTOFLUSH:BOOLEAN");
	is("obj$", "");   /* a table of the server's own */
	/* PL/SQL: a package and its routines, a procedure by its name, a sequence */
	CHECK(offers("begin nmpk.", "nmfun nmone nmtwo ") && offers("begin ", "nmpk ") && offers("begin ", "dbms_output ") && offers("begin dbms_output.", "put_line "));
	CHECK(offers("select nmpk.", "nmfun ") && !strstr(got, "nmtwo") && offers("begin nmpk.nmtwo(", "z =>  b =>  "));
	CHECK(offers("select ", "nmseq ") && offers("select nmseq.", "nextval currval ") && offers("select 1 from nmsyn s where s.", "z a b "));
	/* a buffer moved to another server: its names in that one's quotes */
	put("ms/c.sql", "select 1\n"), core_edit_file(&e, "ms/c.sql", 1), sql_status(&e, e.buf);
	CHECK(offers("create table \"a b\" (i int);\nselect * from ", "[a b] ") && !sql_connect(&e, "pg") && sql_status(&e, e.buf));
	CHECK(offers("create table \"a b\" (i int);\nselect * from ", "\"a b\" "));
	printf("test_sql_names: each kind of name with its parts, three servers\n");
	core_free(&e);
	return 0;
}
