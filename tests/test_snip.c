/* Snippets (package 19).  Replays the cases src/snip/conform/snip.py
   recorded from Neovim 0.12's vim.snippet (src/snip/conform/recorded.txt):
   a body expanded after a line's text, then keys; the lines, the cursor
   and the mode must match.  With a FILE of cases it prints its own results
   instead, for snip.py to compare with a live Neovim.  Each body comes from
   a catalogue in the config folder, inserted as SPC i s does, in a buffer
   with no popup, as Neovim's. */
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include "check.h"
#include "core.h"
#include "keyname.h"
#include "loop.h"
#include "snip.h"
#include "tools.h"
#include "paste.h"

enum { MAXC = 4096 };
static char *body[MAXC], *pre[MAXC], *keys[MAXC], *want[MAXC];
static int n;
static char dir[] = "/tmp/homeros-snip-XXXXXX";

/* a line with \n, \t and \\ escapes, in place */
static char *unescape(char *s)
{
	char *w = s;
	for (char *r = s; *r; r++) *w++ = *r != '\\' ? *r : *++r == 'n' ? '\n' : *r == 't' ? '\t' : *r;
	*w = 0;
	return s;
}

static char *line(FILE *f)
{
	static char b[1 << 16];
	if (!fgets(b, sizeof b, f)) return NULL;
	b[strcspn(b, "\n")] = 0;
	return strdup(b);
}

static void feed(Editor *e, int k)
{
	if (e->ks.pending || !snip_key(e, k, 0)) keys_feed(e, k, 0);   /* as main.c */
}


/* one case: its result as snip.py prints Neovim's */
static void run(int i, char *out, size_t cap)
{
	static Editor e;
	char path[64], name[16];
	snprintf(path, sizeof path, "%s/c%d.txt", dir, i);   /* no popup: Neovim's has none */
	CHECK(!core_open(&e, path));
	CHECK(!core_edit(&e, 0, 0, pre[i], strlen(pre[i])));
	keys_feed(&e, 'A', 0);
	snprintf(name, sizeof name, "s%04d", i);
	CHECK(!snip_insert(&e, name));
	for (const char *s = keys[i]; *s; ) {
		if (*s == ' ') { s++; continue; }
		int k = test_key(&s);
		if (k != 23 || e.mode != MODE_NORMAL || e.ks.visual || e.ks.pending) feed(&e, k);   /* as snip.py */
	}
	size_t w = (size_t)snprintf(out, cap, "%c %zu %zu ", e.ks.visual ? 'v' : e.mode == MODE_INSERT ? 'i' : 'n', e.win->line + 1, e.win->col);
	for (size_t l = 0; l < core_lines(&e); l++) {
		size_t len;
		const unsigned char *s = core_line(&e, l, &len);
		for (size_t j = 0; j < len && w + 3 < cap; j++)
			w += (size_t)snprintf(out + w, cap - w, s[j] == '\\' ? "\\\\" : s[j] == '\t' ? "\\t" : "%c", s[j]);
		if (l + 1 < core_lines(&e) && w + 3 < cap) w += (size_t)snprintf(out + w, cap - w, "\\n");
	}
	/* leave the snippet, so the next case starts without one */
	while (e.mode != MODE_NORMAL || e.ks.visual) feed(&e, KEY_ESC);
	feed(&e, KEY_ESC);
	core_free(&e);
}

/* text typed in Insert mode at the end of a new buffer called name (NULL:
   no name) */
static Editor *typed(const char *name, const char *s)
{
	static Editor e;
	char path[64];
	snprintf(path, sizeof path, "%s/%s", dir, name);
	CHECK(!core_open(&e, name ? path : NULL));
	keys_feed(&e, 'A', 0);
	for (; *s; s++) feed(&e, *s);
	return &e;
}

static void is(Editor *e, const char *want)
{
	char b[64];
	size_t n = text_read(e->buf->text, 0, b, sizeof b - 1);
	b[n] = 0;
	CHECK(!strcmp(b, want));
	while (e->mode != MODE_NORMAL || e->ks.visual) feed(e, KEY_ESC);
	core_free(e);
}

/* The catalogue's odd blocks and the popup's keys (Davy's nvim-cmp) */
static void popup(void)
{
	Editor *e = typed("p.sql", "pure");
	feed(e, 25);
	is(e, "SELECT 1\n");
	e = typed("p.sql", "notsql");
	CHECK(!e->npum);
	is(e, "notsql\n");
	e = typed("p.txt", "pure ");   /* only in .sql buffers */
	CHECK(!e->pum);
	CHECK(!snip_insert(e, "two"));   /* a snippet there too */
	feed(e, 's');
	CHECK(!e->pum);
	feed(e, 25);
	while (e->mode != MODE_INSERT) feed(e, KEY_ESC), feed(e, 'A');
	feed(e, 25);
	is(e, "pure s = b\n");   /* CTRL-Y: the character above, none */
	e = typed(NULL, "pure");
	CHECK(!e->pum);
	is(e, "pure\n");
	/* CTRL-N, Tab and Down pick the next, CTRL-P, S-Tab and Up the one
	   before, past either end to none; CTRL-E closes; Enter with none
	   picked is a line break */
	e = typed("p.sql", "s00");
	int n = e->npum;
	CHECK(n > 2 && e->pumsel == -1);
	int k[] = { 14, KEY_TAB, KEY_DOWN, KEY_S_TAB, 16, KEY_UP, 16, 14 }, want[] = { 0, 1, 2, 1, 0, -1, n - 1, -1 };
	for (int i = 0; i < 8; i++) {
		feed(e, k[i]);
		CHECK(e->pumsel == want[i] && e->npum == n);
	}
	feed(e, 5);
	CHECK(!e->pum);
	feed(e, '0');
	CHECK(e->pum && e->pumsel == -1);
	feed(e, KEY_ENTER);
	CHECK(!e->pum);
	is(e, "s000\n\n");
	/* Enter takes a picked item */
	e = typed("p.sql", "pur");
	feed(e, 14);
	feed(e, KEY_ENTER);
	is(e, "SELECT 1\n");
	puts("test_snip: the catalogue's odd blocks and the popup's keys");
}

/* The group from the file name (Davy's <prefix>_<group>_<name>.sql) comes
   first; task snippets show in a task file only */
static void groups(void)
{
	static const struct { const char *file, *first; int n; } c[] = {
		{ "x_default_a_default_b.sql", "gdef", 2 }, { "x_y_task_z.sql", "gtsk", 3 },
		{ "x_proc_default.sql", "ghlp", 2 }, { "x_process_z.sql", "gdef", 2 }, { "tasks.sql", "gdef", 2 },
	};
	for (size_t i = 0; i < sizeof c / sizeof *c; i++) {
		Editor *e = typed(c[i].file, "g");
		int j = 0, n = 0;
		while (j < e->npum && strcmp(e->pum[j].kind, "Snippet")) j++;   /* T-SQL's words come first */
		CHECK(j < e->npum && !strcmp(e->pum[j].word, c[i].first));
		for (; j < e->npum; j++, n++) CHECK(strcmp(e->pum[j].word, "gtsk") || c[i].n == 3);
		CHECK(n == c[i].n);
		feed(e, KEY_ESC);
		core_free(e);
	}
	/* only a heading's words before its '(' name its group */
	Editor *e = typed("p.sql", "dtz");
	CHECK(e->npum == 1);
	is(e, "dtz\n");
	puts("test_snip: the file's group first, task snippets in task files only");
}

/* text t with the cursor at its '|' (never a line's first byte) in a new
   .sql buffer, Insert mode there, then the keys of k typed */
static Editor *at(const char *t, const char *k)
{
	static Editor e;
	char path[64];
	const char *bar = strchr(t, '|');
	snprintf(path, sizeof path, "%s/c.sql", dir);
	CHECK(!core_open(&e, path));
	CHECK(!core_edit(&e, 0, 0, t, (size_t)(bar - t)) && !core_edit(&e, (size_t)(bar - t), 0, bar + 1, strlen(bar + 1)));
	e.win->line = text_line_of(e.buf->text, (size_t)(bar - t));
	e.win->col = (size_t)(bar - t) - core_line_start(&e, e.win->line) - 1;
	keys_feed(&e, 'a', 0);   /* 'i' at a line's end would go before its last byte */
	for (; *k; k++) feed(&e, *k);
	return &e;
}

/* typing pauses: the event loop runs 1.2 s, past snip.c's HOLD */
static void typing_pause(void)
{
	long long t0 = loop_now();
	while (loop_now() - t0 < 1200000000LL) loop_once(100);
}

