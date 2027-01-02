/* src/sql/sql.c under random keys, edits, answers and lost connections, for
   tests/follow/SqlFollow.lean.  Usage: sql HISTORIES SEED.  The server is
   ours: db.c's calls are below, and log what they are asked to send.  A
   history is "N", then for each event what the session holds and the event:
     T hex        the buffer's text          V hex   :Declare's pairs
     F ok plan asks a z, A ok asks, K, L ok, R ok, C ok, X, B ok, :host, D
     Q host hex   a text given to the server, where
     = run link shown                        then the session as it is */
#define _GNU_SOURCE
#include <unistd.h>
#include "check.h"
#include "../../src/sql/sql.c"

static char host[256], dir[] = "/tmp/homeros-sqltrace-XXXXXX";   /* where the session's connection goes */
static int fd[2], fails, state;   /* the next call fails; the state the next db_io finds */
static Editor e;

static void hex(const char *s, size_t n) { for (size_t i = 0; i < n; i++) printf("%02x", (unsigned char)s[i]); puts(n ? "" : "-"); }
static int no(Db *d) { snprintf(d->t.net.err, sizeof d->t.net.err, "no"); return -1; }

int db_open(Db *d, int kind, const char *h, int port, const char *inst, const char *user, const char *pass, const char *db, int trust)
{
	(void)port, (void)inst, (void)user, (void)pass, (void)db, (void)trust;
	*d = (Db){ .t.net.fd = -1 };
	CHECK(!kind);
	if (d != &S[0]->db || fails) return no(d);   /* not the catalog's */
	snprintf(host, sizeof host, "%s", h);
	d->t.net.fd = fd[0], d->t.state = TDS_LOGIN;
	return 0;
}
int db_query(Db *d, const char *q)
{
	CHECK(d == &S[0]->db && d->t.state == TDS_READY);
	printf("Q %s ", host), hex(q, strlen(q));
	if (fails) return no(d);
	d->t.state = TDS_BUSY;
	return 0;
}
int db_cancel(Db *d) { return fails ? no(d) : (d->t.state = TDS_CANCEL, 0); }
int db_pending(const Db *d) { (void)d; return 0; }
int db_io(Db *d, int readable)
{
	(void)readable;
	if (state < 0) return no(d);
	if (state == TDS_READY && d->t.state == TDS_BUSY && rand() % 3 == 0) CHECK(!str_addz(&d->t.out, NET_ERR "Msg 1, Level 16\n" NET_ERR));   /* a batch that fails: the next runs all the same */
	d->t.state = state;
	return 0;
}
void db_close(Db *d) { str_free(&d->t.out), *d = (Db){ .t.net.fd = -1 }; }

static void wakes(int st) { state = st, wake(S[0], fd[0]); }
static void keys(const char *k) { for (; *k; k++) keys_input(&e, (unsigned char)*k, 0); }
static char *all(size_t *n) { static char t[4096]; *n = text_read(e.buf->text, 0, t, sizeof t); return t; }
static int asks(void) { return e.mode == MODE_CMDLINE; }   /* F5's prompt is open */
static void edit(void)
{
	static const char *const w[] = { "select 1\n", "GO\n", "go 2\n", "print 2\nGO\n", "select 3\ngo 3\n", "exec p\nGo\n", "go 0\n", " go -- x\n", "/* go\n*/ ", "'a\ngo\n'", "GO x\n", "print @v\n", "select @w, 1\n", "\xC3\xA9", "-- go\n", "go", "\n", "[x]]\ngo\n]",
		"declare @v int = 5\n", "\"", "\t", "\xC0\xA7", "", "go\r\n", "1" };
	size_t n;
	const char *t = all(&n);
	size_t a = n ? (size_t)rand() % n : 0;
	const char *s = w[(size_t)rand() % (sizeof w / sizeof *w)];
	if ((!*s || *s == '\xC0') && rand() % 4) s = "x\n";
	if (rand() % 3) while (a && t[a - 1] != '\n') a--;
	while (a && a < n && (t[a] & 0xC0) == 0x80) a--;
	CHECK(!core_edit(&e, a, n > 150 ? n - 1 - a : 0, s, strlen(s) + !*s));   /* "": a NUL */
}
static void shows(void)
{
	size_t n;
	const char *t = all(&n);
	printf("T "), hex(t, n);
	printf("V "), hex(S[0]->vars.s, S[0]->vars.n);
}
static void f5s(int ok, int plan)
{
	size_t n, a = 0, z;
	const char *t = all(&n);
	z = n;
	if (!plan && n && rand() % 2) {   /* a selection, from character to character */
		size_t p[2];
		for (int k = 0; k < 2; k++) {
			p[k] = (size_t)rand() % n;
			while (p[k] && (t[p[k]] == '\n' || (t[p[k]] & 0xC0) == 0x80 || t[p[k]] == '\r')) p[k]--;
			if (t[p[k]] == '\n' || t[p[k]] == '\r') return;
		}
		a = p[p[0] > p[1]], z = p[p[0] <= p[1]];
		size_t l = text_line_of(e.buf->text, a);
		core_goto(&e, l, a - text_line_start(e.buf->text, l)), keys("v");
		l = text_line_of(e.buf->text, z), core_goto(&e, l, z - text_line_start(e.buf->text, l));
		z += uni_len((const unsigned char *)t, n, z);
	}
	plan = plan ? plan : 2 * S[0]->act;
	fails = !ok;
	if (plan == 1) sql_plan(&e, 0);
	else keys_input(&e, KEY_F5, 0);
	printf("F %d %d %d %zu %zu\n", ok, plan, asks(), a, z);
}

