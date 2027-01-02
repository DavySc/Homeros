/* requirements (design/FEATURES.md): F1.15
   The session (session.h; Session.tla "ok"): editors that end and start one
   after another in child processes, as a crash's locks go only with its
   process.  What an editor had open and where its windows stood is written by
   one and compared by the next. */
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>
#include "check.h"
#include "core.h"
#include "loop.h"
#include "session.h"
#include "tools.h"
#include "../src/core/core_int.h"

static char dir[] = "/var/tmp/sessionXXXXXX";
static Editor e;
static Grid g;

/* fn in a process of its own, where the test goes on by its asserts */
static void child(void (*fn)(void))
{
	int w;
	fflush(stdout);
	pid_t p = fork();
	if (!p) { fn(); fflush(stdout); _exit(0); }
	CHECK(p > 0 && waitpid(p, &w, 0) == p && !w);
}

static void sh(const char *c) { CHECK(!system(c)); }

/* an editor starts: with a file, or without */
static void start(const char *file)
{
	CHECK(!core_open(&e, file) && !grid_resize(&g, 40, 120));
	core_session_start(&e, !file);
	core_draw(&e, NULL, &g);
}
static void keys(const char *s) { for (; *s; s++) keys_input(&e, *s == '\n' ? KEY_ENTER : *s == '\x1b' ? KEY_ESC : *s, 0); }
static void quits(void) { core_session_end(&e, 1); core_free(&e); }
static void dies(void) { core_session_end(&e, 0); _exit(0); }

/* every tab page's letter and windows: place, size, file or first bytes, cursor, top line; which is current */
static void shape(Str *s)
{
	s->n = 0;
	Tab *was = e.tab;
	for (Tab *t = e.tabs; t; t = t->next) {
		core_tab_enter(&e, t);
		core_draw(&e, NULL, &g);
		CHECK(!str_addf(s, "%s%c %d\n", t == was ? "*" : "", t->key, e.layout->set));
		for (Win *w = e.wins; w; w = w->next) {
			char b[8] = "";
			text_read(w->buf->text, 0, b, 5);
			CHECK(!str_addf(s, "%s%d,%d %dx%d %s %.5s %zu:%zu %zu\n", w == e.win ? ">" : "", w->y, w->x, w->h, w->w,
			                w->buf->path ? w->buf->full : "-", b, w->line, w->col, w->top));
		}
	}
	core_tab_enter(&e, was);
}
static void save_shape(void)
{
	Str s = { 0 };
	shape(&s);
	FILE *f = fopen("shape", "w");
	CHECK(f && fwrite(s.s, 1, s.n, f) == s.n && !fclose(f));
	str_free(&s);
}
static void check_shape(void)
{
	Str s = { 0 };
	static char was[8192];
	shape(&s);
	FILE *f = fopen("shape", "r");
	size_t n = f ? fread(was, 1, sizeof was - 1, f) : 0;
	was[n] = 0;
	if (strcmp(was, s.s)) printf("was:\n%sis:\n%s", was, s.s);
	CHECK(f && !fclose(f) && !strcmp(was, s.s));
	str_free(&s);
}
static int nbufs(void) { int n = 0; for (Buf *b = e.bufs; b; b = b->next) n++; return n; }
static int slot(int n) { char f[64]; snprintf(f, sizeof f, "state/homeros/session/%d", n); return !access(f, F_OK); }

/* a frame of four windows of uneven sizes, one inside the other's row, scrolled;
   a second with an unsaved text without a name beside a file */
static void arrange(void)
{
	keys(":e long\n30G:vs a\n:sp b\n:vs long\n");
	core_resize(&e, 1, 15, 1);
	core_win_goto(&e, 't', 1);
	core_resize(&e, 1, 31, 1);
	core_win_goto(&e, 'l', 1);
	core_resize(&e, 0, 9, 1);
	core_win_goto(&e, 'b', 1);
	keys("60Gzt");
	core_win_goto(&e, 'h', 1);
	keys(" 52:new\niunsaved\x1b");
	keys(":new\nisecond\x1b:e never\n:e hidden\n");
}
/* a random arrangement, whose layout is written before the look at every tab
   page widens a narrow window; none compared where a size was set on a tab
   page's only window, which grows the command line, as no layout says */
