/* requirements (design/FEATURES.md): F2.2 */
/* Package 13 and its keys: the places a server names (lsp_locs), the keys
   that ask for them (C-] grr gri grt gO, and grc grC for calls: what the server is asked, what is
   said, the list or the jump and C-o back) and the diagnostic jumps ("]d"
   "[d" "]D" "[D", C-o back) and K's float, against what Neovim made of the same answers
   and diagnostics (tests/test_lsp_locs.py recorded them; it is also the
   fake server here, logging what it is asked).  usage: test_lsp_locs [FILE] */
#include <limits.h>
#include <signal.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include "check.h"
#include "core.h"
#include "file.h"
#include "keys.h"
#include "loop.h"
#include "lsp.h"
#include "snip.h"
#include "tools.h"
#include "json.h"

static Jtok *tk;
static int ntk;
static char line[1 << 20], dir[] = "/tmp/lsp_locsXXXXXX", sub[PATH_MAX + 32], logf[PATH_MAX + 32];

static char *str(const char *m, int i)
{
	char *b = malloc(tk[i].z - tk[i].a + 1);
	CHECK(b);
	json_str(m, tk, i, b);
	return b;
}

/* the places as one text, a line each: file, line, col, text, tab apart */
static Str got;
static int done;
static void places(void *ctx, const LspLoc *v, int n)
{
	(void)ctx;
	got.n = 0;
	str_add(&got, "", 0);
	for (int i = 0; i < n; i++)
		str_addf(&got, "%s\t%zu\t%zu\t%s\n", strncmp(v[i].path, sub, strlen(sub)) ? v[i].path : v[i].path + strlen(sub),
		         v[i].line + 1, v[i].col + 1, v[i].text);
	done = 1 + (n < 0);
}

/* keys typed, then (ask) the loop until the answer to what they asked has
   changed something, unless they said something at once (C-] without a
   keyword), 10 s at most */
static void type(Editor *e, const char *k, int ask)
{
	e->msg[0] = 0;
	for (const char *c = k; *c; c++) keys_input(e, (unsigned char)*c, c[1] != 0);
	core_changed = 0;
	for (int t = 0; ask && t < 1000 && !core_changed && !e->msg[0]; t++) loop_once(10);
}

/* the file, as Neovim's ":." (dir/ off), line and column after the keys */
static void here(const Editor *e)
{
	const char *p = e->buf->path ? e->buf->path : "";
	str_addf(&got, "%s %zu %zu\n", strncmp(p, dir, strlen(dir)) ? p : p + strlen(dir) + 1, e->win->line, e->win->col);
}

static char *log_read(size_t *n)
{
	char *t = NULL;
	FileId id;
	CHECK(!file_load(logf, &t, n, &id) && (t = realloc(t, *n + 1)));
	t[*n] = 0;   /* it is searched as a string */
	return t;
}

/* the requests cancelled so far, each an id on a line of its own */
static int cancels(void)
{
	char p[PATH_MAX + 40];
	int n = 0;
	snprintf(p, sizeof p, "%s.cancel", logf);
	FILE *f = fopen(p, "r");
	for (int c; f && (c = getc(f)) != EOF; ) n += c == '\n';
	if (f) fclose(f);
	return n;
}

static int indented;   /* a list's text had indent (the list shows it without) */

/* the lines of the log after n0, each as recorded (the case's directory
   ROOT/) */
static void log_since(Str *o, size_t n0)
{
	size_t n;
	char *l = log_read(&n);
	str_add(o, l + n0, n - n0);
	free(l);
}

/* a buffer's text as Neovim's lines joined (no last line break) */
static void text_of(Str *o, const Buf *b)
{
	size_t n = text_len(b->text);
	char *t = malloc(n + 1);
	CHECK(t && text_read(b->text, 0, t, n) == n);
	str_add(o, t, n && t[n - 1] == '\n' ? n - 1 : n);
	free(t);
}

/* e->msg with the case's directory as Neovim's ROOT/ */
static void said(Str *o, const Editor *e)
{
	char uri[PATH_MAX + 64];
	snprintf(uri, sizeof uri, "file://%s", sub);
	for (const char *m = e->msg, *u; *m; m = u + strlen(uri)) {
		if (!(u = strstr(m, uri))) { str_addz(o, m); break; }
		str_add(o, m, (size_t)(u - m));
		str_addz(o, "ROOT/");
	}
}

/* an Insert-mode key as main.c gives it: to the popup first */
static void feed(Editor *e, int k)
{
	if (e->ks.pending || !snip_key(e, k, 0)) keys_feed(e, k, 0);
	for (int t = 0; t < 5; t++) loop_once(10);
}

/* the titles code actions offered */
static Str titles;
static void offered(void *ctx, const char *const *t, int n)
{
	(void)ctx;
	titles.n = 0;
	str_add(&titles, "", 0);
	for (int i = 0; i < n; i++) str_addf(&titles, "%s\n", t[i]);
	done = 1;
}

/* The case's key at its cursor, against what Neovim did: what the server
   was asked, what was said, the list and the cursor in it, or where the
   key went and where C-o goes back */
static int key_case(Editor *e, const char *m)
{
	int cur = json_get(m, tk, 0, "cur"), ls = json_get(m, tk, 0, "list"), caps = json_get(m, tk, 0, "caps");
	core_goto(e, (size_t)json_int(m, tk, json_at(tk, cur, 0)), (size_t)json_int(m, tk, json_at(tk, cur, 1)));
	char *k = str(m, json_get(m, tk, 0, "key")), *msg = str(m, json_get(m, tk, 0, "msg"));
	size_t n0, n1;
	free(log_read(&n0));
	type(e, strncmp(k, "<C-]>", 5) ? k : "\x1d", 1);
	if (!strncmp(k, "<C-]>", 5) && k[5]) type(e, k + 5, 0);   /* then n: the guess is the last search pattern */
	Str want = { 0 };
	str_add(&want, "", 0);
	for (int i = 0, x; (x = json_at(tk, json_get(m, tk, 0, "req"), i)) >= 0; i++) { char *r = str(m, x); str_addf(&want, "%s\n", r); free(r); }
	str_addf(&want, "%s\n", msg);
	char *l = log_read(&n1);
	got.n = 0;
	/* a file's info line, which :messages does not keep, aside; names
	   relative to the directory, as recorded */
	char *d = strstr(e->msg, dir);
	if (d) memmove(d, d + strlen(dir) + 1, strlen(d + strlen(dir)));
	str_addf(&got, "%.*s%s\n", (int)(n1 - n0), l + n0, e->msg[0] == '"' ? "" : e->msg);
	free(l);
	if (ls >= 0) {
		for (int i = 0, x; (x = json_at(tk, ls, i)) >= 0; i++) {
			char *f = str(m, json_at(tk, x, 0)), *t = str(m, json_at(tk, x, 3)), *u = t;
			indented |= *u == ' ' || *u == '\t';
			while (*u == ' ' || *u == '\t') u++;
			str_addf(&want, "%s:%ld:%ld: %s\n", f, json_int(m, tk, json_at(tk, x, 1)), json_int(m, tk, json_at(tk, x, 2)), u);
			free(f); free(t);
		}
		str_addf(&want, "%ld\n", json_int(m, tk, json_get(m, tk, 0, "row")));
		size_t len = text_len(e->buf->text);
		char *have = malloc(len + 1);
		CHECK(have && text_read(e->buf->text, 0, have, len) == len);
		str_addf(&got, "%.*s%zu\n", (int)len, have, e->win->line);
		free(have);
		CHECK(e->buf->nomodifiable && !core_close(e, 1));
	} else {
		for (int w = 0; w < 2; w++) {
			int a = json_get(m, tk, 0, w ? "back" : "at");
			char *f = str(m, json_at(tk, a, 0));
			str_addf(&want, "%s %ld %ld\n", f, json_int(m, tk, json_at(tk, a, 1)), json_int(m, tk, json_at(tk, a, 2)));
			free(f);
			here(e);
			if (!w) type(e, "\x0f", 0);
		}
	}
	if (caps >= 0) {
		char *c = str(m, caps), *t = NULL, init[sizeof logf + 8];
		size_t n;
		FileId id;
		snprintf(init, sizeof init, "%s.init", logf);
		CHECK(!file_load(init, &t, &n, &id));
		str_addf(&want, "%s\n", c);
		str_add(&got, t, n);
		free(c); free(t);
	}
	int bad = strcmp(got.s, want.s) != 0;
	if (bad) fprintf(stderr, "case %ld (%s):\nnvim:\n%score:\n%s", json_int(m, tk, json_get(m, tk, 0, "k")), k, want.s, got.s);
	str_free(&want);
	free(k); free(msg);
	return bad;
}

