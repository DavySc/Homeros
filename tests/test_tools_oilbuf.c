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
#include "loop.h"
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
		if (p && p > s + 1 && p[-1] == ' ' && p[-2] == ' ' && !p[strlen(name)]) return (long)l;   /* after the icon's two */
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

int main(void)
{
	char url[64], cwd[64];
	CHECK(mkdtemp(dir) && !chdir(dir) && !setenv("HOME", dir, 1));
	snprintf(url, sizeof url, "oil://%s/", dir);
	FILE *f = fopen("a.txt", "w");
	CHECK(f && fputs("hi\n", f) >= 0 && !fclose(f));
	CHECK(!mkdir("sub", 0700) && (f = fopen("b.c", "w")) && !fclose(f) && (f = fopen("sub/in", "w")) && !fclose(f));
	CHECK(!core_open(&e, "a.txt"));
	Buf *a = e.buf;

	/* SPC e: the file's directory, the cursor on its name's first byte */
	type(" e");
	CHECK(!strcmp(e.buf->path, url) && core_lines(&e) == 4 && !core_modified(e.buf));
	CHECK(strstr(line(0), " ../") && strstr(line(1), " sub/") && find("b.c") == 3);
	CHECK(find("a.txt") == (long)e.win->line && !strcmp(line(e.win->line) + e.win->col, "a.txt"));
	/* the ids are hidden, the cursor's line too, and the cursor is drawn
	   on the name */
	const char *s = screen();
	CHECK(!strstr(s, "/00") && strstr(s, "a.txt"));
	const Cell *cc = &g.c[g.crow * g.cols + g.ccol];
	CHECK(cc->len == 1 && *grid_text(cc) == 'a' && *grid_text(cc + 1) == '.');
	/* and after the name's end in Insert mode (A) */
	int c0 = g.ccol;
	type("A");
	screen();
	CHECK(g.ccol == c0 + 5);
	/* 'concealcursor' by mode: with "n" the ids show while typing */
	e.buf->concealcursor = "n";
	CHECK(strstr(screen(), "/00"));
	e.buf->concealcursor = "nvic";
	type("\x1b");
	/* 0 and I stay on the name (constrain_cursor) */
	type("0");
	CHECK(!strcmp(line(e.win->line) + e.win->col, "a.txt"));
	type("I");
	CHECK(!strcmp(line(e.win->line) + e.win->col, "a.txt"));   /* InsertEnter */
	type("\x1b");

	/* a rename: :w shows it and waits; y does it, and the buffer is the
	   directory again, with no undo back past it */
	type("$xxxadoc\x1b:w\r");
	CHECK(strstr(screen(), "MOVE a.txt -> a.doc") && strstr(screen(), "[Y]es    [N]o"));
	CHECK(exists("a.txt") && core_modified(e.buf));
	type("y");
	CHECK(exists("a.doc") && !exists("a.txt") && !core_modified(e.buf) && !strstr(screen(), "[Y]es"));
	CHECK(find("a.doc") == (long)e.win->line && find("a.txt") < 0);
	type("u");
	CHECK(!core_modified(e.buf) && find("a.doc") >= 0);

	/* a new file and directory, and a delete: n keeps the edits, a
	   second :w and y does them */
	type("Gonew.txt\x1bod/\x1b");
	at("b.c");
	type("dd:w\r");
	s = screen();
	CHECK(strstr(s, "CREATE new.txt") && strstr(s, "CREATE d/") && strstr(s, "DELETE b.c"));
	type("n");
	CHECK(!strstr(screen(), "[Y]es") && core_modified(e.buf) && exists("b.c") && !exists("new.txt"));
	/* the float takes every key: dd does nothing, Esc is n */
	size_t nl = core_lines(&e);
	type(":w\rdd\x1b");
	CHECK(!strstr(screen(), "[Y]es") && core_lines(&e) == nl && exists("b.c") && !exists("new.txt"));
	type(":w\ry");
	CHECK(!exists("b.c") && exists("new.txt") && exists("d") && !core_modified(e.buf));
	CHECK(find("d/") == 1 && find("new.txt") > 2);

	/* a line that does not parse: named, the cursor on it, nothing done */
	type("Goa.doc\x1bgg:w\r");
	CHECK(strstr(e.msg, "Duplicate filename") && e.win->line == core_lines(&e) - 1 && !strstr(screen(), "[Y]es"));
	type("dd");

	/* C-l with edits asks first; y lists the directory again */
	type("Gox\x1b\x0c");
	CHECK(strstr(screen(), "Discard changes?"));
	type("n");
	CHECK(core_modified(e.buf) && !strcmp(line(core_lines(&e) - 1), "x"));
	type("\x0cy");
	CHECK(!core_modified(e.buf) && find("x") < 0);

	/* :e lists the directory again, :e! drops the edits too (oil's
	   BufReadCmd); a float longer than the screen scrolls with j and k */
	FILE *o = fopen("late", "w");
	CHECK(o && !fclose(o) && !symlink("sub", "ln"));
	type(":e\r");
	CHECK(find("late") >= 0 && !core_modified(e.buf));

	/* a file made or deleted outside shows when the watch reads it
	   (watch_for_changes), the cursor on the entry and column it was on,
	   in Insert mode too (review of PR 206); a rename to a name as long
	   shows; a buffer not on screen gives its watch back and is read
	   when shown again (oil_dirty); a changed buffer keeps its edits */
	Buf *top = e.buf;
	at("new.txt");
	type("l");
	CHECK((o = fopen("aaa", "w")) && !fclose(o));
	core_watch(&e, top->watch);
	CHECK(find("aaa") >= 0 && find("aaa") < (long)e.win->line && !strcmp(line(e.win->line) + e.win->col, "ew.txt"));
	/* a read with nothing changed there (the fd is every directory's)
	   leaves the buffer and cursor as they are */
	size_t col = e.win->col;
	type("Ox\x1bu");   /* unmodified again, with a redo */
	core_watch(&e, top->watch);
	CHECK(e.win->col == col && !core_modified(top));
	type("\x12");
	CHECK(core_modified(top));
	type("u");
	type("A");
	CHECK(!core_modified(top) && !rename("aaa", "aab"));
	core_watch(&e, top->watch);
	CHECK(find("aab") >= 0 && find("aaa") < 0);
	type("xy\x1b");
	CHECK(find("new.txtxy") >= 0);
	/* what it missed shows once u has taken its edits back (Davy, 2026-12-23) */
	*e.msg = 0;
	CHECK((o = fopen("aac", "w")) && !fclose(o));
	core_watch(&e, top->watch);
	type("ix\x1b");
	CHECK(find("aac") < 0 && core_modified(top) && !strstr(e.msg, "W11"));
	type("u");
	loop_once(0);
	CHECK(find("aac") < 0);
	type("u");
	core_changed = 0;
	for (int i = 0; i < 300 && find("aac") < 0; i++) loop_once(10);   /* once the directory is quiet (settle) */
	CHECK(find("aac") >= 0 && !core_modified(top) && core_changed && !remove("aac"));
	core_watch(&e, top->watch);
	CHECK(find("aac") < 0);
	type(":e!\r");
	size_t len = text_len(top->text);
	CHECK(!core_modified(top) && !tools_oil(&e, "/") && !remove("aab"));
	tools_moved(&e);
	CHECK(top->watch < 0 && text_len(top->text) == len && !core_buf_enter(&e, top));
	tools_moved(&e);
	CHECK(top->watch >= 0 && text_len(top->text) < len && find("aab") < 0);
	/* a window not current is read too and keeps its line: the entry
	   under the cursor is the current window's (review of PR 206) */
	at("new.txt");
	CHECK((o = fopen("sub/late", "w")) && !fclose(o));
	CHECK(!core_split(&e, 1, 0));
	at("sub/");
	type("\r");
	at("late");
	Win *ow = e.wins;
	while (ow->buf != top) ow = ow->next;
	size_t ol = ow->line;
	len = text_len(top->text);
	CHECK((o = fopen("zzz", "w")) && !fclose(o));
	core_watch(&e, top->watch);
	CHECK(text_len(top->text) > len && ow->line == ol && find("late") == (long)e.win->line);
	/* shown again by -: watched before it is read */
	CHECK(!remove("zzz") && !remove("sub/late"));
	CHECK(!core_only(&e));
	type("gg-");
	CHECK(e.buf == top && top->watch >= 0 && find("zzz") < 0);
	/* a frame (tab page) of its own on another file: the first frame still
	   shows the buffer, which keeps its watch and follows (nvim_list_wins;
	   review of PR 206) */
	len = text_len(top->text);
	CHECK(!core_tabnew(&e, "") && e.buf != top);
	tools_moved(&e);
	CHECK(top->watch >= 0 && (o = fopen("zzz", "w")) && !fclose(o));
	core_watch(&e, top->watch);
	CHECK(text_len(top->text) > len && !remove("zzz") && !core_close(&e, 0) && e.buf == top);
	core_watch(&e, top->watch);
	CHECK(text_len(top->text) == len);
	type("Goedit\x1b");
	CHECK((o = fopen("aaa", "w")) && !fclose(o));
	core_watch(&e, top->watch);
	CHECK(find("aaa") < 0 && !strcmp(line(core_lines(&e) - 1), "edit") && core_modified(top) && !remove("aaa"));
	type(":e!\r");
	CHECK(find("aaa") < 0 && strcmp(line(core_lines(&e) - 1), "edit"));
	for (int i = 0; i < 30; i++) {
		char k[16];
		snprintf(k, sizeof k, "Gof%02d\x1b", i);
		type(k);
	}
	type(":e\r");
	CHECK(strstr(e.msg, "E37") && core_modified(e.buf));
	type(":wa\r");
	s = screen();
	CHECK(strstr(s, "CREATE f00") && !strstr(s, "CREATE f29") && strstr(s, "of 30, j k"));
	for (int i = 0; i < 30; i++) type("j");
	s = screen();
	CHECK(!strstr(s, "CREATE f00") && strstr(s, "CREATE f29"));
	type("n:e!\r");
	CHECK(!core_modified(e.buf) && find("f00") < 0 && find("late") >= 0);

	/* a directory copied into itself: said, nothing done */
	at("sub/");
	type("yy\rp:w\r");
	CHECK(strstr(e.msg, "cycle") && !strstr(screen(), "[Y]es") && core_modified(e.buf) && e.win->line == 1);   /* the cursor stays on the pasted line */
	type(":e!\r-");

	/* a directory that cannot be read says why (one not there is empty,
	   to be made) */
	char nd[64];
	snprintf(nd, sizeof nd, "%s/a.doc/", dir);
	CHECK(!tools_oil(&e, nd) && strstr(e.msg, "ENOTDIR"));
	/* - at / stays */
	CHECK(!tools_oil(&e, "/"));
	type("-");
	CHECK(!strcmp(e.buf->path, "oil:///"));
	CHECK(!tools_oil(&e, dir));

	/* a changed buffer left and shown again keeps its edits; Enter on a
	   line renamed but not saved saves first */
	at("a.doc");
	type("A2\x1b");
	CHECK(!tools_oil(&e, "/") && !tools_oil(&e, dir) && core_modified(e.buf) && find("a.doc2") >= 0);
	at("a.doc2");
	type("\r");
	CHECK(strstr(screen(), "MOVE a.doc -> a.doc2") && !strncmp(e.buf->path, "oil://", 6));
	type("n\x0cy");
	CHECK(!core_modified(e.buf) && find("a.doc") >= 0);

	/* Enter on a directory, - back up with the cursor on it */
	at("sub/");
	type("\r");
	snprintf(url, sizeof url, "oil://%s/sub/", dir);
	CHECK(!strcmp(e.buf->path, url) && find("in") == 1);
	/* Visual mode's keys are its own: _ a motion */
	type("v_\x1b");
	CHECK(!strcmp(e.buf->path, url));
	/* one :w does every changed directory and shows them all again
	   (rerender_all_oil_buffers); a path outside the cwd under ~ as ~/ */
	Buf *sb = e.buf;
	type("Gofromsub\x1b-");
	snprintf(url, sizeof url, "oil://%s/", dir);
	CHECK(!strcmp(e.buf->path, url) && find("sub/") == (long)e.win->line);
	CHECK(!chdir("/"));
	type("Gofromtop\x1b:w\r");
	s = screen();
	CHECK(strstr(s, "CREATE ~/sub/fromsub") && strstr(s, "CREATE ~/fromtop"));
	type("y");
	CHECK(!chdir(dir) && exists("sub/fromsub") && exists("fromtop") && !core_modified(sb) && !core_modified(e.buf));
	/* a link to a directory opens as one */
	at("ln/ -> sub/");
	type("\r");
	CHECK(strstr(e.buf->path, "/ln/") && find("fromsub") >= 0);
	type("-");
	/* Enter on ../ goes up too */
	type("gg\r");
	CHECK(!strncmp(e.buf->path, "oil://", 6) && strlen(e.buf->path) < strlen(url));
	type("-");
	CHECK(strlen(e.buf->path) < strlen(url) - 4);   /* - from the parent: its parent */

	/* back in the directory (from a file, so this window left two
	   buffers for it and q below tells newest from oldest), Enter on a
	   file opens it in this window */
	type(":e a.doc\r");
	CHECK(!tools_oil(&e, dir));
	CHECK(!strcmp(e.buf->path, url));
	at("new.txt");
	type("\r");
	CHECK(e.buf->path && !strcmp(e.buf->full + strlen(dir), "/new.txt"));
	/* C-s: a vertical split, C-h a split, C-t a frame */
	type("-");
	at("a.doc");
	type("\x13");
	CHECK(e.wins->next && !strcmp(e.buf->full + strlen(dir), "/a.doc") && e.win->x > 0);
	CHECK(!core_close(&e, 0) && !strncmp(e.buf->path, "oil://", 6));
	type("\x08");
	CHECK(e.wins->next && !strcmp(e.buf->full + strlen(dir), "/a.doc") && e.win->x == 0);
	CHECK(!core_close(&e, 0));
	type("\x14");
	CHECK(e.tabs->next && e.tab == e.tabs->next && !strcmp(e.buf->full + strlen(dir), "/a.doc"));
	CHECK(!core_tabclose(&e, NULL) && !strncmp(e.buf->path, "oil://", 6));

	/* Enter on a line not saved yet saves first */
	type("Gonewer\x1b\r");
	CHECK(strstr(screen(), "CREATE newer"));
	type("y");
	CHECK(exists("newer") && !core_modified(e.buf));

	/* _ the cwd; q back to the buffer before the file manager */
	CHECK(!chdir("sub") && getcwd(cwd, sizeof cwd));
	type("_");
	CHECK(find("in") > 0 && strstr(e.buf->path, "/sub/"));
	/* q: the buffer this window left for the file manager last, which
	   is the alternate file meanwhile (BufEnter's setreg('#')) */
	CHECK(e.win->alt && !strcmp(e.win->alt->full + strlen(dir), "/new.txt"));
	type("q");
	CHECK(e.buf->path && !strcmp(e.buf->full + strlen(dir), "/new.txt"));
	/* a window with none (split from one on the file manager): :bprev,
	   and the file manager's buffer goes */
	CHECK(!tools_oil(&e, NULL) && !core_split(&e, 0, 0));
	int nr = e.buf->nr;
	type("q");
	CHECK(!core_buf_find(&e, nr) && !(e.buf->path && !strncmp(e.buf->path, "oil://", 6)));
	/* :e of a file not there yet, made by :w (ex_edit()) */
	type(":e brand.sql\riselect 1\x1b:w\r");
	CHECK(exists("brand.sql") && e.buf->path && !strcmp(e.buf->path, "brand.sql"));
	type("ccchanged\x1b:e\r");
	CHECK(strstr(e.msg, "E37") && core_modified(e.buf));
	type(":e!\r");
	CHECK(!core_modified(e.buf) && !strcmp(line(0), "select 1"));

	/* an open file with unsaved text goes with its renames: its new name
	   and grammar, the text and undo kept, its new journal with the text in
	   it, and :w writes there (update_moved_buffers) */
	Buf *mv = e.buf;
	type("ccunsaved\x1b");
	CHECK(mv->syn && !tools_oil(&e, NULL));
	at("brand.sql");
	type("Cbrand.txt\x1b:w\ry");
	CHECK(exists("brand.txt") && !exists("brand.sql"));
	CHECK(!strcmp(mv->full + strlen(cwd), "/brand.txt") && !mv->syn && core_modified(mv));
	CHECK(!system("grep -qs unsaved \"${XDG_STATE_HOME:-$HOME/.local/state}\"/homeros/journal/*sub%brand.txt"));
	/* its directory too, the file manager's buffer on it following */
	type("-");
	at("sub/");
	type("Cmoved/\x1b:w\ry");
	CHECK(exists("../moved/brand.txt"));
	CHECK(strstr(mv->full, "/moved/brand.txt"));
	int moved = 0;
	for (Buf *x = e.bufs; x; x = x->next) {
		const char *u = x->path ? x->path : "";
		CHECK(!strstr(u, "/sub/"));
		moved += !strncmp(u, "oil://", 6) && strstr(u, "/moved/");
	}
	CHECK(moved);
	/* two renames onto names made meanwhile: the first error ends the run,
	   so it is the one shown, and both files and their targets stay.  The
	   actions run in the order the names were first listed, and readdir's
	   differs per file system: r1 is listed before r2 exists */
	CHECK(!system("echo 1 >../r1"));
	type(":e\r");
	CHECK(!system("echo 2 >../r2"));
	type(":e\r");
	at("r1");
	type("Cs1\x1b");
	at("r2");
	type("Cs2\x1b:w\r");
	CHECK(!system("echo 3 >../s1; echo 4 >../s2"));
	type("y");
	CHECK(strstr(e.msg, "EEXIST") && strstr(e.msg, "/r1 -> "));
	CHECK(!system("cat ../r1 ../r2 ../s1 ../s2 | tr -d '\\n' | grep -qx 1234"));
	CHECK(!core_buf_enter(&e, mv));
	type(":w\r");
	CHECK(!core_modified(mv) && !strstr(e.msg, "E13"));
	type("u");
	CHECK(!strcmp(line(0), "select 1"));
	/* another program's text of the same length, saved over the file while
	   the float waits, is not taken for ours (review of PR 372) */
	CHECK(!tools_oil(&e, NULL));
	at("brand.txt");
	type("Cbrand2.txt\x1b:w\r");
	CHECK(!system("tr a-z A-Z <brand.txt >t && mv t brand.txt"));
	type("y");
	CHECK(exists("brand2.txt") && core_write(&e, mv, 0) && strstr(e.msg, "E13"));
	(void)a;
	return 0;
}