static int seed;
static int R(int n) { return rand() % n; }
static void any_crash(void)
{
	static const char *const files[] = { "a", "b", "long", "hidden" };
	char k[32];
	int skip = 0, names = 0;
	srand((unsigned)seed);
	start(NULL);
	keys(":e long\n");
	for (int i = R(14) + 3; i; i--) {
		int nw = 0;
		*k = 0;
		for (Win *w = e.wins; w; w = w->next) nw++;
		switch (R(10)) {
		case 0: case 1: snprintf(k, sizeof k, ":sp %s\n", files[R(4)]); break;
		case 2: case 3: snprintf(k, sizeof k, ":vs %s\n", files[R(4)]); break;
		case 4: core_win_goto(&e, 'w', 1 + R(nw)); break;
		case 5: core_resize(&e, R(2), 3 + R(30), 1); break;
		case 6: snprintf(k, sizeof k, "%dG%dl%s", 1 + R(100), R(6), R(2) ? "zt" : "zb"); break;
		case 7: if (e.buf->path && (nw > 1 || e.tabs->next)) keys(":q\n"); break;
		case 8: R(2) ? keys("gt") : (void)core_tabnew(&e, files[R(4)]); break;
		case 9: if (R(2)) keys("\x17="); else if (names < 2) snprintf(k, sizeof k, ":new\nitext%d\x1b", names++); break;
		}
		keys(k);
		core_draw(&e, NULL, &g);
		skip |= e.rows - e.layout->size[ROWS] - e.layout->top != 1;
	}
	core_session_end(&e, 0);
	unlink("shape");
	if (!skip) save_shape();
	_exit(0);
}
static void any_back(void)
{
	start(NULL);
	if (access("shape", F_OK)) _exit(0);
	check_shape();
	dies();
}
static void crash_all(void) { start(NULL); arrange(); keys("gt"); save_shape(); dies(); }
static void back(void)
{
	start(NULL);
	CHECK(!core_session_waits() && strstr(e.msg, "2 recovered"));
	check_shape();
	/* what no window shows is listed, and read when one does */
	Buf *h = core_buf_path(&e, "hidden");
	CHECK(h && core_buf_path(&e, "never") && nbufs() == 7 && !core_buf_path(&e, "never")->text && core_buf_path(&e, "never")->watch == -1);
	core_session_open(&e);
	check_shape();   /* once */
	dies();
}
static void quit_two(void) { start(NULL); keys(":e a\n:vs b\n"); save_shape(); quits(); }
static void on_s(void)
{
	start(NULL);
	CHECK(core_session_waits() && !e.buf->path && !e.wins->next);
	core_session_open(&e);
	CHECK(!core_session_waits() && strstr(e.msg, "last session is open again") && nbufs() == 2);
	check_shape();
	/* the one a quit left stays until this editor has written its own */
	CHECK(slot(1) && !slot(2));
	core_session_track(&e);
	for (int i = 0; i < 100 && !slot(2); i++) loop_once(100);
	CHECK(slot(2) && !slot(1));
	quits();
}
static void only_looks(void) { start(NULL); CHECK(core_session_waits()); quits(); }
static void both(void) { start(NULL); core_session_open(&e); CHECK(nbufs() == 2 && e.tabs->next && !e.tabs->next->next); quits(); CHECK(!slot(1) && !slot(2) && slot(3)); }
static void none(void) { start(NULL); CHECK(!core_session_waits() && !e.buf->path && !e.wins->next && !strstr(e.msg, "open again") && !strstr(e.msg, "E784") && e.tab->key == 'a'); quits(); }

/* a text without a name is gone after a quit, so its window is too; a file
   deleted from the list is on it again */
static void quit_nameless(void) { start(NULL); keys(":e a\n:new\nix\x1b"); quits(); }
static void relisted(void)
{
	start(NULL);
	keys(":e a\n:e b\n");
	CHECK(!core_buf_delete(&e, core_buf_path(&e, "a")->nr, 0) && nbufs() == 1);
	core_session_open(&e);
	CHECK(nbufs() == 2 && !e.tabs->next && !e.wins->next && !strcmp(e.buf->path, "a"));
	quits();
}