/* Before any popup the index is built on the pause and the timer stays
   off: an idle editor is not woken (DESIGN.md: 0 idle wake-ups) */
static void quiet(void)
{
	Editor *e = at("select o.x from dbo.orders o|", " 1");
	CHECK(!e->pum);
	long long t0 = loop_now();
	loop_once(900);   /* a buffer without an index gets it at once, not after a pause */
	CHECK(loop_now() - t0 < 500000000LL);
	typing_pause();
	t0 = loop_now();
	loop_once(1500);
	CHECK(loop_now() - t0 > 1400000000LL);
	feed(e, KEY_ESC);
	core_free(e);
}

/* the popup's words, space-separated, in its order */
static const char *shown(Editor *e)
{
	static char b[4096];
	b[0] = 0;
	for (int i = 0; i < e->npum && strlen(b) + strlen(e->pum[i].word) + 2 < sizeof b; i++)
		strcat(strcat(b, i ? " " : ""), e->pum[i].word);
	return b;
}

/* the popup's words are want */
static void offers(Editor *e, const char *want)
{
	if (strcmp(shown(e), want)) fprintf(stderr, "\"%s\"\n   not \"%s\"\n", shown(e), want);
	CHECK(!strcmp(shown(e), want));
}

/* a snippet's blanks: the names that fit are there on arrival, by the
   blank's place or its mirror's; Enter on one goes on, C-y stays, Backspace
   empties the blank */
static Editor *inserted(const char *name, const char *t, const char *k, const char *s);

static void blanks(void)
{
	static const char *const file = "create table orders (id int, total int)\ncreate table lines (id int, qty int)\n |";
	Editor *e = at(file, "insr");
	feed(e, 25);
	offers(e, "orders lines");                      /* names alone: no word, function or snippet */
	CHECK(e->ks.visual && e->pumsel == -1);
	feed(e, 14), feed(e, 14), feed(e, KEY_ENTER);   /* taken, and on to the column */
	offers(e, "id qty");                            /* @c says nothing: c in the list does */
	CHECK(e->ks.visual);
	feed(e, KEY_BS);
	offers(e, "id qty");
	CHECK(e->mode == MODE_INSERT);
	feed(e, 'q'), feed(e, 25);                      /* taken, still there */
	CHECK(!e->pum && e->mode == MODE_INSERT);
	feed(e, 'x'), feed(e, KEY_S_TAB);
	offers(e, "orders lines");
	feed(e, 'z');                                   /* a key's list is of everything that fits: none */
	CHECK(!e->pum);
	feed(e, KEY_TAB), feed(e, KEY_ESC);
	CHECK(!e->pum && !e->ks.visual);
	size_t n;
	const unsigned char *l = core_line(e, 2, &n);
	CHECK(n == 41 && !memcmp(l, " declare @qtyx int; insert into z (qtyx) ", n));
	core_free(e);
	/* a function picked wants its arguments: Enter stays */
	e = at(file, "insr");
	feed(e, 25), feed(e, KEY_TAB), feed(e, KEY_TAB);
	CHECK(e->mode == MODE_INSERT && !e->pum);       /* the end is no blank */
	feed(e, KEY_ESC);
	CHECK(!snip_insert(e, "insr") && e->pum);
	feed(e, KEY_ESC);
	CHECK(!e->pum);
	feed(e, 'q'), feed(e, 'q');   /* a macro would not find the list again */
	CHECK(!snip_insert(e, "insr") && e->ks.visual && !e->pum);
	feed(e, KEY_ESC), feed(e, 'q'), core_free(e);
	e = at("create table orders (id int)\n |", "lst");
	feed(e, 25);
	for (const char *k = "isnul"; *k; k++) feed(e, *k);
	feed(e, 14), feed(e, KEY_ENTER), feed(e, '(');
	l = core_line(e, 1, &n);
	CHECK(n == 19 && !memcmp(l, " select isnull(, cb", n));
	feed(e, KEY_ESC), core_free(e);
	/* a variable; in a file that is not SQL no names (a language server's
	   snippets) */
	e = at("declare @n int; create table orders (id int)\n |", "vari");
	feed(e, 25);
	offers(e, "@n");
	feed(e, KEY_ESC), core_free(e);
	e = inserted("b.cs", "create table orders (id int)\n", "", "insr");
	CHECK(e->ks.visual && !e->pum);
	feed(e, KEY_ESC), core_free(e);
	/* a blank come back to: a key's list is of all that fits, not its names;
	   the cursor in another blank asks nothing of this one */
	e = at("create table orders (id int)\n | from orders", "lst");
	feed(e, 25);
	offers(e, "id");
	feed(e, 'i');
	CHECK(strstr(shown(e), "isnull"));
	feed(e, KEY_TAB), feed(e, KEY_S_TAB), feed(e, 'i');
	CHECK(strstr(shown(e), "isnull"));
	feed(e, KEY_TAB), feed(e, KEY_BS), feed(e, KEY_LEFT), feed(e, 'q'), feed(e, 'q');
	offers(e, "");
	feed(e, KEY_ESC), core_free(e);
}

static void type(Editor *e, const char *k) { while (*k) feed(e, test_key(&k)); }

static char b[1 << 14];
/* line l and those after it are x */
static int from(Editor *e, size_t l, const char *x)
{
	size_t a = core_line_start(e, l < core_lines(e) ? l : 0), n = text_read(e->buf->text, a, b, sizeof b - 1);
	b[n] = 0;
	return !strcmp(b, x);
}

/* they are want, undo gives was back, redo want */
static void wrote(Editor *e, size_t l, const char *want, const char *was)
{
	int n = 0;
	if (!from(e, l, want)) fprintf(stderr, "%s\n   not %s\n", b, want);
	CHECK(from(e, l, want));
	while (e->mode != MODE_NORMAL || e->ks.visual) feed(e, KEY_ESC);
	for (; n < 400 && !from(e, l, was); n++) feed(e, 'u');
	CHECK(n < 400);
	while (n--) feed(e, 18);
	CHECK(from(e, l, want));
	core_free(e);
}

/* a repeat filled in at random (names typed or picked, a comma each, a
   typing error, one comma too many, a step back, none at all) says what a
   plain writer of the statement does */
