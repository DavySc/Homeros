/* Diagnostics against Neovim (package 4): replays the cases that
   tests/test_core_diag.py recorded (a text, its diagnostics, a window, the
   cursor, 'leftcol') and compares the view, each window row's characters
   and each cell's diagnostic highlight (u underline, v virtual text, s
   sign; 1 error .. 4 hint; "u3/u2" either: tied underlines), then what
   C-w d's float (vim.diagnostic.open_float()) shows: its text and each
   byte's highlight group.  The diagnostics come from a fake language
   server (test_core_diag.py --serve), as from a real one.
   usage: test_core_diag [FILE] (default the .txt), -v prints every
   difference */
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "check.h"
#include "core.h"
#include "keys.h"
#include "loop.h"
#include "lsp.h"
#include "syntax.h"
#include "../src/core/core_int.h"

static char line[1 << 16];

static void hex(const char *h, FILE *o, char *s)
{
	for (unsigned b; h[0] && h[1] && sscanf(h, "%2x", &b) == 1; h += 2)
		if (o) fputc((int)b, o);
		else *s++ = (char)b;
	if (s) *s = 0;
}

/* a cell's code, as the .py records it */
static const char *code(const Cell *x)
{
	static const char *const u[] = { "u1", "u2", "u3", "u4" }, *const v[] = { "v1", "v2", "v3", "v4" },
	                         *const s[] = { "s1", "s2", "s3", "s4" };
	if (x->ul >= FACE_DIAG_UNDER_ERROR && x->ul <= FACE_DIAG_UNDER_HINT) return u[x->ul - FACE_DIAG_UNDER_ERROR];
	if (x->face >= FACE_DIAG_VT_ERROR && x->face <= FACE_DIAG_VT_HINT) return v[x->face - FACE_DIAG_VT_ERROR];
	if (x->face >= FACE_DIAG_ERROR && x->face <= FACE_DIAG_HINT) return s[x->face - FACE_DIAG_ERROR];
	return ".";
}

/* the cells' codes against those recorded, where "u3/u2" takes either */
static int same(const char *got, const char *want)
{
	for (;;) {
		size_t g = strcspn(got, " "), w = strcspn(want, " "), ok = 0;
		for (const char *a = want; a < want + w; a += strcspn(a, "/ ") + (a[strcspn(a, "/ ")] == '/'))
			ok |= strcspn(a, "/ ") == g && !strncmp(a, got, g);
		if (!ok || !got[g] != !want[w]) return 0;
		if (!got[g]) return 1;
		got += g + 1, want += w + 1;
	}
}

/* file, with text written first, in a rows x cols window, once the
   server's n diagnostics for it are in */
static void open_diag(Editor *e, Grid *g, const char *file, const char *text, int rows, int cols, int n)
{
	FILE *o = fopen(file, "w");
	CHECK(o && fputs(text, o) >= 0 && !fclose(o));
	CHECK(!core_open(e, file) && !grid_resize(g, rows, cols));
	int have = 0;
	for (int t = 0; t < 500 && have < n; t++) {
		loop_once(10);
		lsp_diags(e->buf->lsp, &have);
	}
	CHECK(have == n);
	layout_resize(e, rows, cols);
}

static void close_diag(Editor *e, Grid *g, const char *file)
{
	core_free(e);
	grid_free(g);
	unlink(file);
}

/* two pieces after line 0's end (Buf.eol) */
static const VirtText *pieces;
static int eol(const Buf *b, size_t l, const VirtText **v) { (void)b; return *v = pieces, l ? 0 : 2; }