/* the start screen on its last item when the item above all goes */
static void screen(void)
{
	start(NULL);
	tools_dash(&e, 0);
	keys("jjjjjjj");
	core_buf_add(&e, "b");
	CHECK(core_session_waits());
	core_session_end(&e, 0);
	CHECK(!core_session_waits());
	keys("\n");
	CHECK(e.quit);
	_exit(0);
}

/* the current window made narrower than 'winwidth', in the first of two frames */
static void narrow(void)
{
	start(NULL);
	keys(":e a\n");
	core_tabnew(&e, "hidden");
	keys("gt:vs b\n");
	core_resize(&e, 1, 10, 1);
	dies();
}
static void narrow_back(void) { start(NULL); CHECK(e.tab == e.tabs && e.win->w == 10 && e.wins->next); dies(); }

static void guest_dies(void) { start("b"); dies(); }
static void guest_quits(void) { start("b"); core_session_end(&e, 0); CHECK(slot(1)); core_session_end(&e, 1); CHECK(!slot(1)); core_free(&e); }
static void guests_only(void)
{
	start(NULL);
	CHECK(!core_session_waits() && !strcmp(e.buf->path, "b") && !e.wins->next && nbufs() == 1);
	_exit(0);
}

/* windows on what is no file (the results of a query, the file manager) are
   left out, a row left with one gives its place away */
static void tools_windows(void)
{
	start(NULL);
	keys(":e a\n:vs b\n:new\n");
	e.buf->nofile = 1;
	keys(":vs\n:e b\n");
	core_win_goto(&e, 'h', 1);
	CHECK(e.buf->nofile && !core_split(&e, 0, 0));   /* a column with none to keep */
	dies();
}
static void tools_gone(void)
{
	start(NULL);
	Win *w = e.wins;
	CHECK(nbufs() == 2 && !strcmp(w->buf->path, "a") && w->x == 0 && w->next->x == w->w + 1);
	CHECK(!strcmp(w->next->buf->path, "b") && w->next->next && !strcmp(w->next->next->buf->path, "b") && !w->next->next->next);
	CHECK(w->next->h + w->next->next->h + 2 == w->h + 1);
	dies();
}
static void nothing_left(void)
{
	start(NULL);
	core_session_end(&e, 0);
	CHECK(slot(2) || slot(1));
	core_only(&e);
	core_buf_delete(&e, core_buf_path(&e, "a")->nr, 0);
	core_buf_delete(&e, core_buf_path(&e, "b")->nr, 0);
	core_session_end(&e, 0);
	CHECK(!slot(1) && !slot(2));
	quits();
}

/* what a crash leaves that is no work of the person's (Davy, 2027-01-01:
   "Crash recovery opens many useless windows"): a name neither typed in nor
   written, a text undone or emptied, the file manager in that text's buffer, a file that
   is gone by then (its window must not show its neighbour's), and two frames
   of only such windows, the first and the last, which is in front.  A text undone and
   redone is one again, and a file emptied but not saved and the unsaved text of
   a file that is gone do come back */
static void useless(void)
{
	start(NULL);
	keys(":e brandnew\n");
	core_tabnew(&e, "a");
	keys(":vs emptied\nggdG:vs lost\nix\x1b:vs soon\n:new\nix\x1buu:new\nix\x1b" "dd:new\niredone\x1bu");
	keys_input(&e, 18, 0);
	core_tabnew(&e, "");
	keys("iundone\x1bu");
	CHECK(e.buf->journal && !tools_oil(&e, ".") && !e.buf->journal);
	keys("dd");
	CHECK(core_modified(e.buf) && !e.buf->journal);
	core_tabnew(&e, "soon");
	dies();
}
static void useful(void)
{
	char s[8] = "";
	start(NULL);
	int nw = 0;
	for (Win *w = e.wins; w; w = w->next) nw++;
	CHECK(!e.tabs->next && nbufs() == 4 && nw == 4);
	Buf *emptied = core_buf_path(&e, "emptied"), *lost = core_buf_path(&e, "lost");
	CHECK(text_len(emptied->text) == 1 && core_modified(emptied) && core_buf_shown(&e, emptied->nr));
	CHECK(text_len(lost->text) == 6 && core_modified(lost) && core_buf_shown(&e, lost->nr));
	for (Win *w = e.wins; w; w = w->next) if (!w->buf->path) text_read(w->buf->text, 0, s, 7);
	CHECK(!strcmp(s, "redone\n") && core_buf_shown(&e, core_buf_path(&e, "a")->nr) && strstr(e.msg, "3 recovered"));
	dies();
}
static void quit_only_nameless(void) { start(NULL); keys("ix\x1b"); quits(); }
/* the unsaved text of a file opened by a link is in the window that named the
   link, not in a second buffer under the file's own name, which the journal has */