static void repeats(int cases)
{
	static const char *const file = "create table orders (id int, line int, status int, done int, note int, u int)\n ";
	static const char *const col[] = { "id", "line", "status", "done", "note", "x9" };
	unsigned r = 7;
#define R(n) ((r = r * 1103515245 + 12345) >> 16) % (n)
	for (int c = 0; c < cases; c++) {
		char t[256], w[3][1024] = { "", "", "" }, want[4096];
		snprintf(t, sizeof t, "%s|", file);
		Editor *e = at(t, "updt");
		type(e, "<C-y>orders<Tab>");
		for (int g = 0; g < 2; g++) {
			int n = (int)R(6);
			if (!n) type(e, "<BS>");
			for (int i = 0; i < n; i++) {
				const char *k = col[R(6)];
				if (i) feed(e, ',');
				if (!(R(4))) type(e, "zq<BS><BS>");
				type(e, k);
				if (e->pum && !strcmp(e->pum[0].word, k) && R(2)) feed(e, 25);
				if (g) {
					sprintf(w[1] + strlen(w[1]), "%st.%s = @%s", i ? ",\n     " : "", k, k);
					sprintf(w[2] + strlen(w[2]), "%st.%s <> @%s", i ? "\n    or " : "", k, k);
				} else sprintf(w[0] + strlen(w[0]), "%st.%s = @%s", i ? "\n   and " : "", k, k);
			}
			if (n && R(3) == 0) type(e, ",,");   /* a comma twice is one */
			else if (n > 1 && R(3) == 0) type(e, "<S-Tab><Tab>");
			feed(e, KEY_TAB);
		}
		CHECK(e->mode == MODE_INSERT);
		snprintf(want, sizeof want, " update t\n set %s,\n     t.u = 1\n from orders t\n where %s\n   and (%s)\n", w[1], w[0], w[2]);
		wrote(e, 1, want, " \n");
	}
	/* *: each column the snippet does not write, but the table's own name
	   is none; decimal(1, 2) keeps its comma */
	Editor *e = at("create table status (id int, status int, u int, done int)\n |", "updt");
	type(e, "<C-y><C-n><CR>i<C-y><Tab>*<Tab>");
	wrote(e, 1, " update t\n set t.status = @status,\n     t.done = @done,\n     t.u = 1\n from status t\n where t.id = @id\n   and (t.status <> @status\n    or t.done <> @done)\n", " \n");
	e = at("create table orders (id int)\n |", "updt");
	type(e, "<C-y>orders<Tab>f(1,2),g<Tab><BS>*,h<Tab>");
	wrote(e, 1, " update t\n set t.id = @id,\n     t.h = @h,\n     t.u = 1\n from orders t\n where t.f(1,2) = @f(1,2)\n   and t.g = @g\n   and (t.id <> @id\n    or t.h <> @h)\n", " \n");
	/* a snippet in a blank: its blanks, its end, then the outer's next, the
	   blank's copy with it all */
	e = at("create table orders (id int)\n |", "iff");
	type(e, "<C-y>two<C-y>p<Tab>q<Tab>");
	CHECK(e->mode == MODE_INSERT);
	type(e, " or 1<Tab>updt<C-y>orders<Tab>a,b<Tab>c<Tab><Tab>");
	wrote(e, 1, " if p = q or 1\n     print 'p = q or 1' + update t\n     set t.c = @c,\n         t.u = 1\n     from orders t\n     where t.a = @a\n       and t.b = @b\n       and (t.c <> @c)\n", " \n");
	/* no names at an inner end: it is not a blank */
	e = at("create table w (a int, b)\n |", "updt");
	type(e, "<C-y>w<Tab><BS>");
	CHECK(!snip_insert(e, "two") && e->pum);
	type(e, "p<Tab>q<Tab>");
	CHECK(e->mode == MODE_INSERT && !e->pum);
	feed(e, KEY_ESC), core_free(e);
	/* a comma takes the name chosen in the popup */
	e = at("create table w (a int, b)\n |", "updt");
	type(e, "<C-y>w<Tab><C-n>,<C-n><C-n><CR>c<Tab>");
	wrote(e, 1, " update t\n set t.c = @c,\n     t.u = 1\n from w t\n where t.a = @a\n   and t.b = @b\n   and (t.c <> @c)\n", " \n");
	/* a number from outside in a repeat, another next to it; a comma amid a word is typed */
	e = at("create table w (a int, b)\n |", "star");
	type(e, "<C-y>w<Tab>ab<Left>,<Right>,c<Tab>d,f<Tab>");
	wrote(e, 1, " w: w.a,b, w.c@d, @f\n", " \n");
	e = at("create table w (a int, b)\n |", "star");
	type(e, "<C-y><C-n><C-y>");
	CHECK(from(e, 1, " a: a.col@col\n"));   /* a name taken, at once */
	type(e, "<Tab>a,c<Tab><BS><Tab>");
	wrote(e, 1, " a: a.a, a.c\n", " \n");
	/* keys that come faster than they are read: each blank's copies too */
	e = at("create table w (a int, b)\n |", "updt");
	type(e, "<C-y>w<Tab>");
	for (const char *k = "ab,cd\t"; *k; k++) snip_key(e, *k == '\t' ? KEY_TAB : *k, 1);
	type(e, "f<Tab>");
	wrote(e, 1, " update t\n set t.f = @f,\n     t.u = 1\n from w t\n where t.ab = @ab\n   and t.cd = @cd\n   and (t.f <> @f)\n", " \n");
	/* an inner repeat left empty goes too; a column of no type */
	e = at("create table w (a int, b)\n |", "iff");
	type(e, "<C-y>1<Tab>updt<C-y>w<Tab><BS><Tab>c<Tab><Tab>");
	wrote(e, 1, " if 1\n     print '1' + update t\n     set t.c = @c,\n         t.u = 1\n     from w t\n     where \n       and (t.c <> @c)\n", " \n");
	e = at("create table w (a int, b)\n |", "updt");
	type(e, "<C-y>w<Tab>a<Tab>*<Tab>");
	wrote(e, 1, " update t\n set t.b = @b,\n     t.u = 1\n from w t\n where t.a = @a\n   and (t.b <> @b)\n", " \n");
	/* snippet at the cursor, keys, a second snippet there, keys: the text */
	static const struct { const char *s, *k, *s2, *k2, *want; } more[] = {
		/* back from an empty name: it stays, to come back to */
		{ "insm", "orders<Tab>id,<S-Tab>", 0, 0, "insert into orders (id, ) values (@id, @, @qty)" },
		/* *: LINE is Line, idx is not id, @qty is not a blank's; a * after text is one */
		{ "insm", "orders<Tab>LINE,idx,*<Tab>", 0, 0, "insert into orders (LINE, idx, id, order_id) values (@LINE, @idx, @id, @order_id, @qty)" },
		{ "insm", "orders<Tab>q*<Tab>", 0, 0, "insert into orders (q*) values (@q*, @qty)" },
		/* tables are no columns */
		{ "drpt", "<BS>*<Tab>", 0, 0, "select * from *" },
		/* the blanks of a name that went are gone */
		{ "star", "w<Tab>k,<Tab><S-Tab>c<Tab>d<Tab>", 0, 0, "w: w.c@d" },
		/* more blanks than the name in a repeat; one in the name's placeholder */
		{ "trio", "w<Tab>c<Tab><Tab>1,d<Tab>int<Tab>2", 0, 0, "w(c int = 1; d int = 2)" },
		{ "deep", "q,r<Tab>1<Tab>2", 0, 0, "(q, r1) end2" },
		/* a repeat in a repeat is text */
		{ "nstr", "1<Tab>2<Tab>3<Tab>4", 0, 0, "1 2 ${3*; :3}4" },
		/* bare numbers in a placeholder: each its own text, in the placeholder */
		{ "inbl", "", 0, 0, "q bc b c" },
		{ "inbl", "z", 0, 0, "z b c" },
		/* a number from outside changes after a comma */
		{ "star", "w<Tab>c,d<S-Tab><S-Tab>v<Tab><Tab><Tab>f<Tab>", 0, 0, "v: v.c, v.d@f" },
		/* a snippet in the last blank, then the end */
		{ "iff", "c<Tab><BS>", "lone", "mm<Tab><Tab>k", "if c\n     print 'c' + mmk" },
		/* its repeat ends the blank, which grows with it */
		{ "iff", "<BS>", "star", "w<Tab>c<Tab>d,f<Tab><Tab>g", "if w: w.c@d, @f\n     print 'w: w.c@d, @f' + g" },
		/* the blank after a snippet's end is not in it */
		{ "lst", "1<Tab>2<Tab><BS>", "bigg", "4<Tab>5<Tab>6<Tab>q<S-Tab><S-Tab><S-Tab><S-Tab><S-Tab>k", "select 1, 6 5 4qk" },
		/* a snippet in another blank than the one being filled, before it or
		   after it, or from a word that starts before it, ends the outer */
		{ "lst", "1<Tab>22<Tab>3<Right>", "lone", "k<Tab><Tab>z", "select 1, 32k  z2" },
		{ "lst", "1<Tab>2<Tab>33<S-Tab>4<Left><Left>", "lone", "k<Tab><Tab>z", "select 1, 3k   z34" },
		{ "pref", "o<C-y>1<Tab>2<Tab><Tab>k", 0, 0, "1 = 2  k b" },
	};
	static const char *const two = "create table orders (id int, qty int, Line int, order_id int)\ncreate table w (c int, d int)\n |";
	for (size_t i = 0; i < sizeof more / sizeof *more; i++) {
		char want[256];
		e = at(two, "");
		CHECK(!snip_insert(e, more[i].s));
		type(e, more[i].k);
		if (more[i].s2) { CHECK(!snip_insert(e, more[i].s2)); type(e, more[i].k2); }
		snprintf(want, sizeof want, " %s\n", more[i].want);
		wrote(e, 2, want, " \n");
	}
	/* while a macro is recorded no list opens: * is typed, not the columns
	   of the last one, and a comma closes the one of the letters before it */
	e = at("create table orders (id int)\ncreate table w (c int)\nselect 1 from w where |", "");
	type(e, "c<C-e><Esc>qao");
	CHECK(!snip_insert(e, "insm"));
	type(e, "orders<Tab>*<Tab>");
	CHECK(from(e, 3, "insert into orders (*) values (@*, @qty)\n"));
	type(e, "<Esc>o");
	CHECK(!snip_insert(e, "insm"));
	type(e, "orders<Tab>i");
	CHECK(e->pum);
	feed(e, ',');
	CHECK(!e->pum);
	feed(e, KEY_ESC), feed(e, 'q'), core_free(e);
	puts("test_snip: a blank with several names or none, a snippet in a blank");
}

