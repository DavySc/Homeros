/* :make (tools.h): Neovim's :make and quickfix list, its output shown as
   it comes in a buffer of its own as Emacs's M-x compile shows it, and run
   again on every write while that buffer is in a window (focus's runner,
   github.com/jamii/focus, focus-core/src/page/runner.rs).  One command at a
   time; the shell runs it in the current directory, as :make does, or in
   the directory make_run names (cmake.c's project root). */
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <sys/stat.h>
#include <unistd.h>
#include "tools.h"
#include "core.h"
#include "loop.h"
#include "make.h"
#include "match.h"
#include "str.h"
#include "text.h"

/* An error: its file and message in the arena, where it points, and the
   output line that reported it (0-based, in the make buffer). */
typedef struct { size_t file, msg; long line, col; size_t at; } Err;

static struct {
	Editor *e;
	char *cmd, *dir;           /* the last command and its directory (NULL the current one): :make alone and every write run it */
	int proc, gen, nr;         /* the command running (-1 none), its generation, the buffer */
	Str part, a;               /* the output line not ended; the arena */
	Err *q; size_t nq, cap;    /* the quickfix list */
	long cur;                  /* the entry ]q and [q left, -1 none yet */
	int list;                  /* tools_locs' list, not the command's output: 1 the buffer shows it, 2 it does not */
	void (*done)(Editor *e);   /* called once the command ends with 0 (make_run's), NULL on a rerun */
} M = { .proc = -1, .cur = -1 };

/* the list's buffer has no file: a number that names one is another
   editor's (the tests make one after another) */
static Buf *buf(void)
{
	Buf *b = M.nr ? core_buf_find(M.e, M.nr) : NULL;
	return b && !b->full ? b : NULL;
}

/* the list's windows follow its end into view, as my-nvim's :make window
   (update_topline() after nvim_win_set_cursor); core_update looks at the
   current window's view, so each is current for it.  Not in core_buf_append:
   SQL's results, which also append, stay at their top (SSMS) */
static void put(const char *s, size_t n)
{
	Buf *b = buf(), *ob = M.e->buf;
	Win *ow = M.e->win;
	if (!b) return;
	core_buf_append(M.e, b, s, n);
	for (Win *w = M.e->wins; w; w = w->next)
		if (w->buf == b) M.e->buf = b, M.e->win = w, core_update(M.e);
	M.e->buf = ob, M.e->win = ow;
}

/* An entry of the list: file, line and column from 1, message of n bytes,
   kept in the arena */
static int entry(Err *r, const char *file, long line, long col, const char *msg, size_t n)
{
	*r = (Err){ .line = line, .col = col, .file = M.a.n };
	if (str_add(&M.a, file, strlen(file) + 1)) return 0;
	r->msg = M.a.n;
	return !str_add(&M.a, msg, n) && !str_add(&M.a, "", 1);
}

int tools_place(const char *s, size_t n, size_t *at, Place *p)
{
	for (size_t i = *at; i < n; ) {
		p->a = i;
		if (i + 2 < n && s[i + 1] == ':' && (s[i + 2] == '\\' || s[i + 2] == '/')) i += 2;
		while (i < n && s[i] != ':' && s[i] != '(' && s[i] != ' ' && s[i] != '\t' && s[i] != '\r') i++;
		p->z = i;
		const char *q = s + i + 1, *e = s + n;
		p->line = -1; p->col = 1;
		if (i > p->a && i < n && s[i] == ':') {
			if (e - q > 5 && !memcmp(q, "line ", 5)) q += 5;
			p->line = match_num(&q, e);
			if (p->line >= 0 && q + 1 < e && *q == ':' && q[1] >= '0' && q[1] <= '9') { q++; p->col = match_num(&q, e); }
		} else if (i > p->a && i < n && s[i] == '(') {
			p->line = match_num(&q, e);
			if (p->line >= 0 && q < e && (*q == ',' || *q == ':')) { q++; p->col = match_num(&q, e); }
			if (p->col < 0 || q == e || *q++ != ')') p->line = -1;
		}
		while (i < n && s[i] != ' ' && s[i] != '\t') i++;
		while (i < n && (s[i] == ' ' || s[i] == '\t')) i++;
		*at = i;
		if (p->line <= 0) continue;
		if (p->col <= 0) p->col = 1;
		while (q < e && (*q == ':' || *q == ' ')) q++;
		p->msg = (size_t)(q - s);
		return 1;
	}
	return 0;
}