static void linked(void) { start(NULL); keys(":e a\n:vs link\nix\x1b"); dies(); }
static void linked_back(void)
{
	start(NULL);
	CHECK(nbufs() == 2 && !strcmp(strrchr(e.buf->full, '/'), "/link") && text_len(e.buf->text) == 6 && core_modified(e.buf));
	dies();
}
/* nothing at all is left: the start screen, in its own window */
static void only_useless(void) { start(NULL); keys(":e brandnew\n"); core_tabnew(&e, "soon"); keys("gt:q\n"); dies(); }

/* a file already open under a short name keeps its folder; gone files */
static void elsewhere(void)
{
	char cwd[256];
	CHECK(!chdir("sub") && !unlink("../b"));
	start(NULL);
	CHECK(core_session_waits());
	keys(":e here\n");
	core_session_open(&e);
	CHECK(getcwd(cwd, sizeof cwd) && strstr(cwd, "/sub") && nbufs() == 2 && core_buf_path(&e, "here"));
	CHECK(strchr(core_buf_path(&e, "../a")->path, '/') && !core_buf_path(&e, "../b"));
	quits();
}

/* splits deeper than are read back are not written, or what follows would be
   read as theirs */
static void deep(void)
{
	start(NULL);
	keys(":e a\n");
	layout_resize(&e, 3000, 3000);
	for (int i = 0; i < 600; i++) CHECK(!core_split(&e, i % 2, (i % 2 ? e.win->w : e.win->h) - 4));
	keys(":vs b\n");
	CHECK(!core_tabnew(&e, "hidden"));
	dies();
}
static void deep_back(void)
{
	start(NULL);
	CHECK(e.tabs->next && !e.tabs->next->next && e.tab == e.tabs->next && !e.wins->next && !strcmp(e.buf->path, "hidden"));
	dies();
}

/* no room on the disk: the old layout stays; then the next change is written */
static void full(void)
{
	struct rlimit r, none = { 0, 0 };
	start(NULL);
	keys(":e a\n");
	core_session_end(&e, 0);
	signal(SIGXFSZ, SIG_IGN);
	CHECK(!getrlimit(RLIMIT_FSIZE, &r));
	none.rlim_max = r.rlim_max;
	keys(":vs b\n");
	CHECK(!setrlimit(RLIMIT_FSIZE, &none));
	core_session_end(&e, 0);
	CHECK(!setrlimit(RLIMIT_FSIZE, &r));
	save_shape();
	dies();
}
static void full_back(void) { start(NULL); check_shape(); dies(); }

/* a layout as given, by an editor that dies */
static const char *raw;
static size_t rawn;
static unsigned rawst;
static void leaves(void)
{
	Journal *j;
	Text *t = text_new(raw, rawn), *x;
	unsigned st;
	FileId id = { 0 };
	CHECK(!journal_nameless(JOURNAL_SESSION, 0, &j, &x, &st, &id) && !journal_base(j, t, rawst, &id));
	_exit(0);
}
static void sixteen(void) { start(NULL); keys(":e a\n"); quits(); }
static void any(void) { start(NULL); core_session_open(&e); core_draw(&e, NULL, &g); quits(); }