int main(int argc, char **argv)
{
	char f[512];
	CHECK(argc == 3 && mkdtemp(dir) && !pipe(fd) && !setenv("XDG_STATE_HOME", dir, 1) && !setenv("XDG_CONFIG_HOME", dir, 1));
	snprintf(f, sizeof f, "%s/homeros", dir);
	CHECK(!mkdir(f, 0700));
	snprintf(f, sizeof f, "%s/homeros/sql", dir);
	FILE *c = fopen(f, "w");
	CHECK(c && fprintf(c, "a mssql ha u d pass=x\nb mssql hb u d pass=x\ndir %s a\n", dir) > 0 && !fclose(c) && !chmod(f, 0600));
	snprintf(f, sizeof f, "%s/q.sql", dir);
	srand((unsigned)atoi(argv[2]));
	CHECK(!core_open(&e, f));
	e.rows = 40, e.cols = 100;
	E = &e;
	Sess *s = sess(e.buf->nr, 1);
	CHECK(s);
	for (int h = atoi(argv[1]); h; h--) {
		if (asks()) keys("\33");
		drop(s), s->spec = (Spec){ 0 }, s->vars.n = 0, s->act = 0;
		CHECK(!core_edit(&e, 0, text_len(e.buf->text) - 1, "", 0));
		puts("N");
		for (int k = 60; k; k--) {
			int ok = rand() % 12 != 0, r = rand() % 16;
			fails = 0;
			if (asks() && r < 6) { shows(), fails = !ok, keys("int = 1\r"), printf("A %d %d\n", ok, asks()), shows(); goto is; }
			if (r == 6) { edit(), edit(), edit(); continue; }   /* while the prompt waits too, as a reload from disk */
			if (asks()) keys("\33"), puts("K");
			shows();
			fails = !ok;
			int st = s->fd < 0 ? -1 : s->db.t.state;
			if (r < 5) { f5s(ok, rand() % 6 == 0); if (e.ks.visual) fails = 0, keys("\33"); }
			else if (r == 7) keys_input(&e, KEY_CTRL_C, 0), printf("B %d\n", ok);
			else if (r == 8 && rand() % 2) { const char *n = rand() % 2 ? "a" : "b"; snprintf(f, sizeof f, ":Connect %s\r", n), keys(f), printf(": h%s\n", n); }
			else if (r == 8) keys(":Disconnect\r"), puts("D");
			else if (r == 9) sql_plan(&e, 1), puts("K");
			else if (r == 10 && st >= 0) wakes(-1), puts("X");
			else if (st == TDS_LOGIN) fails = 0, wakes(TDS_BUSY), fails = !ok, wakes(TDS_READY), printf("L %d\n", ok);
			else if (st == TDS_BUSY) wakes(TDS_READY), printf("R %d\n", ok);
			else if (st == TDS_CANCEL) wakes(TDS_READY), printf("C %d\n", ok);
			else puts("K");
		is:
			printf("= %d %c %s\n", s->q.n != 0, s->fd < 0 ? '-' : s->db.t.state == TDS_LOGIN ? 'L' : s->db.t.state == TDS_BUSY ? 'B' : s->db.t.state == TDS_READY ? 'R' : 'C', *s->spec.host ? s->spec.host : "-");
		}
	}
	snprintf(f, sizeof f, "rm -rf %s", dir);
	return system(f) != 0;
}