/* The error a line reports: the first place in it whose file exists, a
   relative one in M.dir.  The rest of the line is its message. */
static int scan(const char *s, size_t n, Err *r)
{
	Place p;
	for (size_t i = 0; tools_place(s, n, &i, &p); ) {
		char path[4096];
		struct stat st;
		int rel = M.dir && !path_abs(s + p.a);
		snprintf(path, sizeof path, "%s%s%.*s", rel ? M.dir : "", rel ? "/" : "", (int)(p.z - p.a), s + p.a);
		if (!stat(path, &st) && S_ISREG(st.st_mode)) return entry(r, path, p.line, p.col, s + p.msg, n - p.msg);
	}
	return 0;
}

/* r into the list, reported by the line the buffer gets next */
static void keep(Err r)
{
	if (M.nq == M.cap) {
		size_t c = M.cap ? 2 * M.cap : 64;
		Err *q = realloc(M.q, c * sizeof *q);
		if (!q) return;
		M.q = q; M.cap = c;
	}
	r.at = M.list == 2 ? (size_t)-1 : text_lines(buf()->text);
	M.q[M.nq++] = r;
}

static void line(void *ctx, char *s, size_t n)
{
	(void)ctx;
	if (n && s[n - 1] == '\r') s[--n] = 0;    /* Windows' CR LF (quickfix.c's USE_CRNL) */
	Err r;
	if (buf() && scan(s, n, &r)) keep(r);
	s[n] = '\n';
	put(s, n + 1);
}

static void out(void *ctx, int stream, const char *b, size_t n)
{
	if ((intptr_t)ctx != M.gen) return;
	if (stream) { str_lines(&M.part, b, n, line, NULL); return; }
	M.proc = -1;
	if (M.part.n) { char *s = M.part.s; size_t k = M.part.n; M.part.n = 0; line(NULL, s, k); }
	char t[80];
	int k = n ? snprintf(t, sizeof t, "\nCompilation exited abnormally with code %d\n", (int)n)
	          : snprintf(t, sizeof t, "\nCompilation finished\n");
	put(t, (size_t)k);
	if (!n && M.done) M.done(M.e);
}

/* An empty list; a command still running is stopped */
static void clear(void)
{
	if (M.proc >= 0) proc_kill(M.proc);
	M.proc = -1;
	M.gen++;
	M.part.n = M.a.n = 0;
	M.nq = 0;
	M.cur = -1;
}

/* The buffer in a window below the current one, the cursor staying
   (Emacs's display-buffer) unless go, emptied, and an empty list */
static int show(Editor *e, int go)
{
	M.e = e;
	if (!buf()) M.nr = 0;
	static ToolPane pane = { .how = 'j' };
	if (core_pane(e, &M.nr, &pane, go)) return -1;
	Buf *b = buf();
	b->nonumber = b->nomodifiable = 1;
	clear();
	M.list = 0;
	text_delete(b->text, 0, text_len(b->text));
	b->flags &= ~(unsigned)CORE_EMPTY;
	for (Win *w = M.e->wins; w; w = w->next) if (w->buf == b) w->line = w->col = 0;
	return 0;
}

/* Starts M.cmd */
static int run(void)
{
	put(M.cmd, strlen(M.cmd));
	put("\n\n", 2);
	if ((M.proc = proc_shell(M.cmd, M.dir, out, (void *)(intptr_t)M.gen)) >= 0) return 0;
	core_msg(M.e, "make: cannot run the shell");
	return -1;
}

int tools_make(Editor *e, const char *cmd) { return make_run(e, cmd, NULL, NULL); }

int make_run(Editor *e, const char *cmd, const char *dir, void (*done)(Editor *e))
{
	M.e = e;
	M.done = done;
	if (cmd && *cmd) {
		/* the last command again (SPC c c, Enter), or with words added to
		   its end (` --verbose`), runs where it ran */
		if (!dir && M.cmd && !strncmp(cmd, M.cmd, strlen(M.cmd))) dir = M.dir;
		char *c = strdup(cmd), *d = dir ? strdup(dir) : NULL;
		if (!c || (dir && !d)) { free(c); return -1; }
		free(M.cmd);
		free(M.dir);
		M.cmd = c;
		M.dir = d;
	}
	if (!M.cmd) { core_msg(e, "E471: Argument required"); return -1; }
	core_unzoom(e);
	return show(e, 0) ? -1 : run();
}