/* SPC s s and the case's query typed into the picker at once: the list it shows
   is Neovim's vim.lsp.buf.workspace_symbol() list, of the kinds snacks'
   lsp_symbols filter keeps, each its text and file, and Enter goes to the
   first; the server was last asked what Neovim asked */
static Grid wg;
/* the picker's list rows, drawn */
static void rows(Editor *e, Str *have)
{
	if (!wg.rows) CHECK(!grid_resize(&wg, 24, 80));
	tools_draw(e, &wg);
	for (int y = 0; y < wg.rows; y++) {
		char row[1024];
		size_t n = 0;
		for (int c = 0; c < wg.cols && n + 8 < sizeof row; c++) { const Cell *x = &wg.c[y * wg.cols + c]; memcpy(row + n, grid_text(x), x->len); n += x->len; }
		row[n] = 0;
		char *a = strstr(row, "\xe2\x94\x82 ["), *z = a ? strstr(a + 3, "\xe2\x94\x82") : NULL;   /* the list's │ */
		if (!z) continue;
		while (z[-1] == ' ') z--;
		str_addf(have, "%.*s\n", (int)(z - a - 4), a + 4);
	}
}

static char first[PATH_MAX + 64];   /* where the case's Enter went */
/* the files' picker (SPC f f) as drawn, after its list is in, down to the line under its title, prompt and count: which
   files its list shows first is in the finder's order, which differs from run to run (review of PR 264) */