int main(void)
{
	CHECK(mkdtemp(dir) && !chdir(dir) && !setenv("XDG_STATE_HOME", "state", 1));
	char st[64];
	snprintf(st, sizeof st, "%s/state", dir);
	CHECK(!setenv("XDG_STATE_HOME", st, 1) && !setenv("XDG_CONFIG_HOME", dir, 1));
	sh("seq 100 | sed 's/$/ line/' > long; echo aaaa > a; echo bbbb > b; echo hhhh > hidden; echo nnnn > never; mkdir sub; echo x > sub/here");

	child(crash_all);
	child(back);
	puts("  after a crash every window, split, frame, cursor and unsaved text is back");

	for (seed = 1; seed <= 200; seed++) {
		sh("rm -r state");
		child(any_crash);
		child(any_back);
	}
	puts("  and so are 200 random arrangements");

	sh("rm -r state");
	child(narrow);
	child(narrow_back);

	sh("rm -r state");
	child(quit_nameless);
	child(relisted);
	child(screen);

	sh("rm -r state");
	child(quit_two);
	child(only_looks);   /* a start that opens nothing takes nothing */
	child(on_s);
	puts("  after a quit it waits for s, and goes once the new one is written");

	sh("rm -r state");
	child(quit_two);
	child(guest_dies);   /* slot 2, marked, beside the unmarked one */
	child(guests_only);
	CHECK(slot(1) && slot(2));
	child(only_looks);   /* the mark went before the file was opened: both wait */
	child(both);
	sh("rm -r state");
	child(guest_quits);
	puts("  a dead editor's opens by itself once, the one beside it waits; a file's editor leaves none");

	sh("rm -r state");
	child(tools_windows);
	child(tools_gone);
	child(nothing_left);
	child(none);
	child(quit_two);
	child(elsewhere);
	sh("echo bbbb > b");
	puts("  windows on no file are left out; a file that is gone; the folder stays while a file is open from it");

	sh("rm -r state; echo ssss > soon; echo eeee > emptied; echo llll > lost");
	child(useless);
	sh("rm soon lost");
	child(useful);
	sh("rm -r state; echo ssss > soon");
	child(only_useless);
	sh("rm soon");
	child(none);
	child(quit_only_nameless);
	CHECK(!slot(1));
	child(none);
	puts("  empty windows, tools' lists and copies of a neighbour stay away");

	sh("rm -r state; ln -s never link");
	child(linked);
	child(linked_back);
	puts("  a linked file's unsaved text is in the link's window");

	sh("rm -r state");
	child(deep);
	child(deep_back);
	puts("  600 splits, each inside the last");

	sh("rm -r state");
	child(full);
	child(full_back);
	puts("  a disk without room, then with it");

	/* one cut off before its first word goes; a newer Homeros's is left alone */
	sh("rm -r state");
	rawst = 2, raw = "";
	child(leaves);
	CHECK(slot(1));
	child(none);
	CHECK(!slot(1));

	/* of seventeen, sixteen are opened */
	sh("rm -r state");
	rawst = 3, raw = "\0\0\0\0\0\0\0", rawn = 8;
	for (int i = 0; i < 17; i++) child(leaves);
	child(sixteen);
	sh("test $(ls state/homeros/session | wc -l) = 2");   /* the one more, and the new one */

	/* a sum finds what a disk does to a layout; still, none may crash a start */
	sh("rm -r state");
	child(crash_all);
	Journal *j;
	Text *t;
	unsigned state;
	FileId id;
	static char good[4096], bad[sizeof good];
	CHECK(journal_nameless(JOURNAL_SESSION, 1, &j, &t, &state, &id) == 1 && state == 3);
	size_t n = text_read(t, 0, good, sizeof good);
	text_free(t);
	journal_close(j);
	raw = good, rawn = n, rawst = 5;
	child(leaves);
	child(none);
	CHECK(slot(1));
	sh("rm -r state");
	raw = bad, rawst = 3;
	srand(1);
	for (int i = 0; i < 300; i++) {
		memcpy(bad, good, n);
		rawn = i % 3 ? n : (size_t)rand() % n;
		for (int k = rand() % 4; k; k--) {
			size_t at = (size_t)rand() % (n / 8) * 8;
			if (rand() % 2) bad[at] = (char)rand();
			else memset(bad + at, rand() % 3 ? rand() : 255, 8);
		}
		child(leaves);
		child(any);
		sh("rm -rf state/homeros/session");
	}
	puts("  300 broken layouts: none crashes a start");
	CHECK(!chdir("/"));
	char cmd[64];
	snprintf(cmd, sizeof cmd, "rm -rf %s", dir);
	sh(cmd);
	puts("test_core_session: ok");
	return 0;
}