/* What the popup offers by where the cursor is in its statement (the
   formatter's statement tree), as SSMS's IntelliSense does, matched by
   word parts as nvim-cmp does */
static void complete(void)
{
	static const char *const file =
		"create table #t (id int, name varchar(10), primary key (id))\n"
		"insert into log (at, msg) values (1, 'a')\n"
		"select c.city from dbo.customers c join orders as o on o.cust = c.id\n"
		"declare @count int, @w table (a int)\n";
	char t[1024];
	/* after Q. the columns of Q's table, wherever the alias is given */
	snprintf(t, sizeof t, "%sselect c|, o.cust from customers c join orders o on 1 = 1", file);
	Editor *e = at(t, ".");
	offers(e, "city id");
	feed(e, KEY_ESC), core_free(e);
	snprintf(t, sizeof t, "%sselect #t|", file);
	e = at(t, ".");
	offers(e, "id name");
	feed(e, KEY_ESC), core_free(e);
	snprintf(t, sizeof t, "%sselect l| from log l", file);
	e = at(t, ".m");
	offers(e, "msg");
	feed(e, KEY_ESC), core_free(e);
	/* in an IF's condition (a leaf of the statement tree too) */
	snprintf(t, sizeof t, "%sif exists (select 1 from log l where l| = 1) print 1", file);
	e = at(t, ".");
	offers(e, "at msg");
	feed(e, KEY_ESC), core_free(e);
	/* a parenthesis at a table's place is no column list */
	static const char *const paren[] = { "update (select id from |", "delete from (select id from |", "select * from (|", "select * from (orders o join |" };
	for (int i = 0; i < 4; i++) {
		snprintf(t, sizeof t, "%s%s", file, paren[i]);
		e = at(t, "o");
		CHECK(e->pum && !strcmp(e->pum[0].word, "orders") && !strcmp(e->pum[0].kind, "Table"));
		feed(e, KEY_ESC), core_free(e);
	}
	/* an alias of no table: nothing */
	snprintf(t, sizeof t, "%sselect x|", file);
	e = at(t, ".");
	CHECK(!e->pum);
	feed(e, KEY_ESC), core_free(e);
	/* after FROM the file's tables only, a CTE too */
	snprintf(t, sizeof t, "%swith recent as (select 1 x) select * from |", file);
	e = at(t, "r");
	offers(e, "recent");
	feed(e, KEY_ESC), core_free(e);
	snprintf(t, sizeof t, "%sselect * from |", file);
	e = at(t, "o");
	offers(e, "orders openjson");
	feed(e, 25);
	size_t len;
	const unsigned char *l = core_line(e, e->win->line, &len);
	CHECK(len == 20 && !memcmp(l, "select * from orders", 20) && e->win->col == 20 && !e->pum);
	feed(e, KEY_ESC), core_free(e);
	/* Ctrl-Space: what fits where no word is typed yet; a word then filters it */
	snprintf(t, sizeof t, "%sselect * from |", file);
	e = at(t, "");
	feed(e, 0);
	CHECK(!strncmp(shown(e), "#t log customers orders @w ", 27) || (fprintf(stderr, "%s\n", shown(e)), 0));
	feed(e, 'l'), feed(e, 'o');
	offers(e, "log");
	feed(e, KEY_ESC), core_free(e);
	snprintf(t, sizeof t, "%sselect * from orders o where |", file);
	e = at(t, "");
	feed(e, 0);
	CHECK(!strncmp(shown(e), "o cust ", 7) || (fprintf(stderr, "%s\n", shown(e)), 0));
	feed(e, KEY_ESC), core_free(e);
	/* a * of a * of three, 15 deep: 14 million tables, not all read */
	char u[2048];
	int k = snprintf(u, sizeof u, "with c0 as (select 1 as one)");
	for (int i = 1; i < 16; i++) k += snprintf(u + k, sizeof u - (size_t)k, ", c%d as (select * from c%d a, c%d b, c%d d)", i, i - 1, i - 1, i - 1);
	snprintf(u + k, sizeof u - (size_t)k, " select x| from c15 x");
	long long t0 = loop_now();
	e = at(u, ".");
	CHECK(loop_now() - t0 < 2000000000LL);
	offers(e, "one");
	feed(e, KEY_ESC), core_free(e);
	/* tables of one name: each schema's own, in any case; the plain one, and
	   a variable's, after them not theirs */
	static const char *const two = "create table s1.t (a1 int)\ncreate table t (a0 int)\ncreate table s2.t (a2 int)\ndeclare @w table (q int)\n";
	static const char *const ask[][2] = { { "s1.t", "a1" }, { "S2.T", "a2" }, { "t", "a0" }, { "@w", "q" } };
	for (int i = 0; i < 4; i++) {
		snprintf(t, sizeof t, "%sselect * from %s as x where x|", two, ask[i][0]);
		e = at(t, ".");
		offers(e, ask[i][1]);
		feed(e, KEY_ESC), core_free(e);
	}
	/* a word Oracle and Db2 alone reserve is a plain name in T-SQL */
	e = at("create table w (leave int)\nselect w| from w", ".");
	offers(e, "leave");
	feed(e, KEY_ESC), core_free(e);
	/* a [ goes with the table picked, and stays before a word */
	e = at("create table [my tab] (id int)\nselect * from [|", "my");
	feed(e, 25);
	size_t ln;
	const unsigned char *lp = core_line(e, e->win->line, &ln);
	CHECK(ln == 22 && !memcmp(lp, "select * from [my tab]", 22));
	feed(e, KEY_ESC), core_free(e);
	e = at("select * from t [|", "wher");
	feed(e, 25);
	lp = core_line(e, e->win->line, &ln);
	CHECK(ln == 22 && !memcmp(lp, "select * from t [where", 22));
	feed(e, KEY_ESC), core_free(e);
	/* a PIVOT begun: no column of nothing's name */
	e = at("create table pv (id int)\nselect | from pv pivot (", "");
	feed(e, 0);
	for (int i = 0; i < e->npum; i++) CHECK(strcmp(e->pum[i].word, "[]") && strcasecmp(e->pum[i].word, "[pivot]"));
	feed(e, KEY_ESC), core_free(e);
	/* a table with its schema by its own name, though the schema starts it */
	e = at("create table ab.abc (id int)\nselect * from |", "abc");
	offers(e, "ab.abc");
	feed(e, KEY_ESC), core_free(e);
	/* @: the variables */
	snprintf(t, sizeof t, "%sset |", file);
	e = at(t, "@c");
	CHECK(!strcmp(e->pum[0].word, "@count") && !strcmp(e->pum[0].kind, "Variable") && !strstr(shown(e), " c"));
	feed(e, KEY_ESC), core_free(e);
	/* elsewhere: T-SQL's words, the exact one first, and the statement's
	   tables, aliases and their columns; snippets after them */
	snprintf(t, sizeof t, "%sselect | from orders o", file);
	e = at(t, "c");
	CHECK(strstr(shown(e), "cust") && !strstr(shown(e), "city"));
	feed(e, 'a'), feed(e, 's');
	offers(e, "case cast cascade");
	feed(e, KEY_ESC), core_free(e);
	e = typed("p.sql", "a");   /* the shorter first, reserved words and functions before the rest */
	CHECK(!strncmp(shown(e), "as abs ", 7));
	feed(e, KEY_ESC), core_free(e);
	e = typed("p.sql", "sel");
	offers(e, "select self selective");
	feed(e, KEY_ESC), core_free(e);
	e = typed("p.sql", "in");
	CHECK(!strcmp(e->pum[0].word, "in") && !strcmp(e->pum[0].kind, "Keyword"));
	feed(e, 'n');
	CHECK(!strcmp(e->pum[0].word, "inner"));
	feed(e, KEY_ESC), core_free(e);
	e = typed("p.sql", "pu");
	CHECK(!strcmp(e->pum[e->npum - 1].word, "pure"));
	feed(e, KEY_ESC), core_free(e);
	/* a keyword in the case typed: capitals stay capitals */
	e = typed("p.sql", "SELE");
	feed(e, 25);
	is(e, "SELECT\n");
	/* none while a macro is recorded: it would type the word without the pick */
	e = typed("p.sql", "");
	feed(e, KEY_ESC), feed(e, 'q'), feed(e, 'q'), feed(e, 'o'), feed(e, 's');
	CHECK(!e->npum && e->ks.recording == 'q');
	feed(e, KEY_ESC), feed(e, 'q'), feed(e, 'o'), feed(e, 's');
	CHECK(e->npum);
	feed(e, KEY_ESC), core_free(e);
	e = typed("p.sql", "Sele");
	feed(e, 25);
	is(e, "select\n");
	/* a word part, never a letter inside one (nvim-cmp) */
	e = typed("p.sql", "set");
	CHECK(!strstr(shown(e), "-"));
	feed(e, KEY_ESC), core_free(e);
	/* in a snippet Tab jumps, though a word typed in a placeholder opens
	   the popup */
	e = typed("p.sql", "two");
	feed(e, 25);
	feed(e, 's'), feed(e, 'e');
	CHECK(e->pum);
	feed(e, KEY_TAB);
	CHECK(!e->pum);
	feed(e, 'x');
	is(e, "se = x\n");
	/* and a word picked there goes to the blank's mirrors */
	e = typed("p.sql", "mirr");
	feed(e, 25);
	for (const char *k = "distin"; *k; k++) feed(e, *k);
	feed(e, 25), feed(e, KEY_TAB);
	is(e, "distinct = @distinct, b\n");
	/* a paste over a placeholder, selected as it is jumped to, replaces it
	   and typing goes on after it */
	e = typed("p.sql", "two");
	feed(e, 25);
	paste(e, "p,\nq");
	feed(e, 'x');
	is(e, "p,\nqx = b\n");
	/* one ending in a line break takes the next stop along */
	e = typed("p.sql", "two");
	feed(e, 25);
	paste(e, "p,\n");
	feed(e, KEY_TAB);
	feed(e, 'y');
	is(e, "p,\n = y\n");
	/* a paste is no letter typed, whatever its length: no popup */
	e = typed("p.sql", "s");
	CHECK(e->pum);
	char w[] = "                                                                                                s";
	paste(e, w + 1);   /* 96 bytes: KEY_PASTE_END + 96 ends in 'a' */
	CHECK(!e->pum);
	feed(e, KEY_ESC), core_free(e);
	/* a mirror typed in is written again: the cursor stays in the text,
	   its line gone or its line shorter */
	static const int in[2][3] = { { KEY_DOWN, KEY_ENTER }, { KEY_END, '@', '@' } };
	for (int i = 0; i < 2; i++) {
		e = at(" |", "mirr");
		feed(e, 25), feed(e, 'x'), feed(e, KEY_ENTER);
		for (int j = 0; j < 3 && in[i][j]; j++) feed(e, in[i][j]);
		CHECK(e->win->line == 2u - (unsigned)i && e->win->col == (i ? 5 : 1));
		is(e, " x\n = @x\n , b\n");
	}
	blanks();
	/* none in a comment or a string */
	e = typed("p.sql", "-- sel");
	CHECK(!e->pum);
	feed(e, KEY_ESC), core_free(e);
	e = typed("p.sql", "'sel");
	CHECK(!e->pum);
	feed(e, KEY_ESC), core_free(e);
	/* an empty word starts again: s, Backspace, then @ offers variables */
	snprintf(t, sizeof t, "%sset |", file);
	e = at(t, "s\177@c");
	CHECK(e->pum && !strcmp(e->pum[0].word, "@count"));
	feed(e, KEY_ESC), core_free(e);
	/* [x] needs its brackets with a space in x; a column of two tables
	   once; FROM @: table variables; after a schema its tables, the
	   schema no table */
	snprintf(t, sizeof t, "create table a ([My Col] int, total int)\ncreate table b (total int)\nselect | from a join b on 1 = 1");
	e = at(t, "My");
	feed(e, 25);
	size_t n;
	const unsigned char *line = core_line(e, e->win->line, &n);
	CHECK(n > 15 && !memcmp(line, "select [My Col] ", 16));
	feed(e, KEY_ESC), core_free(e);
	e = at(t, "tota");
	CHECK(e->npum > 2 && !strncmp(shown(e), "a.total b.total ", 16));
	for (int i = 2; i < e->npum; i++) CHECK(!strcmp(e->pum[i].kind, "Window"));   /* over them, and no more */
	feed(e, KEY_ESC), core_free(e);
	/* a reserved word keeps its brackets; a table comes with its schema,
	   dbo's without; two tables of one name keep their own columns */
	static const char *const shop = "create table sales.[Order] (id int, [Group] int)\ncreate table dbo.item (k int)\n"
	                                "create table sales.who (mine int)\ncreate table dbo.who (theirs int)\n";
	snprintf(t, sizeof t, "%sselect * from |", shop);
	e = at(t, "or");
	offers(e, "sales.[Order]");
	feed(e, KEY_BS), feed(e, KEY_BS), feed(e, 'w');
	offers(e, "who sales.who");
	feed(e, KEY_BS), feed(e, 'i');
	offers(e, "item");
	feed(e, KEY_ESC), core_free(e);
	snprintf(t, sizeof t, "%sselect * from sales|", shop);
	e = at(t, ".");
	offers(e, "[Order] who");
	feed(e, KEY_ESC), core_free(e);
	/* a table the file names twice, once */
	e = at("create table sales.who (mine int)\nselect * from sales.who a join |", "w");
	offers(e, "sales.who");
	feed(e, KEY_ESC), core_free(e);
	/* and one that needs brackets ranks as if it had none, also when the
	   [ is typed */
	e = at("create table s.[Order] (id int)\ncreate table s.orders (id int)\nselect * from s.|", "order");
	offers(e, "[Order] orders");
	feed(e, KEY_ESC), core_free(e);
	e = at("create table item ([Qty Left] int)\nselect * from item where |", "[qt");
	CHECK(!strcmp(e->pum[0].word, "[Qty Left]"));
	feed(e, 25);
	line = core_line(e, e->win->line, &n);
	CHECK(n == 35 && !memcmp(line, "select * from item where [Qty Left]", 35));
	feed(e, KEY_ESC), core_free(e);
	e = at("select * from item where [|]", "q");
	for (int i = 0; i < e->npum; i++) CHECK(strcmp(e->pum[i].word, "q"));   /* what is typed so far is no name */
	feed(e, KEY_ESC), core_free(e);
	e = at("create table item ([Qty Left] int)\nselect * from item where [|]", "q");
	feed(e, 't');
	CHECK(!strcmp(e->pum[0].word, "[Qty Left]"));
	feed(e, 25);
	line = core_line(e, e->win->line, &n);
	CHECK(n == 35 && !memcmp(line, "select * from item where [Qty Left]", 35));
	feed(e, KEY_ESC), core_free(e);
	/* what a name's characters ask of it: a digit first, a ], none for # */
	e = at("create table u ([1a] int, [a]]b] int, a# int, [_b] int, [@c] int)\nselect u| from u", ".");
	offers(e, "[1a] [a]]b] a# _b [@c]");
	feed(e, KEY_ESC), core_free(e);
	snprintf(t, sizeof t, "%sselect o| from sales.[Order] o", shop);
	e = at(t, ".");
	offers(e, "id [Group]");
	feed(e, KEY_ESC), core_free(e);
	snprintf(t, sizeof t, "%sselect w| from sales.who w", shop);
	e = at(t, ".");
	offers(e, "mine");
	feed(e, KEY_ESC), core_free(e);
	snprintf(t, sizeof t, "%sselect | from dbo.who", shop);
	e = at(t, "t");
	CHECK(strstr(shown(e), "theirs"));
	feed(e, KEY_BS), feed(e, 'm');
	CHECK(strstr(shown(e), "max") && !strstr(shown(e), "mine"));
	feed(e, KEY_ESC), core_free(e);
	snprintf(t, sizeof t, "%sselect * from |", file);
	e = at(t, "@");
	offers(e, "@w");
	feed(e, KEY_ESC), core_free(e);
	e = at(t, "dbo");
	CHECK(!e->pum);
	feed(e, '.');
	offers(e, "customers");
	feed(e, KEY_ESC), core_free(e);
	/* names typed a moment ago: the word's statement is read when it
	   starts */
	e = at("create table orders (id int, total int)\n |", "select * from orders o where o.");
	offers(e, "id total");
	feed(e, KEY_ESC), core_free(e);
	/* a word's list is the one made when it started */
	e = at("select * from |\n", "g");
	CHECK(!core_edit(e, 15, 0, " join gq x", 10));
	feed(e, 'q');
	CHECK(!e->pum);
	feed(e, KEY_ESC), core_free(e);
	/* the file's names come from its index, made again once typing pauses
	   (HOLD): until then a name deleted elsewhere still shows */
	e = at("create table gone (id int)\nselect * from |", "g");
	offers(e, "gone generate_series");
	feed(e, KEY_ESC);
	typing_pause();   /* the timer armed before the first word */
	CHECK(!core_edit(e, 0, 27, "", 0));
	feed(e, 'g'), feed(e, 'g'), feed(e, 'A');
	loop_once(0);   /* a key that edits nothing does not end the pause */
	for (const char *k = " join g"; *k; k++) feed(e, *k);
	CHECK(strstr(shown(e), "gone"));
	feed(e, KEY_ESC);
	typing_pause();
	feed(e, 'g'), feed(e, 'g'), feed(e, 'A');
	for (const char *k = " join g"; *k; k++) feed(e, *k);
	CHECK(!strstr(shown(e), "gone"));
	feed(e, KEY_ESC), core_free(e);
	/* a pause after WHERE (the index made again, its statement ending at
	   WHERE) keeps the statement's columns, as without one */
	e = at("select o.cust from orders o where |", "");
	typing_pause();
	feed(e, 'c');
	CHECK(strstr(shown(e), "cust"));
	feed(e, KEY_ESC), core_free(e);
	/* the review's cases: a word at its statement's end; FROM and a
	   column list end with their statement; a name once however often
	   used; @@ words no variables, and after @ the file's variables first,
	   no other words; DECLARE @t TABLE's columns; any case for a #temp;
	   FROM a, b; Q.name after SET is no schema; DELETE: tables and words;
	   a list made again after Esc */
	snprintf(t, sizeof t, "%sselect * from log l where l|", file);
	e = at(t, ".");
	offers(e, "at msg");
	feed(e, KEY_ESC), core_free(e);
	e = at("select 1 from t\nselect a, zz\nselect * from orders\nselect * from orders\nselect * from |\n", "z");
	CHECK(!e->pum);
	feed(e, KEY_BS), feed(e, 'o');
	offers(e, "orders openjson");
	feed(e, KEY_ESC), core_free(e);
	e = at("declare @a_long_variable_name int, @count int\nselect @@rowcount\nset |\n", "@");
	CHECK(!strcmp(e->pum[0].kind, "Variable") && !strcmp(e->pum[1].kind, "Variable") && !strcmp(e->pum[2].kind, "Function"));
	for (int i = 0; i < e->npum; i++) CHECK(e->pum[i].word[0] == '@' && (strcmp(e->pum[i].word, "@@rowcount") || !strcmp(e->pum[i].kind, "Function")));
	feed(e, KEY_ESC), core_free(e);
	snprintf(t, sizeof t, "%sselect @w|", file);
	e = at(t, ".");
	offers(e, "a");
	feed(e, KEY_ESC), core_free(e);
	snprintf(t, sizeof t, "%sselect #T|", file);
	e = at(t, ".");
	offers(e, "id name");
	feed(e, KEY_ESC), core_free(e);
	e = at("create table b (k int)\nselect * from a, b x where x|\n", ".");
	offers(e, "k");
	feed(e, KEY_ESC), core_free(e);
	e = at("update t set x = 1 where t.y = 2\nselect * from |\n", "y");
	CHECK(!e->pum);
	feed(e, KEY_ESC), core_free(e);
	e = at("create table fact (id int)\ndelete |\n", "f");
	CHECK(strstr(shown(e), " fact ") && strstr(shown(e), " from "));
	feed(e, KEY_ESC), core_free(e);
	e = at("select * from |\n", "q");
	CHECK(!e->pum);
	feed(e, KEY_ESC);
	CHECK(!core_edit(e, 15, 0, " join qq x", 10));
	feed(e, 'a'), feed(e, 'q');
	offers(e, "qq");
	feed(e, KEY_ESC), core_free(e);
	/* the index's statements move with the text: a statement moved back
	   still holds its aliases */
	e = at("create table gone (id int)\nselect * from gone x where |\n", "z");
	feed(e, KEY_ESC);
	CHECK(!core_edit(e, 0, 27, "", 0));
	feed(e, 'g'), feed(e, 'g'), feed(e, 'A');
	for (const char *k = " x."; *k; k++) feed(e, *k);
	offers(e, "id");   /* not z: what CREATE TABLE says goes before what a query uses */
	feed(e, KEY_ESC), core_free(e);
	e = at("create table gone (id int)\nwith r as (select 1 one) select * from r where |\n", "z");
	feed(e, KEY_ESC);
	CHECK(!core_edit(e, 0, 20, "", 0));
	feed(e, 'j'), feed(e, 'A');
	for (const char *k = " r."; *k; k++) feed(e, *k);
	offers(e, "one");
	feed(e, KEY_ESC), core_free(e);
	/* a bare name is a column of its statement's one table (Davy: d. after
	   join dom d showed nothing); not an alias, a variable, a function, Q
	   of Q.x, or a name in a statement of two tables */
	e = at("select name, x as total, count(*) cnt, isnull(y, 0) z, w tot, try_convert(int, t) from dbo.dom with (nolock)\n"
	       "where kind = @k order by name offset 0 rows fetch next 5 rows only\n"
	       "select n from app, dom\nupdate dom set a = 1, b = 2\nselect v = u from dom\n"
	       "select id, status from dom where kind = value order by id desc offset 10 rows\n"
	       "merge dom using app on 1 = 1 when matched then delete\nselect * from app a join dom d on d|\n", ".");
	offers(e, "name x y w t kind a b u id status value");
	feed(e, KEY_ESC), core_free(e);
	/* T-SQL's words the file uses rank with the reserved ones */
	e = at("declare @x int\nselect |\n", "in");
	CHECK(!strcmp(e->pum[1].word, "int"));
	feed(e, KEY_ESC), core_free(e);
	/* a statement's aliases are its own, an IF's condition is one */
	e = at("select * from orders o\nselect o.zz from t\nselect * from orders x where x|\n", ".");
	CHECK(!e->pum);
	feed(e, KEY_ESC), core_free(e);
	snprintf(t, sizeof t, "%sif exists (select 1 from log l where o| = 1) select * from customers o", file);
	e = at(t, ".");
	CHECK(!e->pum);
	feed(e, KEY_ESC), core_free(e);
	/* the index is not made again under an open popup, whose words are
	   in its pool */
	e = at("create table orders (id int)\nselect * from |\n", "or");
	offers(e, "orders");
	CHECK(!core_edit(e, 13, 0, "aaaa_", 5));   /* orders' place in the pool moves */
	typing_pause();
	feed(e, 25);
	line = core_line(e, e->win->line, &n);
	CHECK(n == 20 && !memcmp(line, "select * from orders", 20));
	feed(e, KEY_ESC), core_free(e);
	/* many names: the pool grows under the walk, and under a statement's
	   bare names becoming its table's columns */
	static char big[400000];
	int m = snprintf(big, sizeof big, "select ");
	for (int i = 0; i < 8000; i++) m += snprintf(big + m, sizeof big - (size_t)m, "bare_column_%d, ", i);
	snprintf(big + m, sizeof big - (size_t)m, "1 from some_table\nselect * from some_table t where t|");
	e = at(big, ".b");
	CHECK(e->npum == 8000);
	feed(e, KEY_ESC), core_free(e);
	m = snprintf(big, sizeof big, "select ");
	for (int i = 0; i < 8000; i++) m += snprintf(big + m, sizeof big - (size_t)m, "t.column_number_%d, ", i);
	snprintf(big + m, sizeof big - (size_t)m, "1 from some_table t where t|");
	e = at(big, ".c");
	CHECK(e->npum == 8000);
	feed(e, KEY_ESC), core_free(e);
	/* a word's first key reads its own statement, not the file after it */
	m = snprintf(big, sizeof big, "create table s (id int)\nselect t| from s t\nselect ");
	for (int i = 0; i < 8000; i++) m += snprintf(big + m, sizeof big - (size_t)m, "t.column_number_%d, ", i);
	snprintf(big + m, sizeof big - (size_t)m, "1 from some_table t");
	e = at(big, ".");
	long long best[2] = { 1000000000, 1000000000 };   /* of 5, for a busy machine */
	for (int f = 0; f < 2; f++) {   /* then in the file without it */
		for (int i = 0; i < 5; i++) {
			feed(e, KEY_BS), t0 = loop_now(), feed(e, '.');
			long long took = loop_now() - t0;
			offers(e, "id");
			if (took < best[f]) best[f] = took;
		}
		feed(e, KEY_ESC), core_free(e);
		if (!f) e = at("create table s (id int)\nselect t| from s t\n", ".");
	}
	CHECK(best[0] < 50 * best[1]);   /* 2 times it; 500 when read on to the end */
	puts("test_snip: the popup offers by the statement: columns, tables, variables, words, snippets");
}