static void files_shown(Editor *e, Str *have)
{
	Str last = { 0 };
	type(e, " ff", 0);
	/* drawn once the count stops changing for 300 ms (the finder runs as a child: under load it takes longer) */
	for (int same = 0, t = 0; same < 3 && t < 100; t++) {
		loop_once(100);
		have->n = 0;
		tools_draw(e, &wg);
		for (int i = 0; i < wg.rows * wg.cols && !(i % wg.cols == 0 && have->n && strstr(have->s, "\xe2\x94\x9c")); i++) str_add(have, (const char *)grid_text(&wg.c[i]), wg.c[i].len);
		same = last.n == have->n && !memcmp(last.s, have->s, have->n) ? same + 1 : 0;
		last.n = 0, str_add(&last, have->s, have->n);
	}
	str_add(have, "", 1);
	str_free(&last);
	tools_key(e, 0x1b), tools_key(e, 0x1b);
}
static int wsym_case(Editor *e, const char *m)
{
	char *q = str(m, json_get(m, tk, 0, "query"));
	int ls = json_get(m, tk, 0, "list"), bad = 0;
	size_t n0;
	free(log_read(&n0));
	type(e, " ss", 0);   /* asks for "" at once; typed before its answer, each answer but the last is dropped */
	core_changed = 0;
	for (const char *c = q; *c; c++) CHECK(tools_key(e, (unsigned char)*c));
	for (int t = 0; t < 1000 && !core_changed; t++) loop_once(10);
	for (int t = 0; t < 20; t++) loop_once(10);
	Str want = { 0 }, have = { 0 };
	str_add(&want, "", 0); str_add(&have, "", 0);
	char *r = str(m, json_at(tk, json_get(m, tk, 0, "req"), 0));
	str_addf(&want, "%s\n", r);
	free(r);
	size_t n1;
	char *l = log_read(&n1);
	const char *last = l + n0;
	for (const char *x = l + n0; x < l + n1; x = strchr(x, '\n') + 1) last = x;
	str_add(&have, last, (size_t)(l + n1 - last));
	free(l);
	long fl = -1, fc = 0;
	char ff[PATH_MAX] = "";
	for (int i = 0, x; ls >= 0 && (x = json_at(tk, ls, i)) >= 0; i++) {
		char *f = str(m, json_at(tk, x, 0)), *t = str(m, json_at(tk, x, 3)), k[40];
		snprintf(k, sizeof k, " %.*s ", (int)strcspn(t + 1, "]"), t + 1);
		if (strstr(" Class Constructor Enum Field Function Interface Method Module Namespace Package Property Struct Trait ", k)) {
			str_addf(&want, "%s %s\n", t, f);
			if (fl < 0) fl = json_int(m, tk, json_at(tk, x, 1)) - 1, fc = json_int(m, tk, json_at(tk, x, 2)) - 1, snprintf(ff, sizeof ff, "%s", f);
		}
		free(f); free(t);
	}
	Str list = { 0 };
	str_add(&list, "", 0);
	rows(e, &list);
	str_add(&have, list.s, list.n);
	tools_key(e, '\r');
	size_t g0 = got.n;
	/* symbols_to_items() takes another file's column from the current
	   buffer's line; snacks reads it in the symbol's own file, as here */
	if (fl >= 0) {
		here(e);
		char *sp = strrchr(got.s + g0, ' ');
		/* a place past the file's end: its last line (nvim_win_set_cursor()'s) */
		char *t = str(m, json_get(m, tk, json_get(m, tk, 0, "files"), strchr(ff, '/') + 1));
		long nl = 0;
		for (const char *c = t; c && *c; c++) nl += *c == '\n' || (*c == '\r' && c[1] != '\n');
		if (t && *t && t[strlen(t) - 1] != '\n' && t[strlen(t) - 1] != '\r') nl++;
		if (fl >= nl) fl = nl ? nl - 1 : 0, fc = atol(sp + 1);
		free(t);
		if (strcmp(ff + strlen(ff) - 4, "/m.c")) fc = atol(sp + 1);
		snprintf(first, sizeof first, "%.*s", (int)(got.n - g0), got.s + g0);
		str_addf(&want, "%s %ld %ld\n", ff, fl, fc), str_add(&have, got.s + g0, got.n - g0), got.n = g0;
	}
	/* once: asked in m.c, closed, asked in z.c before the first answer
	   came: that answer is dropped (lsp.h), not added to the list */
	static int stale;
	if (!stale && fl >= 0 && *q) {
		stale = 1;
		char z[PATH_MAX];
		snprintf(z, sizeof z, "%s/%ld/z.c", dir, json_int(m, tk, json_get(m, tk, 0, "k")));
		FILE *o = fopen(z, "w");
		CHECK(o && !fclose(o));
		type(e, " ss", 0);
		for (const char *c = q; *c; c++) CHECK(tools_key(e, (unsigned char)*c));
		tools_key(e, 0x1b), tools_key(e, 0x1b);
		CHECK(!core_edit_file(e, z, 0) && e->buf->lsp);
		type(e, " ss", 0);
		for (const char *c = q; *c; c++) CHECK(tools_key(e, (unsigned char)*c));
		for (int t = 0; t < 100; t++) loop_once(10);
		Str again = { 0 };
		str_add(&again, "", 0);
		rows(e, &again);
		if (strcmp(again.s, list.s)) bad = 1, fprintf(stderr, "SPC s s asked again in another file:\n%s", again.s);
		str_free(&again);
		tools_key(e, 0x1b), tools_key(e, 0x1b);
	}
	/* once, on a case of two items or more, the picker's guards (review of PR 222: M10, M27, M9) */
	static int guards;
	if (!guards && fl >= 0 && *q && strchr(list.s, '\n') != strrchr(list.s, '\n')) {
		guards = 1;
		char cf[PATH_MAX + 40], mc[PATH_MAX];
		snprintf(mc, sizeof mc, "%s/%ld/m.c", dir, json_int(m, tk, json_get(m, tk, 0, "k")));
		CHECK(!core_edit_file(e, mc, 0) && e->buf->lsp);   /* Enter went to the symbol's file, which may have no server */
		struct stat c0, c1;
		snprintf(cf, sizeof cf, "%s.cancel", logf);
		c0.st_size = stat(cf, &c0) ? 0 : c0.st_size;
		/* a selection moved down, then the query typed anew: Enter goes to the new answer's first */
		type(e, " ss", 0);
		for (const char *c = q; *c; c++) CHECK(tools_key(e, (unsigned char)*c));
		for (int t = 0; t < 100; t++) loop_once(10);
		CHECK(tools_key(e, KEY_DOWN) && tools_key(e, KEY_BS) && tools_key(e, (unsigned char)q[strlen(q) - 1]));
		for (int t = 0; t < 100; t++) loop_once(10);
		size_t g1 = got.n;
		tools_key(e, '\r'), here(e);
		if (strcmp(got.s + g1, first)) bad = 1, fprintf(stderr, "SPC s s: Enter after Down and the query anew went to %s, not %s", got.s + g1, first);
		got.n = g1;
		/* the query before the last cancelled when the last is asked ($/cancelRequest, as Neovim's client) */
		if (stat(cf, &c1) || c1.st_size <= c0.st_size) bad = 1, fprintf(stderr, "SPC s s: no earlier query cancelled\n");
		/* asked, closed and the files' picker opened before the answer: the files' picker as it is without */
		Str files = { 0 }, after = { 0 };
		files_shown(e, &files);
		type(e, " ss", 0);
		for (const char *c = q; *c; c++) CHECK(tools_key(e, (unsigned char)*c));
		tools_key(e, 0x1b), tools_key(e, 0x1b);
		files_shown(e, &after);
		if (strcmp(files.s, after.s)) bad = 1, fprintf(stderr, "SPC s s: its answer in the files' picker\n");
		str_free(&files), str_free(&after);
	}
	bad |= strcmp(have.s, want.s) != 0;
	if (bad) fprintf(stderr, "case %ld (SPC s s %s):\nnvim:\n%score:\n%s", json_int(m, tk, json_get(m, tk, 0, "k")), q, want.s, have.s);
	str_free(&want); str_free(&have); str_free(&list); free(q);
	return bad;
}

/* Once, on a case with places: SPC m a opens clangd's other file and C-o
   goes back; with a list in :make's window a write does not run the :make
   it showed before, after :make again it does */
static int keyed;
static void keyed_case(Editor *e)
{
	Buf *from = e->buf;
	size_t l0 = e->win->line, c0 = e->win->col;
	type(e, " ma", 1);
	CHECK(e->buf->path && !strcmp(e->buf->path + strlen(e->buf->path) - 4, "/o.c"));
	type(e, "\x0f", 0);
	CHECK(e->buf == from && e->win->line == l0 && e->win->col == c0);
	CHECK(!tools_make(e, "echo $$") && e->buf == from);
	for (int i = 0; i < 50; i++) loop_once(10);   /* its output, before grr's answer */
	type(e, "grr", 1);
	CHECK(e->buf != from && e->buf->nomodifiable);
	Buf *list = e->buf;
	size_t n = text_len(list->text);
	tools_written(e, from);
	for (int i = 0; i < 20; i++) loop_once(10);
	CHECK(text_len(list->text) == n);
	CHECK(!core_close(e, 1) && e->buf == from && !tools_make(e, NULL));
	for (int i = 0; i < 50; i++) loop_once(10);
	char *a = malloc(text_len(list->text) + 1), *b;
	CHECK(a && text_read(list->text, 0, a, text_len(list->text)) == text_len(list->text));
	a[text_len(list->text)] = 0;
	tools_written(e, from);
	for (int i = 0; i < 50; i++) loop_once(10);
	b = malloc(text_len(list->text) + 1);
	CHECK(b && text_read(list->text, 0, b, text_len(list->text)) == text_len(list->text));
	b[text_len(list->text)] = 0;
	CHECK(strstr(a, "echo $$") && strcmp(a, b));
	free(a); free(b);
	/* C-] where no server is: E426 (Neovim's last line, after E433 "No
	   tags file"; run) */
	FILE *t = fopen("t.txt", "w");
	CHECK(t && fputs("x = bar(1);\n", t) >= 0 && !fclose(t) && !core_edit_file(e, "t.txt", 0) && !e->buf->lsp);
	core_goto(e, 0, 5);
	type(e, "\x1d", 0);
	CHECK(!strcmp(e->msg, "E426: Tag not found: bar"));
	/* SPC m a is a map in a C++ file too (no server here: it asks none);
	   unmapped, Space would move right */
	t = fopen("t.cc", "w");
	CHECK(t && fputs("x = bar(1);\n", t) >= 0 && !fclose(t) && !core_edit_file(e, "t.cc", 0));
	core_goto(e, 0, 0);
	type(e, " ma", 0);
	CHECK(e->win->col == 0);
	/* and none in another file: Space moves right, m a sets a mark */
	CHECK(!core_edit_file(e, "t.txt", 0));
	core_goto(e, 0, 0);
	type(e, " ma", 0);
	CHECK(e->win->col == 1 && e->buf->mark[0].set);
	core_goto(e, 0, 5);
	/* a place in a modified buffer's own file: the jump, not :e's E37 */
	type(e, "A;\x1b", 0);
	tools_locs(e, &(LspLoc){ e->buf->path, NULL, 0, 2, 0, 0 }, 1, 0);
	CHECK(core_modified(e->buf) && e->win->line == 0 && e->win->col == 2 && !e->msg[0]);
	keyed = 1;
}

