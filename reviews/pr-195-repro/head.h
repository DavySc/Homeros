/* The file manager's buffer (tools.h), as oil.nvim's with my-nvim's setup:
   SPC e, - and _ show a directory as "oil:///dir/" with the cursor on the
   name it came from and never left of a name; Enter opens, C-s C-h C-t
   in a window or frame of its own; edits and :w ask in a float, then
   rename, create and delete, or keep the edits on n; a line that does
   not parse is named; C-l asks before dropping edits; q goes back. */
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include "check.h"
#include "core.h"
#include "keys.h"
#include "text.h"
#include "tools.h"

static Editor e;
static char dir[] = "/tmp/tools_oilbufXXXXXX";

/* keys as typed: main.c's loop calls tools_moved after each */
static void type(const char *k)
{
	for (; *k; k++) keys_input(&e, (unsigned char)*k, 0), tools_moved(&e);
}

static const char *line(size_t l)
{
	static char s[512];
	size_t n;
	const unsigned char *p = core_line(&e, l, &n);
	snprintf(s, sizeof s, "%.*s", (int)n, (const char *)p);
	return s;
}

/* the line whose name is name, else -1 */
static long find(const char *name)
{
	for (size_t l = 0; l < core_lines(&e); l++) {
		const char *s = line(l), *p = strstr(s, name);
		if (p && p > s && p[-1] == ' ' && !p[strlen(name)]) return (long)l;
	}
	return -1;
}

/* the screen, drawn as main.c draws a frame, as text */
static Grid g;
static const char *screen(void)
{
	static char s[1 << 16];
	if (g.rows != e.rows || g.cols != e.cols) CHECK(!grid_resize(&g, e.rows, e.cols));
	core_draw(&e, e.tab, &g);
	tools_draw(&e, &g);
	size_t n = 0;
	for (int r = 0; r < g.rows; r++, s[n++] = '\n')
		for (int c = 0; c < g.cols; c++) {
			const Cell *x = &g.c[r * g.cols + c];
			if (x->len) memcpy(s + n, grid_text(x), x->len), n += x->len;
		}
	s[n] = 0;
	return s;
}

static int exists(const char *p) { struct stat st; return !lstat(p, &st); }

static void at(const char *name)
{
	long l = find(name);
	CHECK(l >= 0);
	core_goto(&e, (size_t)l, 0);
	tools_moved(&e);
}


static void P(const char *what) { printf("== %s\n   path=%s line=%zu col=%zu mod=%d msg=[%s]\n", what, e.buf->path ? e.buf->path : "(none)", e.win->line, e.win->col, core_modified(e.buf), e.msg); }
static void dump(void) { for (size_t l = 0; l < core_lines(&e); l++) printf("   |%s|\n", line(l)); }
static void touch(const char *p, const char *s) { FILE *f = fopen(p, "w"); if (f) { fputs(s, f); fclose(f); } }
static const char *slurp(const char *p) { static char b[256]; FILE *f = fopen(p, "r"); size_t n = f ? fread(b, 1, 255, f) : 0; b[n] = 0; if (f) fclose(f); return f ? b : "(absent)"; }
static void cur(void) { const char *s = screen(); (void)s; printf("   cursor cell row %d col %d; row text: ", g.crow, g.ccol); for (int c = 0; c < 40; c++) { const Cell *x = &g.c[g.crow * g.cols + c]; if (x->len) printf("%.*s", x->len, grid_text(x)); } printf("|\n"); }