int main(int argc, char **argv)
{
	static Editor e;
	const char *path = "tests/test_core_diag.txt";
	int verbose = 0;
	for (int i = 1; i < argc; i++) if (!strcmp(argv[i], "-v")) verbose = 1; else path = argv[i];
	/* the server runs in the files' directory: absolute paths */
	static char py[PATH_MAX], txt[PATH_MAX], dir[] = "/tmp/core_diagXXXXXX", file[PATH_MAX + 32];
	CHECK(realpath("tests/test_core_diag.py", py) && realpath(path, txt) && mkdtemp(dir));
	static const char *const roots[] = { NULL };
	const char *sargv[] = { "python3", py, "--serve", txt, NULL };
	/* the frame-time case below: its own server, the only row while it runs
	   (a file type with no grammar, as the cases'); then an Org file's */
	static char big[PATH_MAX + 32];
	snprintf(big, sizeof big, "%s/big.txt", dir);
	const char *bargv[] = { "python3", py, "--serve", big, NULL };
	LspServer table[2] = { { "text", "diag", sargv, roots, 0 }, { 0 } },
	          btab[3] = { { "text", "dbig", bargv, roots, 0 }, { "org", "org", bargv, roots, 0 }, { 0 } };
	lsp_servers = table;
	/* one server for all cases: a file of none stays open */
	snprintf(file, sizeof file, "%s/keep.txt", dir);
	FILE *o = fopen(file, "w");
	CHECK(o && !fclose(o));
	Text *kt = text_new("", 0);
	LspDoc *keep = lsp_open(file, kt);
	CHECK(kt && keep);
	static char want[200][4096], codes[200][1 << 14], fwant[1 << 14], fhl[1 << 14];
	int rows = 0, cols = 0, wrap = 0, n = 0, nd = 0, ncase = 0, bad = 0;
	size_t cl = 0, cc = 0, left = 0, top = 0, wleft = 0, skip = 0, pl = 0, pc = 0;
	FILE *f = fopen(path, "r");
	CHECK(f);
	while (fgets(line, sizeof line, f)) {
		line[strcspn(line, "\n")] = 0;
		if (line[0] == 'C') {
			CHECK(sscanf(line, "C %d %d %d %zu %zu %zu", &rows, &cols, &wrap, &cl, &cc, &left) == 6);
			n = 0, nd = 0, fwant[0] = 0;
		} else if (line[0] == 'D') nd++;
		else if (line[0] == 'P') hex(line + 2, NULL, fwant);
		else if (line[0] == 'H') { CHECK(strlen(line + 2) < sizeof fhl); strcpy(fhl, line + 2); }
		else if (line[0] == 'W') CHECK(sscanf(line, "W %zu %zu %zu %zu %zu", &top, &wleft, &skip, &pl, &pc) == 5);
		else if (line[0] == 'F') {
			snprintf(file, sizeof file, "%s/%d.txt", dir, ncase);
			FILE *o = fopen(file, "w");
			CHECK(o);
			hex(line + 2, o, NULL);
			CHECK(!fclose(o));
		} else if (line[0] == 'R') {
			CHECK(n < 200);
			hex(line + 2, NULL, want[n]);
			for (size_t k = strlen(want[n]); k && want[n][k - 1] == ' '; ) want[n][--k] = 0;
		} else if (line[0] == 'A') {
			CHECK(strlen(line + 2) < sizeof codes[n]);
			strcpy(codes[n++], line + 2);
		} else if (line[0] == 'E') {
			Grid g = { 0 };
			CHECK(!core_open(&e, file) && !grid_resize(&g, rows, cols));
			int have = 0;
			for (int t = 0; t < 500 && have < nd; t++) {
				loop_once(10);
				lsp_diags(e.buf->lsp, &have);
			}
			CHECK(have == nd);
			core_set_wrap(&e, wrap);
			layout_resize(&e, rows, cols);
			e.win->line = cl;
			e.win->col = cc;
			e.win->left = left;
			core_set_want(&e);
			core_update(&e);
			core_draw(&e, NULL, &g);
			const Win *w = e.win;
			int differ = 0;
			if (w->top != top || w->left != wleft || w->skipcol != skip || w->line != pl || w->col != pc) {
				differ++;
				fprintf(stderr, "case %d: view %zu %zu %zu cursor %zu,%zu, nvim %zu %zu %zu cursor %zu,%zu\n", ncase,
				        w->top, w->left, w->skipcol, w->line, w->col, top, wleft, skip, pl, pc);
			}
			for (int r = 0; r < w->h && r < n; r++) {
				static char got[4096], gcodes[1 << 14];
				size_t k = 0, kc = 0;
				const char *last = ".";
				for (int c = 0; c < w->w; c++) {
					const Cell *x = &g.c[(w->y + r) * g.cols + w->x + c];
					/* a double-width character's right half: its left's */
					const char *cd = x->len ? code(x) : last;
					kc += (size_t)sprintf(gcodes + kc, "%s%s", c ? " " : "", cd);
					last = cd;
					if (!x->len) continue;
					memcpy(got + k, grid_text(x), x->len);
					k += x->len;
				}
				while (k && got[k - 1] == ' ') k--;
				got[k] = 0;
				if ((strcmp(got, want[r]) || !same(gcodes, codes[r])) && (!differ++ || verbose))
					fprintf(stderr, "case %d (%dx%d%s, cursor %zu,%zu) row %d:\n  nvim [%s]\n  core [%s]\n  nvim %s\n  core %s\n",
					        ncase, rows, cols, wrap ? " wrap" : "", cl, cc, r, want[r], got, codes[r], gcodes);
			}
			/* C-w d: the float's lines and each byte's group (B Bold,
			   1..4 the severities, '.' NormalFloat), or none */
			keys_feed(&e, 23, 0);
			keys_feed(&e, ncase % 2 ? 4 : 'd', 0);   /* C-w d and C-w C-d */
			if (!e.pop != !fwant[0]) differ++, fprintf(stderr, "case %d: C-w d float %s, nvim's %s\n", ncase, e.pop ? "shown" : "none", fwant[0] ? "shown" : "none");
			else if (e.pop) {
				static char got[1 << 14], ghl[1 << 14];
				static unsigned char fc[1 << 14];
				size_t k = text_len(e.pop->buf->text) - 1;
				CHECK(k < sizeof got);
				text_read(e.pop->buf->text, 0, got, k);
				got[k] = 0;
				e.pop->buf->faces(e.pop->buf, 0, k, fc);
				for (size_t i = 0; i < k; i++)
					ghl[i] = fc[i] == FACE_BOLD_TEXT ? 'B' : fc[i] == FACE_STRING_SPECIAL_PATH ? 'P' : fc[i] >= FACE_DIAG_FLOAT_ERROR && fc[i] <= FACE_DIAG_FLOAT_HINT ? (char)('1' + fc[i] - FACE_DIAG_FLOAT_ERROR) : '.';
				ghl[k] = 0;
				if (strcmp(got, fwant) || strcmp(ghl, fhl))
					differ++, fprintf(stderr, "case %d C-w d:\n  nvim [%s]\n  core [%s]\n  nvim %s\n  core %s\n", ncase, fwant, got, fhl, ghl);
			}
			bad += differ > 0;
			core_free(&e);
			grid_free(&g);
			unlink(file);
			ncase++;
		}
	}
	fclose(f);
	/* the frame gate (DESIGN.md: 2 ms): a line's underlines cost its own
	   diagnostics, not every one before it.  2000 lines "ab", one
	   diagnostic each: a window at the end draws within a small factor of
	   one at the top (review of PR 120, finding 1) */
	{
		enum { NL = 2000 };
		FILE *o = fopen(big, "w");
		CHECK(o);
		for (int i = 0; i < NL; i++) fprintf(o, "D %d %d 1 78\n", 3 * i, 3 * i + 1);
		fputs("F ", o);
		for (int i = 0; i < NL; i++) fputs("61620a", o);
		/* case 1: the two windows below */
		CHECK(fputs("\nE\nD 0 1 1 6d30\nD 6 7 1 6d32\nF 61620a63640a65660a\nE\nD 0 10 1 6d\nF 61205c616c7068612062\nE\nD 0 300 1 6d\nF ", o) >= 0
		      && !fclose(o));
		/* case 3: a hundred double-width characters (the "<<<" case) */
		CHECK((o = fopen(big, "a")));
		for (int i = 0; i < 100; i++) fputs("e6bca2", o);
		/* case 4: a message beside the pieces of Buf.eol */
		CHECK(fputs("0a790a\nE\nD 0 6 1 44494147\nF 73656c65637420310a620a\nE\n", o) >= 0 && !fclose(o));
		snprintf(file, sizeof file, "%s/0.txt", dir);
		lsp_servers = btab;
		static char text[3 * NL + 1];
		for (int i = 0; i < NL; i++) memcpy(text + 3 * i, "ab\n", 3);
		Grid g = { 0 };
		open_diag(&e, &g, file, text, 40, 120, NL);
		long long best[2];
		for (int at = 0; at < 2; at++) {
			e.win->line = at ? NL - 1 : 0;
			core_update(&e);
			best[at] = -1;
			for (int k = 0; k < 20; k++) {
				long long t0 = loop_now();
				core_draw(&e, NULL, &g);
				long long d = loop_now() - t0;
				if (best[at] < 0 || d < best[at]) best[at] = d;
			}
		}
		/* measured, ASan, 3 runs each: top 0.18 to 0.30 ms; end 1.2 to 1.6
		   ms, 0.56 to 1.0 ms with no underlines at all, 490 to 530 ms
		   without the skip */
		CHECK(best[1] < 20 * best[0] + 1000000);
		close_diag(&e, &g, file);
	}
	/* two windows on one buffer: both show the message on the current
	   window's cursor line, where the buffer's CursorMoved put it, as
	   Neovim does (measured by the review of PR 120) */
	{
		snprintf(file, sizeof file, "%s/1.txt", dir);
		Grid g = { 0 };
		open_diag(&e, &g, file, "ab\ncd\nef\n", 20, 40, 2);
		CHECK(!core_split(&e, 0, 0));
		Win *other = e.wins == e.win ? e.wins->next : e.wins;
		CHECK(other && other != e.win);
		e.win->line = 0;
		other->line = 2;
		core_update(&e);
		core_draw(&e, NULL, &g);
		/* each window's rows 0 and 2: the message on row 0 only */
		const Win *ws[2] = { e.win, other };
		for (int i = 0; i < 2; i++)
			for (int r = 0; r < 3; r += 2) {
				char row[256];
				size_t k = 0;
				for (int c = 0; c < ws[i]->w; c++) {
					const Cell *x = &g.c[(ws[i]->y + r) * g.cols + ws[i]->x + c];
					if (x->len == 1) row[k++] = *grid_text(x);
				}
				row[k] = 0;
				CHECK(!strstr(row, "m0") == (r != 0) && !strstr(row, "m2"));
			}
		/* the message's four blanks take the cursor line's CursorLine
		   (hl_mode combine) */
		int sq = -1;
		for (int c = 4; c < e.win->w && sq < 0; c++)
			if (!memcmp(grid_text(&g.c[e.win->y * g.cols + e.win->x + c]), "\xe2\x96\xa0", 3)) sq = c;
		CHECK(sq >= 4);
		for (int c = sq - 4; c < sq; c++) CHECK(g.c[e.win->y * g.cols + e.win->x + c].bg == FACE_CURSOR_LINE);
		/* core_float's faces in a Markdown float follow its lines past a
		   leading newline (dropped) and a thematic break, which keeps
		   Markdown's, as do the newlines whatever face they were given */
		static const char md[] = "\na\n\n---\n\nb";
		unsigned char fa[sizeof md - 1] = { FACE_DIAG_FLOAT_INFO, FACE_BOLD_TEXT, FACE_DIAG_FLOAT_WARN }, got[512], syn[512];
		fa[sizeof md - 2] = FACE_DIAG_FLOAT_HINT;
		/* 'hlsearch' shows in the float too, which has no undo (a search
		   once asked it for undo_seq() and crashed) */
		for (const char *k = "/b\r"; *k; k++) keys_feed(&e, (unsigned char)*k, 0);
		core_float(&e, md, sizeof md - 1, 1, fa);
		CHECK(e.pop);
		Buf *pb = e.pop->buf;
		size_t pn = text_len(pb->text);
		CHECK(pn <= sizeof got && pn > 4);
		pb->faces(pb, 0, pn, got);
		syntax_faces(pb->syn, 0, pn, syn);
		CHECK(got[0] == FACE_BOLD_TEXT && got[pn - 2] == FACE_DIAG_FLOAT_HINT && !memcmp(got + 1, syn + 1, pn - 3));
		core_draw(&e, NULL, &g);
		int hit = 0;
		for (int r = 0; r < e.pop->h; r++)
			for (int c = 0; c < e.pop->w; c++) {
				const Cell *x = &g.c[(e.pop->y + r) * g.cols + e.pop->x + c];
				hit += x->len == 1 && *grid_text(x) == 'b' && x->bg == FACE_SEARCH;
			}
		CHECK(hit == 1);
		core_float(&e, NULL, 0, 0, NULL);
		close_diag(&e, &g, file);
	}
	/* a diagnostic over an Org entity: its concealed character is not
	   underlined, the rest is (Neovim: the cchar keeps Conceal's attribute,
	   measured on an extmark's conceal) */
	{
		snprintf(file, sizeof file, "%s/2.org", dir);
		Grid g = { 0 };
		open_diag(&e, &g, file, "a \\alpha b\ny\n", 10, 40, 1);
		e.win->line = 1;
		core_update(&e);
		core_draw(&e, NULL, &g);
		int alpha = -1, a = -1;
		for (int c = 0; c < e.win->w; c++) {
			const Cell *x = &g.c[e.win->y * g.cols + e.win->x + c];
			if (x->len == 2 && !memcmp(grid_text(x), "\xce\xb1", 2)) alpha = c;
			if (x->len == 1 && *grid_text(x) == 'a' && a < 0) a = c;
		}
		CHECK(a >= 0 && alpha > a);
		CHECK(g.c[e.win->y * g.cols + e.win->x + a].ul && !g.c[e.win->y * g.cols + e.win->x + alpha].ul);
		close_diag(&e, &g, file);
	}
	/* the blank that "<<<" leaves of a double-width character keeps the
	   character's underline (measured: wrap, nonumber, the sign column,
	   20 columns, the cursor at the end of a line of a hundred: "<<<" covers
	   the sign column and the first cell of a character) */
	{
		snprintf(file, sizeof file, "%s/3.txt", dir);
		char text[304] = "";
		for (int i = 0; i < 100; i++) strcat(text, "\xe6\xbc\xa2");
		strcat(text, "\ny\n");
		Grid g = { 0 };
		open_diag(&e, &g, file, text, 6, 20, 1);
		e.buf->nonumber = 1;
		core_set_wrap(&e, 1);
		core_goto(&e, 0, 297);
		core_draw(&e, NULL, &g);
		const Cell *x = &g.c[e.win->y * g.cols + e.win->x];
		CHECK(e.win->skipcol > 0 && *grid_text(&x[2]) == '<' && *grid_text(&x[3]) == ' ' && x[3].ul && !x[2].ul);
		close_diag(&e, &g, file);
	}
	/* Buf.eol's pieces and the diagnostic's message on one line, cut at the
	   window's edge: the first row of nvim 0.12.7, an extmark's virt_text
	   (eol, hl_mode combine) and vim.diagnostic's (virtual_text, no
	   signs) on "select 1", 'columns' as given (measured) */
	{
		static const VirtText rows[] = { { "  5 rows", FACE_COMMENT }, { " x", FACE_DIAG_ERROR } },
		                      wide[] = { { "  \xe6\x97\xa5\xe6\x9c\xac", FACE_COMMENT }, { " x", FACE_DIAG_ERROR } };
		static const struct { const VirtText *v; int cols; const char *row; } c4[] = {
			{ rows, 40, "select 1   5 rows x     \xe2\x96\xa0 DIAG" }, { rows, 26, "select 1   5 rows x     \xe2\x96\xa0" },
			{ rows, 21, "select 1   5 rows x" }, { rows, 18, "select 1   5 rows" }, { rows, 16, "select 1   5 row" },
			{ wide, 26, "select 1   \xe6\x97\xa5\xe6\x9c\xac x     \xe2\x96\xa0 DI" }, { wide, 16, "select 1   \xe6\x97\xa5\xe6\x9c\xac" },
			{ wide, 14, "select 1   \xe6\x97\xa5" }, { wide, 12, "select 1" },
		};
		snprintf(file, sizeof file, "%s/4.txt", dir);
		Grid g = { 0 };
		open_diag(&e, &g, file, "select 1\nb\n", 6, 42, 1);
		e.buf->nonumber = 1, e.buf->eol = eol;
		for (size_t i = 0; i < sizeof c4 / sizeof *c4; i++)
			for (int on = 1; on >= 0; on--) {   /* the cursor off the line: the pieces alone */
				pieces = c4[i].v, e.win->line = !on;
				int nw = win_numw(e.win);
				CHECK(!grid_resize(&g, 6, nw + c4[i].cols));
				layout_resize(&e, 6, nw + c4[i].cols);
				core_update(&e);
				core_draw(&e, NULL, &g);
				char row[256], want4[64];
				size_t k = 0;
				const Cell *x = &g.c[e.win->y * g.cols + e.win->x + nw];
				for (int c = 0; c < c4[i].cols; c++) memcpy(row + k, grid_text(&x[c]), x[c].len), k += x[c].len;
				while (k && row[k - 1] == ' ') k--;
				row[k] = 0;
				snprintf(want4, sizeof want4, "%s", c4[i].row);
				if (!on && strstr(want4, "x  ")) strstr(want4, "x  ")[1] = 0;
				if (strcmp(row, want4)) fprintf(stderr, "eol %zu, cursor %d:\n  nvim [%s]\n  core [%s]\n", i, on, want4, row);
				CHECK(!strcmp(row, want4));
				/* each in its face, on the cursor line's background */
				CHECK(c4[i].cols < 20 || (x[11].face == FACE_COMMENT && x[i < 5 ? 18 : 16].face == FACE_DIAG_ERROR && x[11].bg == (on ? FACE_CURSOR_LINE : FACE_NONE)));
			}
		close_diag(&e, &g, file);
		unlink(big);
		lsp_servers = table;
	}
	lsp_close(keep);
	text_free(kt);
	snprintf(file, sizeof file, "%s/keep.txt", dir);
	unlink(file);
	rmdir(dir);
	if (bad) { printf("test_core_diag: %d of %d cases differ from Neovim\n", bad, ncase); return 1; }
	printf("test_core_diag: %d cases match Neovim\n", ncase);
	return 0;
}