/* the texts of the files object tx names, as they are now: "" for one not open */
static void texts(Editor *e, Str *was, const char *line, int tx)
{
	for (int i = 0, key = tx + 1; tx >= 0 && i < tk[tx].n; i++, key = tk[tk[key].end].end) {
		char *name = str(line, key), path[2 * PATH_MAX];
		CHECK(i < 4);
		snprintf(path, sizeof path, "%s%s", sub, name);
		Buf *b = core_buf_path(e, path);
		was[i].n = 0;
		if (b) text_of(&was[i], b);
		str_add(&was[i], "", 0);
		free(name);
	}
}

/* Nearly all of a case is waiting (its server's start, the loop's quiet
   turns), so PARTS processes take the cases in turn, each with its own
   server and directory; the first that fails stops the others.  Returns
   the number of the part to run; the process that waits never does.  A part
   that passes exits with PASSED and the kinds of case it saw, which all
   parts together must have seen, however the recorded file is ordered. */
enum { PARTS = 4, KEYED = 1, LIST = 2, INDENTED = 4, PASSED = 64 };
static int part(void)
{
	pid_t pid[PARTS];
	int st, seen = 0;
	for (int i = 0; i < PARTS; i++) if (!(pid[i] = fork())) return i; else CHECK(pid[i] > 0);
	for (int i = 0; i < PARTS; i++) {
		CHECK(wait(&st) > 0);
		if (WIFEXITED(st) && (WEXITSTATUS(st) & ~(KEYED | LIST | INDENTED)) == PASSED) { seen |= WEXITSTATUS(st); continue; }
		for (int j = 0; j < PARTS; j++) kill(pid[j], SIGKILL);
		exit(1);
	}
	CHECK(seen == (PASSED | KEYED | LIST | INDENTED));
	exit(0);
}

static void no_answer(void *left, const LspItem *v, int n, int incomplete) { (void)v; ((int *)left)[0] = n, ((int *)left)[1] = incomplete; }