/* text t in a new buffer called name, then keys k in Normal mode, then
   snippet s inserted as SPC i s does */
static Editor *inserted(const char *name, const char *t, const char *k, const char *s)
{
	static Editor e;
	char path[64];
	snprintf(path, sizeof path, "%s/%s", dir, name);
	CHECK(!core_open(&e, path));
	CHECK(!core_edit(&e, 0, 0, t, strlen(t)));
	while (*k) feed(&e, test_key(&k));
	CHECK(!snip_insert(&e, s));
	return &e;
}

/* the picker as drawn */
static const char *drawn(Editor *e)
{
	Grid g = { 0 };
	CHECK(!grid_resize(&g, 30, 100));
	tools_draw(e, &g);
	static char screen[30 * 401];
	screen[0] = 0;
	for (int r = 0; r < 30; r++, strcat(screen, "\n"))
		for (Cell *c = g.c + r * 100; c < g.c + (r + 1) * 100; c++) strncat(screen, (const char *)grid_text(c), c->len);
	grid_free(&g);
	return screen;
}

/* SPC i s: the list in the popup's order, a snippet at the cursor, and
   around the Visual area at its $0 (surround with) */
static void insert(int total)
{
	Editor *e = typed("x_proc_a.sql", "");
	const char *d, *b, *nm = snip_get(e, NULL, 0, 0, &d, &b);
	CHECK(nm && !strcmp(nm, "ghlp") && !strcmp(d, "h") && !strcmp(b, "H"));
	int i = 1;
	while (snip_get(e, NULL, 0, i, &d, &b)) i++;
	CHECK(i == total);
	CHECK(!strcmp(snip_get(e, "wr", 2, 0, &d, &b), "wrp") && !snip_get(e, "wr", 2, 1, &d, &b));
	is(e, "\n");
	/* ranked again for another buffer */
	e = typed("x_task_a.sql", "");
	CHECK(!strcmp(snip_get(e, "g", 1, 0, &d, &b), "gtsk"));
	CHECK(snip_insert(e, "nosuch") == -1);
	is(e, "\n");
	e = inserted("i.sql", "q", "", "pure");
	CHECK(e->mode == MODE_INSERT && e->win->col == 8);
	is(e, "SELECT 1q\n");
	e = inserted("i.sql", "x = 1", "$v", "wrp");
	is(e, "x = begin\n    1\nend\n");
	e = inserted("i.sql", "x", "v", "pure");   /* no $0: the area goes at the end */
	is(e, "SELECT 1x\n");
	/* never the text's last line break, as v$c */
	e = inserted("i.sql", "ab", "v$", "wrp");
	CHECK(core_lines(e) == 3);
	is(e, "begin\n    ab\nend\n");
	/* a block as its lines; a first line of blanks keeps them all */
	e = inserted("i.sql", "abc\ndef", "<C-v>j", "wrp");
	is(e, "begin\n    abc\n    def\nend\n");
	e = inserted("i.sql", "    \n    b", "Vj", "wrp");
	is(e, "    begin\n        \n        b\n    end\n");
	e = inserted("i.sql", "    a\n    b\nc", "Vj", "wrp");
	is(e, "    begin\n        a\n        b\n    end\nc\n");
	/* through the picker: the name typed, its description and body shown,
	   Enter puts it around the Visual area */
	static Editor pe;
	char path[64];
	snprintf(path, sizeof path, "%s/pick.sql", dir);
	CHECK(!core_open(&pe, path) && !core_edit(&pe, 0, 0, "1", 1));
	feed(&pe, 'v');
	CHECK(!tools_pick(&pe, PICK_SNIPPETS));
	for (const char *k = "wrp"; *k; k++) CHECK(tools_key(&pe, *k));
	const char *screen = drawn(&pe);
	CHECK(strstr(screen, "wrp w") && strstr(screen, "begin") && strstr(screen, "Ctrl-E edits, Ctrl-X deletes"));
	CHECK(tools_key(&pe, KEY_ENTER));
	is(&pe, "begin\n    1\nend\n");
	/* Enter at once takes the first: the file's group's */
	snprintf(path, sizeof path, "%s/x_proc_b.sql", dir);
	CHECK(!core_open(&pe, path));
	CHECK(!tools_pick(&pe, PICK_SNIPPETS) && tools_key(&pe, KEY_ENTER));
	is(&pe, "H\n");
	/* Enter takes the selected item, and a narrower prompt selects its
	   first again */
	snprintf(path, sizeof path, "%s/p.sql", dir);
	CHECK(!core_open(&pe, path));
	CHECK(!tools_pick(&pe, PICK_SNIPPETS) && tools_key(&pe, 'g') && tools_key(&pe, KEY_DOWN) && tools_key(&pe, KEY_ENTER));
	is(&pe, "H\n");
	CHECK(!core_open(&pe, path) && !tools_pick(&pe, PICK_SNIPPETS));
	for (int k = 0; k < 3; k++) CHECK(tools_key(&pe, KEY_DOWN));
	for (const char *k = "pure"; *k; k++) CHECK(tools_key(&pe, *k));
	CHECK(tools_key(&pe, KEY_ENTER));
	is(&pe, "SELECT 1\n");
	/* the popup's order with a prompt too: the group first, though dtz
	   is shorter */
	snprintf(path, sizeof path, "%s/x_task_b.sql", dir);
	CHECK(!core_open(&pe, path));
	CHECK(!tools_pick(&pe, PICK_SNIPPETS) && tools_key(&pe, 't') && tools_key(&pe, KEY_ENTER));
	is(&pe, "T\n");
	/* and the best match first (dtz starts with d, gdef comes first) */
	snprintf(path, sizeof path, "%s/p.sql", dir);
	CHECK(!core_open(&pe, path));
	CHECK(!tools_pick(&pe, PICK_SNIPPETS) && tools_key(&pe, 'd') && tools_key(&pe, KEY_ENTER));
	is(&pe, "C\n");
	puts("test_snip: SPC i s lists, inserts and surrounds");
}