const char *tools_make_last(void) { return M.cmd; }

void tools_written(Editor *e, Buf *b)
{
	if (M.cmd && M.e == e && b->nr != M.nr && buf() && core_buf_shown(M.e, M.nr) && M.list != 1 && !show(e, 0)) M.done = NULL, run();
}

void tools_locs(Editor *e, const LspLoc *v, int n, int list)
{
	if (!list && n == 1) {
		/* get_locations(): m' and the place, in the current window; a line
		   past the end fails in nvim_win_set_cursor(), the file shown
		   where nvim_win_set_buf() put it: as :e does, but a new buffer at
		   1,0 (:b), not on its first non-blank */
		Buf *b = core_buf_path(e, v->path);
		if (b == e->buf) core_setpcmark(e);
		else if (core_edit_file(e, v->path, 0)) return;
		if (v->line == (size_t)-1) return;
		if (v->line < core_lines(e)) core_goto(e, v->line, v->col);
		else {
			if (!b) core_goto(e, 0, 0);
			core_msg(e, "Invalid cursor line: out of range");
		}
		return;
	}
	/* setqflist() and botright copen: the list's window current, names
	   relative to the current directory (the quickfix window's ":.") */
	if (list == 2) clear(), M.e = e;
	else if (show(e, 1)) return;
	M.list = list < 2 ? 1 : 2;
	char cwd[PATH_MAX];
	if (!getcwd(cwd, sizeof cwd)) strcpy(cwd, "/");
	Str l = { 0 };
	for (int i = 0; i < n; i++) {
		const char *f = v[i].path, *t = v[i].text ? v[i].text : "";
		size_t fn = strlen(f);
		f = path_rel(cwd, strlen(cwd), f, &fn);
		while (*t == ' ' || *t == '\t') t++;      /* qf_list_entry(): skipwhite() */
		Err r;
		if (entry(&r, v[i].path, (long)v[i].line + 1, (long)v[i].col + 1, t, strlen(t))) keep(r);
		if (list < 2) str_addf(&l, "%s:%zu:%zu: %s\n", f, v[i].line + 1, v[i].col + 1, t);
	}
	if (list < 2) put(l.s, l.n), e->win->line = 0;   /* copen: on the first entry */
	str_free(&l);
}

/* Opens error i, in the previous window when the make buffer is current,
   as the quickfix window does; "(i of n): message" as :cc */
static int jump(Editor *e, size_t i)
{
	if (e->buf->nr == M.nr && core_win_goto(e, 'p', 1) && core_split(e, 0, 0)) return -1;
	Err r = M.q[i];
	M.cur = (long)i;
	/* :e on the current buffer's own name reloads it (E37 with changes);
	   :cnext's buflist_getfile() never reloads a loaded buffer */
	const char *f = M.a.s + r.file;
	if ((!e->buf->path || strcmp(e->buf->path, f)) && core_edit_file(e, f, 0)) return -1;
	core_goto(e, (size_t)r.line - 1, (size_t)r.col - 1);
	core_msg(e, "(%zu of %zu): %s", i + 1, M.nq, M.a.s + r.msg);
	return 0;
}

int tools_qf(Editor *e, long n)
{
	if (!M.nq) { core_msg(e, "E42: No Errors"); return -1; }
	long i = M.cur + n;
	if (i < 0 || i >= (long)M.nq) {
		if (M.cur == (n > 0 ? (long)M.nq - 1 : 0)) { core_msg(e, "E553: No more items"); return -1; }
		i = n > 0 ? (long)M.nq - 1 : 0;
	}
	return jump(e, (size_t)i);
}

/* Enter in the make buffer: the error its line reports (the quickfix
   window's <CR>) */
int make_key(Editor *e, int key)
{
	if (key != '\r' || !M.nr || e->buf->nr != M.nr || e->mode != MODE_NORMAL || e->ks.pending) return 0;
	for (size_t i = 0; i < M.nq; i++) if (M.q[i].at == e->win->line) { jump(e, i); return 1; }
	return 0;
}