int main(int argc, char **argv)
{
	int mine = part(), ncase = 0;
	static Editor e;
	const char *path = argc > 1 ? argv[1] : "tests/test_lsp_locs.txt";
	static char py[PATH_MAX], txt[PATH_MAX], file[PATH_MAX + 64];
	CHECK(realpath("tests/test_lsp_locs.py", py) && realpath(path, txt) && mkdtemp(dir));
	static const char *const roots[] = { "lsproot", NULL };
	snprintf(logf, sizeof logf, "%s/log", dir);
	const char *sargv[] = { "python3", py, "--serve", txt, logf, NULL };
	LspServer table[2] = { { "c", "c", sargv, roots, 0 }, { 0 } };
	lsp_servers = table;
	snprintf(file, sizeof file, "%s/lsproot", dir);
	FILE *o = fopen(file, "w");
	CHECK(o && !fclose(o) && (o = fopen(logf, "w")) && !fclose(o));
	FILE *f = fopen(path, "r");
	CHECK(f && !chdir(dir));   /* Neovim's: names in lists relative to it */
	int nloc = 0, ndiag = 0, bad = 0, nlist = 0, nhover = 0, again = 0, nsig = 0, nedit = 0, ncomp = 0, ndlist = 0, ncalls = 0, nwsym = 0;
	Str want = { 0 };
	while (fgets(line, sizeof line, f)) {
		size_t n = strlen(line);
		CHECK(json_parse(line, n, &tk, &ntk) > 0);
		/* the edits stay in one process: a command no server knows is said once */
		char *kind = str(line, json_get(line, tk, 0, "kind"));
		if ((strcmp(kind, "edit") ? 1 + ncase++ / 8 % (PARTS - 1) : 0) != mine) { free(kind); continue; }
		long k = json_int(line, tk, json_get(line, tk, 0, "k"));
		int fs = json_get(line, tk, 0, "files");
		snprintf(sub, sizeof sub, "%s/%ld/", dir, k);
		CHECK(!mkdir(sub, 0700));
		for (int i = 1; i < 2 * tk[fs].n; i += 2) {
			int key = fs + 1;
			for (int j = 1; j < i; j++) key = tk[key].end;
			char *name = str(line, key), *body = str(line, tk[key].end);
			snprintf(file, sizeof file, "%s%s", sub, name);
			if (strchr(name, '/')) { *strrchr(file, '/') = 0; CHECK(!mkdir(file, 0700)); file[strlen(file)] = '/'; }
			CHECK((o = fopen(file, "wb")) && fputs(body, o) >= 0 && !fclose(o));
			free(name); free(body);
		}
		int before = json_get(line, tk, 0, "before"), after = json_get(line, tk, 0, "after");
		snprintf(file, sizeof file, "%s%s", sub, before >= 0 ? "c.c" : "m.c");   /* (gen_dlist2's only file before) */
		CHECK(!core_open(&e, file) && e.buf->lsp);
		snprintf(file, sizeof file, "%sm.c", sub);
		CHECK(before < 0 || !core_edit_file(&e, file, 0));
		if (!strcmp(kind, "loc")) {
			want.n = 0;
			str_add(&want, "", 0);
			int it = json_get(line, tk, 0, "items");
			for (int i = 0, x; (x = json_at(tk, it, i)) >= 0; i++) {
				char *p = str(line, json_at(tk, x, 0)), *t = str(line, json_at(tk, x, 3));
				str_addf(&want, "%s\t%ld\t%ld\t%s\n", p, json_int(line, tk, json_at(tk, x, 1)), json_int(line, tk, json_at(tk, x, 2)), t);
				free(p); free(t);
			}
			char *m = str(line, json_get(line, tk, 0, "method"));
			done = 0;
			CHECK(!lsp_locs(e.buf->lsp, m, 0, !strcmp(m, "textDocument/definition"), places, NULL));
			for (int t = 0; t < 1000 && !done; t++) loop_once(10);
			CHECK(done == 1 + (json_get(line, tk, 0, "error") >= 0));
			if (done == 1 && strcmp(got.s, want.s) && bad++ < 5) fprintf(stderr, "case %ld (%s):\nnvim:\n%score:\n%s", k, m, want.s, got.s);
			nlist += json_get(line, tk, 0, "list") >= 0;
			bad += key_case(&e, line);
			int res = json_get(line, tk, 0, "result");   /* grr lists only a list */
			if (!keyed && res >= 0 && tk[res].type == 'a' && tk[it].n > 0 && json_get(line, tk, 0, "error") < 0) keyed_case(&e);
			free(m);
			nloc++;
		} else if (!strcmp(kind, "wsym")) {
			bad += wsym_case(&e, line);
			nwsym++;
		} else if (!strcmp(kind, "calls")) {   /* grc, grC: what loc's key is checked for */
			bad += key_case(&e, line);
			ncalls++;
		} else if (!strcmp(kind, "hover")) {
			/* the float's lines and place, or the message */
			int cur = json_get(line, tk, 0, "cur"), at = json_get(line, tk, 0, "at"), ls = json_get(line, tk, 0, "lines");
			want.n = 0;
			str_add(&want, "", 0);
			for (int i = 0, x; (x = json_at(tk, ls, i)) >= 0; i++) { char *t = str(line, x); str_addf(&want, "%s\n", t); free(t); }
			if (at >= 0) for (int i = 0; i < 4; i++) str_addf(&want, " %ld", json_int(line, tk, json_at(tk, at, i)));
			else { char *t = str(line, json_get(line, tk, 0, "msg")); str_addz(&want, t); free(t); }
			core_goto(&e, (size_t)json_int(line, tk, json_at(tk, cur, 0)), (size_t)json_int(line, tk, json_at(tk, cur, 1)));
			e.msg[0] = 0;
			int mv = json_get(line, tk, 0, "move"), ed = json_get(line, tk, 0, "edit"), ks = json_get(line, tk, 0, "keys");
			char *s = ks >= 0 ? str(line, ks) : strdup("K");
			type(&e, s, 0);
			free(s);
			/* moved, or another file, before the answer: dropped */
			if (mv >= 0) core_goto(&e, (size_t)json_int(line, tk, json_at(tk, mv, 0)), (size_t)json_int(line, tk, json_at(tk, mv, 1)));
			if (ed >= 0) { s = str(line, ed); snprintf(file, sizeof file, "%s%s", sub, s); CHECK(!core_edit_file(&e, file, 0)); free(s); e.msg[0] = 0; }   /* (Neovim's silent) */
			if (json_get(line, tk, 0, "again") >= 0) keys_input(&e, 'K', 0);   /* before the first answer */
			for (int t = 0; t < (mv >= 0 || ed >= 0 || ks >= 0 ? 100 : 1000) && !e.pop && !e.msg[0]; t++) loop_once(10);
			got.n = 0;
			str_add(&got, "", 0);
			if (e.pop) {
				size_t tn = text_len(e.pop->buf->text);
				char *t = malloc(tn + 1);
				CHECK(t);
				text_read(e.pop->buf->text, 0, t, tn);
				str_add(&got, t, tn);
				free(t);
				str_addf(&got, " %d %d %d %d", e.pop->y, e.pop->x, e.pop->w, e.pop->h);
			} else str_addz(&got, e.msg);
			if (strcmp(got.s, want.s) && bad++ < 5) fprintf(stderr, "case %ld (hover):\nnvim:\n%s\ncore:\n%s\n", k, want.s, got.s);
			nhover++;
			/* once: a second K replaces the float (the old one freed: LSan),
			   marked so its replacement shows */
			if (e.pop && !again++) {
				e.pop->h = -1;
				keys_input(&e, 'K', 0);
				for (int t = 0; t < 1000 && e.pop && e.pop->h == -1; t++) loop_once(10);
				CHECK(e.pop && e.pop->h > 0);
			}
		} else if (!strcmp(kind, "sig")) {
			/* insert C-s: the float's lines, place and active parameter
			   (its LspSignatureActiveParameter bytes), or the message */
			int cur = json_get(line, tk, 0, "cur"), at = json_get(line, tk, 0, "at"), ls = json_get(line, tk, 0, "lines"), hl = json_get(line, tk, 0, "hl");
			want.n = 0;
			str_add(&want, "", 0);
			for (int i = 0, x; (x = json_at(tk, ls, i)) >= 0; i++) { char *t = str(line, x); str_addf(&want, "%s\n", t); free(t); }
			if (at >= 0) for (int i = 0; i < 4; i++) str_addf(&want, " %ld", json_int(line, tk, json_at(tk, at, i)));
			else { char *t = str(line, json_get(line, tk, 0, "msg")); str_addz(&want, t); free(t); }
			if (hl >= 0) str_addf(&want, " [%ld, %ld)", json_int(line, tk, json_at(tk, hl, 0)), json_int(line, tk, json_at(tk, hl, 1)));
			core_goto(&e, (size_t)json_int(line, tk, json_at(tk, cur, 0)), (size_t)json_int(line, tk, json_at(tk, cur, 1)));
			e.msg[0] = 0;
			keys_input(&e, 'i', 0);
			keys_input(&e, 0x13, 0);
			for (int t = 0; t < 1000 && !e.pop && !e.msg[0]; t++) loop_once(10);
			got.n = 0;
			str_add(&got, "", 0);
			if (e.pop) {
				size_t tn = text_len(e.pop->buf->text);
				char *t = malloc(tn + 1);
				unsigned char *fc = malloc(tn + 1);
				CHECK(t && fc);
				text_read(e.pop->buf->text, 0, t, tn);
				str_add(&got, t, tn);
				str_addf(&got, " %d %d %d %d", e.pop->y, e.pop->x, e.pop->w, e.pop->h);
				memset(fc, 0, tn + 1);
				if (e.pop->buf->faces) e.pop->buf->faces(e.pop->buf, 0, tn, fc);
				size_t a = 0, z;
				while (a < tn && fc[a] != FACE_LSP_SIG_ACTIVE) a++;
				for (z = a; z < tn && fc[z] == FACE_LSP_SIG_ACTIVE; z++) ;
				if (a < tn) str_addf(&got, " [%zu, %zu)", a, z);
				free(t); free(fc);
			} else str_addz(&got, e.msg);
			/* C-s again: the next signature, the same float once around,
			   and the active one again after the float was closed */
			long s = 0, ns = 0;
			char *title = e.pop ? strstr(got.s, " (") : NULL;
			if (title && !strncmp(got.s, "# Signature Help", 16) && sscanf(title, " (%ld/%ld)", &s, &ns) == 2)
				for (long i = 1; i <= ns + 1; i++) {
					char w[40], h[256] = "";
					snprintf(w, sizeof w, " (%ld/%ld)", i > ns ? s : (s + i - 1) % ns + 1, ns);
					if (i > ns) core_float(&e, NULL, 0, 0, NULL);
					keys_input(&e, 0x13, 0);
					for (int t = 0; t < 1000 && !strstr(h, w); t++) { loop_once(10); h[e.pop ? text_read(e.pop->buf->text, 0, h, sizeof h - 1) : 0] = 0; }
					if ((!strstr(h, w) || (i >= ns && strncmp(h, got.s, strlen(h)))) && bad++ < 5) fprintf(stderr, "case %ld: C-s again wants%s, core [%s]\n", k, w, h);
				}
			keys_input(&e, 0x1b, 0);
			if (strcmp(got.s, want.s) && bad++ < 5) fprintf(stderr, "case %ld (signature help):\nnvim:\n%s\ncore:\n%s\n", k, want.s, got.s);
			nsig++;
		} else if (!strcmp(kind, "edit")) {
			/* :Rename or gra and the action picked: what the server was
			   asked (and applyEdit's answer), what was said, each file's
			   text, the cursor, and m.c after u */
			int cur = json_get(line, tk, 0, "cur"), nm = json_get(line, tk, 0, "name"), lt = json_get(line, tk, 0, "late"), late = lt < 0 ? 0 : (int)json_int(line, tk, lt);
			int ds = json_get(line, tk, 0, "diags"), have = 0;
			for (int t = 0; ds >= 0 && t < 1000 && have < tk[ds].n; t++) { loop_once(10); lsp_diags(e.buf->lsp, &have); }
			Buf *home = e.buf;
			size_t at = 0, n0;
			core_goto(&e, (size_t)json_int(line, tk, json_at(tk, cur, 0)), (size_t)json_int(line, tk, json_at(tk, cur, 1)));
			at = core_line_start(&e, e.win->line) + e.win->col;
			want.n = 0;
			str_add(&want, "", 0);
			got.n = 0;
			str_add(&got, "", 0);
			if (nm < 0) {   /* the titles as offered */
				int ts = json_get(line, tk, 0, "titles");
				for (int i = 0, x; ts >= 0 && (x = json_at(tk, ts, i)) >= 0; i++) { char *t = str(line, x); str_addf(&want, "%s\n", t); free(t); }
				done = 0;
				CHECK(!lsp_actions(e.buf->lsp, at, at, at, offered, NULL));
				for (int t = 0; t < 1000 && !done; t++) loop_once(10);
				str_addz(&got, titles.s);
			}
			free(log_read(&n0));
			e.msg[0] = 0;
			/* a file that changed since is left out in Neovim and the others
			   edited; here none is (Davy, 2026-12-23): their texts stay as now */
			char *ms = str(line, json_get(line, tk, 0, "msg"));
			int none = strstr(ms, "newer than edits.") != NULL, tx = json_get(line, tk, 0, "texts");
			Str was[4] = { 0 };
			texts(&e, was, line, tx);
			int nreq = tk[json_get(line, tk, 0, "req")].n;
			if (nm >= 0) {   /* grn: ":Rename {cword}", the word then nn */
				char *w = str(line, json_get(line, tk, 0, "cword"));
				type(&e, "grn", 0);
				str_addf(&want, ":Rename %s\n", w);
				str_addf(&got, "%c%.*s\n", e.cmdtype, (int)e.cmdlen, e.cmd);
				for (const char *c = w; *c; c++) if ((*c & 0xC0) != 0x80) keys_input(&e, KEY_BS, 0);
				type(&e, "nn\r", 0);
				free(w);
				if (late) CHECK(!core_edit(&e, 0, 0, "late\n", 5));
			} else {
				/* late 1: a line typed before the answer, 2: after the pick */
				type(&e, k % 2 ? "gra" : " ca", late != 1);   /* SPC ca the same */
				if (late == 1) { CHECK(!core_edit(&e, 0, 0, "late\n", 5)); type(&e, "", 1); }
				int ts = json_get(line, tk, 0, "titles");
				if (ts >= 0 && tk[ts].n) {   /* the picker is up */
					for (long i = json_int(line, tk, json_get(line, tk, 0, "pick")); i > 0; i--) keys_input(&e, 14, 0);
					keys_input(&e, '\r', 0);
					if (late == 2) { texts(&e, was, line, tx); CHECK(!core_edit(&e, 0, 0, "late\n", 5)); }   /* the action's own edit is in */
				}
			}
			/* what is said is drawn */
			char said0[sizeof e.msg];
			memcpy(said0, e.msg, sizeof said0);
			core_changed = 0;
			for (int t = 0; t < 300; t++) {
				size_t n;
				free(log_read(&n));
				char *l = log_read(&n);
				int lines = 0;
				for (size_t i = n0; i < n; i++) lines += l[i] == '\n';
				free(l);
				loop_once(10);
				if (lines >= nreq) { for (int u = 0; u < 5; u++) loop_once(10); break; }
			}
			for (int i = 0, x; (x = json_at(tk, json_get(line, tk, 0, "req"), i)) >= 0; i++) { char *r = str(line, x); str_addf(&want, "%s\n", r); free(r); }
			log_since(&got, n0);
			str_addf(&want, "%s\n", none ? "Nothing changed: m.c was edited meanwhile, ask again" : ms);
			said(&got, &e);
			str_addz(&got, strcmp(e.msg, said0) && !core_changed ? " (not drawn)\n" : "\n");
			int atw = json_get(line, tk, 0, "at");
			for (int i = 1; tx >= 0 && i < 2 * tk[tx].n; i += 2) {
				int key = tx + 1;
				for (int j = 1; j < i; j++) key = tk[key].end;
				char *name = str(line, key), *body = str(line, tk[key].end);
				snprintf(file, sizeof file, "%s%s", sub, name);
				Buf *b = core_buf_path(&e, file);
				str_addf(&want, "%s: %s\n", name, none && !strstr(ms, name) ? was[i / 2].s : body);
				str_addf(&got, "%s: ", name);
				if (b) text_of(&got, b);
				str_addz(&got, "\n");
				free(name); free(body);
			}
			for (int i = 0; i < 4; i++) free(was[i].s);
			free(ms);
			if (!late) {
				char *f = str(line, json_at(tk, atw, 0)), *un = str(line, json_get(line, tk, 0, "undone"));
				str_addf(&want, "%s %ld %ld\n%s", f, json_int(line, tk, json_at(tk, atw, 1)), json_int(line, tk, json_at(tk, atw, 2)), un);
				const char *p = e.buf->path ? strrchr(e.buf->path, '/') : NULL;
				str_addf(&got, "%s %zu %zu\n", p ? p + 1 : "", e.win->line, e.win->col);
				if (e.buf == home) keys_input(&e, 'u', 0);
				text_of(&got, home);
				str_add(&got, "", 0);
				free(f); free(un);
			}
			if (strcmp(got.s, want.s) && bad++ < 5) fprintf(stderr, "case %ld (edit):\nnvim:\n%s\ncore:\n%s\n", k, want.s, got.s);
			nedit++;
		} else if (!strcmp(kind, "whole")) {   /* a rename in all its files or none */
			Buf *home = e.buf, *o = NULL;
			char *w = str(line, json_get(line, tk, 0, "want"));
			snprintf(file, sizeof file, "%so.c", sub);
			CHECK(!core_edit_file(&e, file, 0) && (o = e.buf) != home && !core_buf_enter(&e, home));
			o->nomodifiable = json_get(line, tk, 0, "fixed") >= 0;
			int ty = json_get(line, tk, 0, "typed"), typed = ty < 0 ? 0 : (int)json_int(line, tk, ty);
			type(&e, ":Rename nn\r", 0);
			if (typed) CHECK(!core_buf_edit(&e, o, 2, 0, " ", 1));
			if (typed == 2) lsp_flush(o->lsp);
			*e.msg = 0;
			for (int t = 0; t < 300 && !core_modified(home) && !*e.msg; t++) loop_once(10);
			got.n = 0;
			text_of(&got, home);
			if (strcmp(got.s, w) || !text_has(o->text, 0, w, strlen(w)) || e.buf != home || (typed && !strstr(e.msg, "o.c was edited meanwhile")) || (o->nomodifiable && !strstr(e.msg, "E21")))
				bad++, fprintf(stderr, "case %ld (whole): want %s, core %s, %s\n", k, w, got.s, e.msg);
			free(w);
			nedit++;
		} else if (!strcmp(kind, "pick")) {   /* a selection's code action, its new name typed in place */
			int cur = json_get(line, tk, 0, "cur"), ds = json_get(line, tk, 0, "diags"), have = 0, mg = json_get(line, tk, 0, "msg");
			for (int t = 0; ds >= 0 && t < 1000 && have < tk[ds].n; t++) { loop_once(10); lsp_diags(e.buf->lsp, &have); }
			core_goto(&e, (size_t)json_int(line, tk, json_at(tk, cur, 0)), (size_t)json_int(line, tk, json_at(tk, cur, 1)));
			char *keys = str(line, json_get(line, tk, 0, "keys")), *nm = str(line, json_get(line, tk, 0, "name")), *w = str(line, json_get(line, tk, 0, "want")), *rq = str(line, json_get(line, tk, 0, "req")),
			     *ms = mg < 0 ? NULL : str(line, mg);
			size_t n0;
			free(log_read(&n0));
			type(&e, keys, 0);
			type(&e, k % 2 ? "gra" : " ca", 1);
			int vis = e.ks.visual;
			Str was = { 0 };
			text_of(&was, e.buf);
			want.n = 0;
			type(&e, "\r", 0);
			for (int t = 0; t < 1000 && (ms ? !*e.msg : !(log_since(&want, n0), strstr(want.s, "applyEdit answered"))); t++) loop_once(10);
			int told = !ms || strstr(e.msg, ms);
			type(&e, nm, 0);
			type(&e, "\x1b", 0);
			got.n = 0;
			text_of(&got, e.buf);
			want.n = 0;
			log_since(&want, n0);
			int hd = json_get(line, tk, 0, "head");   /* the header's text then */
			if (hd >= 0) {
				char *hw = str(line, hd);
				Str h = { 0 };
				snprintf(file, sizeof file, "%sm.h", sub);
				Buf *b = core_buf_path(&e, file);
				if (b) text_of(&h, b);
				if ((!b || strcmp(h.s, hw)) && bad++ < 5) fprintf(stderr, "case %ld (pick): header want [%s], core [%s]\n", k, hw, b ? h.s : "");
				free(hw); str_free(&h);
			}
			if ((strcmp(got.s, w) || !strstr(want.s, rq) || vis || !told) && bad++ < 5) fprintf(stderr, "case %ld (pick): want [%s], core [%s] [%s], asked %s\n", k, w, got.s, e.msg, want.s);
			int th = json_get(line, tk, 0, "then");
			if (th >= 0) {
				char *ren = str(line, json_at(tk, th, 0)), *more = str(line, json_at(tk, th, 1)), *aw = str(line, json_get(line, tk, 0, "after"));
				unsigned long tick = e.buf->tick;
				type(&e, ren, 0);
				for (int t = 0; t < 1000 && e.buf->tick == tick && !*e.msg; t++) loop_once(10);
				type(&e, more, 0);
				type(&e, "\x1b", 0);
				got.n = 0;
				text_of(&got, e.buf);
				if (strcmp(got.s, aw) && bad++ < 5) fprintf(stderr, "case %ld (pick): then want [%s], core [%s] [%s]\n", k, aw, got.s, e.msg);
				free(ren); free(more); free(aw);
			}
			type(&e, "uuuu", 0);
			got.n = 0;
			text_of(&got, e.buf);
			if (strcmp(got.s, was.s) && bad++ < 5) fprintf(stderr, "case %ld (pick): undone to [%s]\n", k, got.s);
			free(keys); free(nm); free(w); free(rq); free(ms); str_free(&was);
			nedit++;
		} else if (!strcmp(kind, "comp")) {
			/* cmp's completion: the text after the keys, how many
			   completion requests went out, one of them */
			int cur = json_get(line, tk, 0, "cur"), nr = json_get(line, tk, 0, "nreq"), rq = json_get(line, tk, 0, "req");
			core_goto(&e, (size_t)json_int(line, tk, json_at(tk, cur, 0)), (size_t)json_int(line, tk, json_at(tk, cur, 1)));
			/* the server's capabilities first (its trigger characters): a
			   loaded runner starts it slower than the keys come */
			for (int t = 0; t < 1000 && !lsp_trigger(e.buf->lsp, '.'); t++) loop_once(10);
			table->lang = json_get(line, tk, 0, "lang") >= 0 ? "lua" : "c";
			size_t n0, n;
			free(log_read(&n0));
			int nc = json_get(line, tk, 0, "cancels"), c0 = cancels();
			int left[2] = { 0, 1 };
			if (json_get(line, tk, 0, "gone") >= 0) {
				CHECK(!lsp_complete(e.buf->lsp, 0, 0, 0, no_answer, left));
				for (int t = 0; t < 1000 && !left[0]; t++) loop_once(10);
				CHECK(left[0] == -1 && !left[1]);
			}
			char *keys = str(line, json_get(line, tk, 0, "keys")), *w = str(line, json_get(line, tk, 0, "want"));
			for (char *c = keys; *c; c++) { if (*c == 0x1e) core_buf_alt(&e); else feed(&e, *c == 0x1c ? 0 : (unsigned char)*c); for (int t = 0; t < 10; t++) loop_once(10); }
			/* the float beside the list: what it holds, and where */
			int pop = json_get(line, tk, 0, "pop"), row = e.win->y + (int)e.win->line - (int)e.win->top;
			got.n = 0;
			str_add(&got, "", 0);
			if (e.pop) text_of(&got, e.pop->buf);
			str_addz(&got, "");
			for (int i = 0, x; (x = json_at(tk, pop, i)) >= 0; i++) {
				char *p = str(line, x);
				if ((!e.pop || !e.pum || !strstr(got.s, p) || (json_get(line, tk, 0, "bottom") >= 0 ? e.pop->y + e.pop->h != e.win->y + e.win->h : json_get(line, tk, 0, "under") >= 0 ? e.pop->y != row + 1 : e.pop->y + e.pop->h != row)) && bad++ < 5)
					fprintf(stderr, "case %ld (completion %s): the float wants [%s], core [%s] at %d, cursor %d\n", k, keys, p, got.s, e.pop ? e.pop->y : -1, row);
				free(p);
			}
			int rows = json_get(line, tk, 0, "rows");   /* of the text, where it is cut */
			if (pop >= 0 && e.pop && e.pop->h != (rows >= 0 ? (int)json_int(line, tk, rows) : (int)text_lines(e.pop->buf->text)) && bad++ < 5) fprintf(stderr, "case %ld (completion %s): %d rows of [%s]\n", k, keys, e.pop->h, got.s);
			if (pop >= 0 && e.pop) {   /* drawn over the list, where they share a place */
				if (!wg.rows) CHECK(!grid_resize(&wg, 24, 80));
				core_draw(&e, NULL, &wg);
				if (e.pop && wg.c[(e.pop->y + e.pop->h - 1) * wg.cols + e.pop->x].bg != FACE_NORMAL_FLOAT && bad++ < 5) fprintf(stderr, "case %ld (completion %s): the float is not on the screen\n", k, keys);
			}
			if (json_get(line, tk, 0, "none") >= 0 && e.pop && bad++ < 5) fprintf(stderr, "case %ld (completion %s): a float\n", k, keys);
			feed(&e, 0x1b);
			/* the server logs a request when it reads it: wait for it (a
			   loaded CI runner may take longer than the keys did) */
			char *l = NULL, *rs = rq >= 0 ? str(line, rq) : NULL;
			int asks = 0;
			for (int t = 0; t < 300 && (!l || asks < json_int(line, tk, nr)); t++) {
				if (l) loop_once(10);
				free(l);
				l = log_read(&n);
				asks = 0;
				for (char *x = l + n0; (x = strstr(x, "textDocument/completion")); x++) asks++;
			}
			got.n = 0;
			text_of(&got, e.buf);
			str_addz(&got, "\n");
			if ((strcmp(got.s, w) || (nr >= 0 && asks != json_int(line, tk, nr)) || (rs && !strstr(l + n0, rs))) && bad++ < 5)
				fprintf(stderr, "case %ld (completion %s): want [%s] %ld asks%s%s, core [%s] %d asks\n", k, keys, w, nr >= 0 ? json_int(line, tk, nr) : -1L,
				        rs ? " with " : "", rs ? rs : "", got.s, asks);
			if (nc >= 0 && (c0 = cancels() - c0) != json_int(line, tk, nc) && bad++ < 5) fprintf(stderr, "case %ld (completion %s): %d requests cancelled\n", k, keys, c0);
			free(keys); free(w); free(l); free(rs);
			ncomp++;
		} else {
			int d = json_get(line, tk, 0, "diags"), have = 0, nd = tk[d].n;
			for (int t = 0; t < 1000 && have < nd; t++) { loop_once(10); lsp_diags(e.buf->lsp, &have); }
			CHECK(have == nd);
			if (!strcmp(kind, "dlist")) {
				/* SPC x x: Neovim's quickfix window "file|l col c[-e] type| text" as
				   the list's "file:l:c: type: text" */
				int qf = json_get(line, tk, 0, "qf");
				want.n = 0;
				str_add(&want, "", 0);
				for (int i = 0, x; (x = json_at(tk, qf, i)) >= 0; i++) {
					char *q = str(line, x), *b = strchr(q, '|'), *t = b ? strchr(b + 1, '|') : NULL;
					if (!*q) { free(q); continue; }   /* an empty list's window */
					char *cl = b ? strstr(b, " col ") : NULL, *ty = t;   /* "l[-el] col c[-ec] type" */
					CHECK(cl && t);
					while (ty[-1] != ' ') ty--;
					str_addf(&want, "%.*s:%ld:%ld: %.*s: %s\n", (int)(b - q), q, strtol(b + 1, NULL, 10), strtol(cl + 5, NULL, 10), (int)(t - ty), ty, t + 2);
					free(q);
				}
				for (int i = 0, x; (x = json_at(tk, after, i)) >= 0; i++) {
					char *a = str(line, x);
					snprintf(file, sizeof file, "%s%s", sub, a);
					CHECK(!core_edit_file(&e, file, 0));
					for (int t = 0, h = 0; t < 1000 && !strcmp(a, "n.c") && h < nd; t++) { loop_once(10); lsp_diags(e.buf->lsp, &h); }
					free(a);
				}
				Buf *was = e.buf;
				type(&e, " xx", 0);
				got.n = 0;
				str_add(&got, "", 0);
				if (e.buf != was) text_of(&got, e.buf), str_addz(&got, "\n");   /* none opened: cwindow's */
				if (strcmp(got.s, want.s) && bad++ < 5) fprintf(stderr, "case %ld (SPC x x):\nnvim:\n%score:\n%s", k, want.s, got.s);
				ndlist++;
				goto next;
			}
			int cur = json_get(line, tk, 0, "cur"), pos = json_get(line, tk, 0, "pos");
			core_goto(&e, (size_t)json_int(line, tk, json_at(tk, cur, 0)), (size_t)json_int(line, tk, json_at(tk, cur, 1)));
			e.msg[0] = 0;
			char *keys = str(line, json_get(line, tk, 0, "keys"));
			for (char *c = keys; *c; c++) keys_input(&e, (unsigned char)*c, c[1] != 0);
			long wl = json_int(line, tk, json_at(tk, pos, 0)), wc = json_int(line, tk, json_at(tk, pos, 1));
			int more = (int)json_int(line, tk, json_get(line, tk, 0, "more")), back = json_get(line, tk, 0, "back");
			size_t l1 = e.win->line, c1 = e.win->col;
			keys_input(&e, 0x0f, 0);   /* C-o: back where ]d left (setpcmark) */
			if ((l1 != (size_t)wl || c1 != (size_t)wc || more != !strstr(e.msg, "No more valid")
			     || e.win->line != (size_t)json_int(line, tk, json_at(tk, back, 0)) || e.win->col != (size_t)json_int(line, tk, json_at(tk, back, 1)))
			    && bad++ < 5)
				fprintf(stderr, "case %ld (%s): nvim %ld,%ld%s, core %zu,%zu%s, then C-o %zu,%zu\n", k, keys, wl, wc, more ? "" : " no more",
				        l1, c1, e.msg, e.win->line, e.win->col);
			free(keys);
			ndiag++;
		}
	next:
		free(kind);
		core_free(&e);
		memset(&e, 0, sizeof e);
	}
	fclose(f);
	str_free(&want);
	str_free(&got);
	str_free(&titles);
	if (bad) { printf("test_lsp_locs: %d of %d cases differ from Neovim\n", bad, nloc + ndiag + nhover + nsig + nedit + ncomp + ndlist + ncalls + nwsym); return 1; }
	printf("test_lsp_locs: %d answers, %d diagnostic jumps, %d hovers, %d signature helps, %d renames and code actions and %d diagnostics lists, %d call hierarchies and %d workspace symbol lists as Neovim's, %d completions as cmp's\n",
	       nloc, ndiag, nhover, nsig, nedit, ndlist, ncalls, nwsym, ncomp);
	return PASSED | (keyed ? KEYED : 0) | (nlist ? LIST : 0) | (indented ? INDENTED : 0);
}