/* keys in the snippet picker, k last */
static void picked(Editor *e, const char *q, int k)
{
	undo_close(e->buf->undo);   /* as SPC i s does, a map */
	CHECK(!tools_pick(e, PICK_SNIPPETS));
	while (*q) CHECK(tools_key(e, *q++));
	CHECK(tools_key(e, k));
}

/* the buffer's text from its first s on, "" when it is not there */
static const char *since(Editor *e, const char *s)
{
	static char b[1 << 20];
	b[text_read(e->buf->text, 0, b, sizeof b - 1)] = 0;
	const char *p = strstr(b, s);
	return p ? p : "";
}

/* The catalogue from the picker: a snippet made, used, edited and taken
   out, each a change to its buffer that is read once it is saved */
/* snip_name(): one name typed in its places, the blanks of a snippet before it
   gone */
static void named(void)
{
	Editor *e = at("ab ab ab|", "\x1b");
	snip_name(e, (size_t[]){ 6 }, 1, 2);
	snip_name(e, (size_t[]){ 3, 0 }, 2, 2);
	type(e, "xy<Esc>");
	is(e, "xy xy ab\n");
}

static void manage(void)
{
	static Editor e;
	static const char T[] = "\t if $1 = '}'\n\t    x  y \\\n end  it";
	const char *d, *b;
	char path[64], md[96];
	snprintf(path, sizeof path, "%s/m.sql", dir), snprintf(md, sizeof md, "%s/cfg/homeros/snippets/sql.md", dir);
	CHECK(!core_open(&e, path) && !core_edit(&e, 0, 0, T, sizeof T - 1));
	/* of the selection, named as typed though nothing matches: what the
	   syntax would read is escaped, the first line's indent is off them all, a line with less loses what it has.  The last
	   buffer's sideways scroll does not hide the name */
	type(&e, "Vjj");
	e.win->left = 5;
	picked(&e, "zz}q", KEY_ENTER);
	CHECK(e.ks.visual && !strcmp(e.buf->full, md) && !e.win->left && !strcmp(e.msg, ":w keeps the snippet"));
	CHECK(!strcmp(since(&e, "\n```sql\n-- zz"), "\n```sql\n-- zz}q : what it does\nif \\$1 = '\\}'\n   x  y \\\\\nend  it\n```\n"));
	type(&e, "zzif<Tab>an if<Tab>");
	CHECK(!strncmp(since(&e, "-- zzif"), "-- zzif : an if\nif", 18));
	/* listed once it is saved, without a restart; and it gives the text back */
	CHECK(!snip_get(&e, "zzif", 4, 0, &d, &b));
	type(&e, "<Esc>:w<CR>");
	CHECK(!core_edit_file(&e, path, 0));
	type(&e, "ggVGd");
	picked(&e, "zzif", KEY_ENTER);
	CHECK(!strcmp(since(&e, ""), "if $1 = '}'\n   x  y \\\nend  it\n"));
	type(&e, "<Esc>");
	/* Ctrl-E and Ctrl-X are for a snippet: New snippet keeps the picker open */
	picked(&e, "nosuch", 5);
	const char *s = drawn(&e);
	CHECK(strstr(s, "New snippet named as typed") && (s = strstr(s, "deletes")) && strspn(strchr(s, '\n') + 4, " ") == 78);   /* and shows no body */
	CHECK(tools_open() && tools_key(&e, 24) && tools_open() && tools_key(&e, KEY_ESC) && tools_key(&e, 'q') && !tools_open());
	/* Ctrl-E goes to its name, in Visual mode too */
	type(&e, "v");
	picked(&e, "zzif", 5);
	CHECK(!strcmp(e.buf->full, md) && !e.ks.visual && !e.win->col);
	type(&e, "A!<Esc>:w<CR>");
	CHECK(snip_get(&e, "zzif", 4, 0, &d, &b) && !strcmp(d, "an if!"));
	/* and to one without a description */
	picked(&e, "pure", 5);
	CHECK(!strncmp(since(&e, "") + core_line_start(&e, e.win->line), "-- pure\n", 8));
	/* the buffer's text counts, saved or not, and mirr does not name mirrq */
	picked(&e, "mirr", 5);
	type(&e, "weaq<Esc>");
	picked(&e, "mirr", 24);
	CHECK(*since(&e, "-- mirrq") && strstr(e.msg, "no snippet mirr"));
	type(&e, "u");
	/* Ctrl-X takes its block out with the blank line after it, and nothing
	   else; u brings it back; gone from the list once saved */
	picked(&e, "zzif", 5);
	type(&e, "Go<CR>pure<Esc>gg");
	picked(&e, "zzif", 24);
	CHECK(!*since(&e, "zzif") && !strcmp(since(&e, "-- ghlp"), "-- ghlp : h\nH\n```\n\npure\n"));
	CHECK(!strcmp(since(&e, "") + core_line_start(&e, e.win->line), "pure\n"));   /* the cursor where it was */
	type(&e, "u");
	CHECK(!strcmp(since(&e, "-- zzif"), "-- zzif : an if!\nif \\$1 = '\\}'\n   x  y \\\\\nend  it\n```\n\npure\n"));
	picked(&e, "zzif", 24);
	type(&e, ":w<CR>");
	CHECK(!snip_get(&e, "zzif", 4, 0, &d, &b) && snip_get(&e, "ghlp", 4, 0, &d, &b));
	/* no catalogue yet: its directory is made with it */
	snprintf(path, sizeof path, "%s/none", dir);
	CHECK(!setenv("XDG_CONFIG_HOME", path, 1) && !snip_get(&e, NULL, 0, 0, &d, &b));
	picked(&e, "", KEY_ENTER);
	CHECK(!strcmp(since(&e, ""), "```sql\n-- name : what it does\n\n```\n"));
	type(&e, "one<Tab>1<Tab>select 1;<Esc>:w<CR>");
	CHECK(!strcmp(snip_get(&e, NULL, 0, 0, &d, &b), "one") && !strcmp(b, "select 1;"));
	/* a catalogue that cannot be looked at (its directory is a file now):
	   the last list stays */
	CHECK(!setenv("XDG_CONFIG_HOME", md, 1) && !strcmp(snip_get(&e, NULL, 0, 0, &d, &b), "one"));
	puts("test_snip: SPC i s makes, edits and deletes snippets");
}

int main(int argc, char **argv)
{
	FILE *f = fopen(argc > 1 ? argv[1] : "src/snip/conform/recorded.txt", "r");
	CHECK(f);
	for (char *b; n < MAXC && (b = line(f)); n++) {
		body[n] = unescape(b);
		CHECK((pre[n] = line(f)) && (keys[n] = line(f)));
		unescape(pre[n]);
		if (argc == 1) CHECK((want[n] = line(f)));
	}
	fclose(f);
	CHECK(mkdtemp(dir));
	char cfg[64], md[96];
	snprintf(cfg, sizeof cfg, "%s/cfg", dir);
	snprintf(md, sizeof md, "%s/homeros/snippets/sql.md", cfg);
	setenv("XDG_CONFIG_HOME", cfg, 1);
	file_mkdirs(md);
	FILE *c = fopen(md, "w");
	CHECK(c);
	/* written as Windows saves it (CRLF), so the bodies' line breaks pass
	   file_eol(); then a block with no description, one with no name line
	   and one in another language, which are no snippets (no name holds a,
	   x or é, which the cases type: no popup opens there) */
	for (int i = 0; i <= n; i++) {
		static char b[1 << 17];
		if (i < n) snprintf(b, sizeof b, "```sql\n-- s%04d : case %d\n%s\n```\n", i, i, body[i]);
		else strcpy(b, "```sql\n-- pure\nSELECT 1\n```\n```sql\nno name\n```\n```text\n-- notsql : x\nY\n```\n"
		               "```sql\n-- mirr : m\n${1:a} = @${1:a}, ${2:b}\n```\n```sql\n-- two : t\n${1:a} = ${2:b}\n```\n```sql\n-- insr : i\ndeclare @${2:c} int; insert into ${1:t} (${2:c}) $0\n```\n```sql\n-- vari : v\nset ${1:@var} = 1\n```\n```sql\n-- updt : u\nupdate t\nset ${3*,\\n    :t.${3:col} = @${3:col}},\n    t.u = 1\nfrom ${1:tab} t\nwhere ${2*\\n  and :t.${2:key} = @$2}\n  and (${3*\\n   or :t.${3:col} <> @${3:col}})\n```\n"
		               "```sql\n-- star : r\n${1:tab}: ${2*, :$1.${2:col}}${3*, :@${3:col}}\n```\n"
		               "```sql\n-- iff : f\nif ${1:cond}\n    print '$1' + ${2:it}\n```\n```sql\n-- lst : l\nselect ${1:a}, ${3:c}${2:b}\n```\n```sql\n-- wrp : w\nbegin\n\t$0\nend\n```\n"
		               "```sql\n-- insm : i\ninsert into ${1:tab} (${2*, :${2:col}}) values (${2*, :@${2:col}}, @qty)\n```\n```sql\n-- trio : t\n${1:tab}(${2*; :${2:p} ${3:int} = ${4:v}})\n```\n```sql\n-- bigg : b\n${1001:b} ${1000:c} ${1:d}\n```\n```sql\n-- lone : l\n${1:p}\n```\n```sql\n-- drpt : d\nselect * from ${1*, :${1:t}}\n```\n```sql\n-- inbl : i\n${1:q $2$3} ${2:b} ${3:c}\n```\n```sql\n-- deep : d\n(${1*, :${1:n${2:c}}}) end\n```\n```sql\n-- pref : p\ntw${1:n} ${2:b}\n```\n```sql\n-- nstr : n\n${1:p} ${2*, :${2:q} ${3*; :${3:z}}}\n```\n"
		               "## 6. Task (default)\n```sql\n-- gtsk : t\nT\n```\n## 2. Default\n```sql\n-- gdef : d\nD\n```\n"
		               "## 3. Context (`@<task>_type`)\n```sql\n-- dtz : c\nC\n```\n"
		               "## 11. Shared helpers\n```sql\n-- ghlp : h\nH\n```\n");
		for (char *p = b; *p; p++) fputs(*p == '\n' ? "\r\n" : (char[]){ *p, 0 }, c);
	}
	CHECK(!fclose(c));
	int bad = 0;
	for (int i = 0; i < n; i++) {
		static char got[1 << 16];
		run(i, got, sizeof got);
		if (argc > 1) puts(got);
		else if (strcmp(got, want[i])) {
			if (bad++ < 5) fprintf(stderr, "case %d: keys %s\n  nvim %s\n  ours %s\n", i, keys[i], want[i], got);
		}
	}
	if (argc == 1) {
		printf("test_snip: %d of %d recorded vim.snippet cases differ\n", bad, n);
		CHECK(!bad);
		quiet();
		popup();
		groups();
		insert(n + 22);
		repeats(200);
		complete();
		manage();
		named();
	}
	return 0;
}
