/* src/main.c with a scripted window backend: an OS window per tab page,
   each drawn on its own dirty flag and frame callback (Frames.tla "ok":
   Own, NoWaste, NoIdle, Fresh), and the tab page a key acts on (Focus.tla
   "asked": InFrame after two quick switches, a refused raise, a click).
   The script is the system: keys typed into the focused window, focus
   events, the sync's done after a raise, frame callbacks, the close
   button, a file another launch hands over (remote.h: it opens in a new
   frame, raised, even after a :q! in the same batch, and is parsed with
   no key; none opens once the window system is lost); checks run between
   events, when main.c has run every key before. */
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "check.h"
/* remote.h's stubs give way to the script's; the window stops before the
   backend closes, which reads messages (Remote.tla "late") */
#define REMOTE_H
static const char *t_handed;
static int t_closed, t_stopped;
static int remote_open(const char *file) { (void)file; return 0; }
static char *remote_next(void) { char *s = t_handed ? strdup(t_handed) : NULL; t_handed = NULL; return s; }
static void remote_stop(void) { CHECK(!t_closed); t_stopped = 1; }
/* the script's keys all wait in the pipe from the start, so the deferred
   reparse would always stop before its first region: it is told none wait */
#include "loop.h"
static int t_waiting(void) { return 0; }
#define loop_waiting t_waiting
#define main homeros_main
#include "../src/main.c"
#undef main
#undef loop_waiting

enum { NW = 8, NR = 64 };   /* windows; raises logged */
static int t_pipe[2], t_osw;   /* a byte per event; the window the system focuses */
static int t_rows[NW], t_open[NW], t_ready[NW] = { 1, 1, 1, 1, 1, 1, 1, 1 }, t_drawn[NW], t_raise[NR], t_nraise;
/* k: keys s; f: focus a; r: done; c: close a; h, v: hide, show a; s: a's
   new size; o: file s handed over, read with key a (0: none); l: file s
   handed over as the window system is lost; m: a click on the screen's
   second row from window a; t: check */
typedef struct { char op; int a; const char *s; } Ev;
static char t_b[64], t_c[64], t_l[64];   /* the files handed over */
static const Ev *t_ev;
static int t_nev, t_pos, t_sub;   /* t_sub: the next byte of a k event */

static int t_open_(void) { return 0; }
static void t_close(void) { t_closed = 1; }
static int t_win_open(int id) { CHECK(id < NW && !t_open[id]); t_open[id] = 1; return 0; }
static void t_win_close(int id) { CHECK(t_open[id] == 1); t_open[id] = 2; }
static void t_raise_(int id) { CHECK(t_nraise < NR); t_raise[t_nraise++] = id; }
static int t_fds(int fds[2]) { fds[0] = t_pipe[0]; return 1; }
static void t_size(int id, int *rows, int *cols) { *rows = t_rows[id] ? t_rows[id] : 12; *cols = 40; }
static int t_ready_(int id) { return t_ready[id]; }
static void t_present(int id, const Grid *cur, Grid *shown) { (void)cur; (void)shown; CHECK(t_open[id] == 1 && t_ready[id]); t_drawn[id]++; }
static void t_suspend(void) {}
static int t_clip_set(const char *s, size_t n) { (void)s; (void)n; return -1; }
static long t_clip_get(char *buf, size_t max) { (void)buf; (void)max; return -1; }
static void t_cell(int id, int *w, int *h) { (void)id; *w = *h = 0; }
static char t_titles[NW][1024], t_dir[] = "/tmp/homeros-frames-XXXXXX";
/* a title is sent only when it changes */
static void t_title(int id, const char *s) { CHECK(id < NW && strlen(s) < 1024 && strcmp(t_titles[id], s)); strcpy(t_titles[id], s); }
/* window id shows a.txt, with the mark, and its tab page's letter */
__attribute__((unused)) static int t_named(int id, const char *mark, char key)
{
	char s[1024];
	snprintf(s, sizeof s, "a.txt%s (%s) - homeros [%c]", mark, t_dir, key);
	return !strcmp(t_titles[id], s);
}

static void t_check(int n);

/* One event, or the next key of a k event; a check is run first. */
static int t_input(int *out, int *win, int n)
{
	(void)n;
	char c;
	if (t_pos == t_nev) fprintf(stderr, "still running after the script: %s\n", e.msg);
	CHECK(t_pos < t_nev && read(t_pipe[0], &c, 1) == 1);
	while (t_ev[t_pos].op == 't') t_check(t_ev[t_pos++].a);
	const Ev *v = &t_ev[t_pos];
	*win = t_osw;
	switch (v->op) {
	case 'k': *out = (unsigned char)v->s[t_sub++]; if (!v->s[t_sub]) t_sub = 0, t_pos++; return 1;
	case 'f': t_pos++; *out = KEY_FOCUS; *win = t_osw = v->a; return 1;
	case 'r': t_pos++; *out = KEY_RAISED; *win = -1; return 1;
	case 'c': t_pos++; *out = KEY_CLOSE; *win = v->a; return 1;
	case 'P': t_pos++; *out = key_mouse(KEY_MOUSE_LEFT, e.wins->y + e.wins->h, e.wins->x + e.wins->name); printf("press: namew=%d\n", e.wins->namew); return 1;
	case 'D': t_pos++; *out = key_mouse(KEY_MOUSE_DRAG, 4, 30); return 1;
	case 'R': t_pos++; printf("before release: carry=%d onto=%d\n", e.carry != NULL, e.onto != NULL); *out = key_mouse(KEY_MOUSE_RELEASE, 4, 30); return 1;
	case 'm': t_pos++; *out = key_mouse(KEY_MOUSE_LEFT, 1, 10); *win = v->a; return 1;
	case 's': t_pos++; t_rows[v->a] = 20; *out = KEY_RESIZE; *win = v->a; return 1;
	case 'h': case 'v': t_pos++; t_ready[v->a] = v->op == 'v'; return 0;
	case 'o': t_pos++; t_handed = v->s; *out = v->a; return v->a != 0;
	case 'l': t_pos++; t_handed = v->s; return -1;
	}
	CHECK(0);
	return 0;
}

static const Backend t_backend = { t_open_, t_close, t_win_open, t_win_close, t_raise_, t_fds, t_input, t_size,
	t_ready_, t_present, t_suspend, t_clip_set, t_clip_get, t_cell, t_title };


/* the checks, by number */
static Win *t_first;
static void t_check(int n)
{
	if (n == 1) t_first = e.wins;
	if (n == 2) printf("%s: the window held is %s\n", getenv("RV_ONE") ? "one frame" : "two frames", e.wins == t_first ? "where it was" : "moved"), fflush(stdout), _exit(0);
}

int main(void)
{
	char *dir = t_dir, path[64];
	CHECK(mkdtemp(dir) && !setenv("XDG_STATE_HOME", dir, 1) && !setenv("XDG_DATA_HOME", dir, 1) && !setenv("XDG_CONFIG_HOME", dir, 1));
	snprintf(path, sizeof path, "%s/a.txt", dir);
	FILE *f = fopen(path, "w");
	CHECK(f && fputs("one\ntwo\n", f) >= 0 && !fclose(f));
	unsetenv("WAYLAND_DISPLAY");
	static const Ev two[] = { { 'k', 0, " 52" }, { 'f', 1, 0 }, { 'r', 0, 0 }, { 'k', 0, ":vsplit\r" }, { 't', 1, 0 }, { 'P', 0, 0 }, { 'D', 0, 0 }, { 'R', 0, 0 }, { 't', 2, 0 }, { 'k', 0, ":qa!\r" } };
	static const Ev one[] = { { 'k', 0, ":vsplit\r" }, { 't', 1, 0 }, { 'P', 0, 0 }, { 'D', 0, 0 }, { 'R', 0, 0 }, { 't', 2, 0 }, { 'k', 0, ":qa!\r" } };
	const Ev *ev = getenv("RV_ONE") ? one : two;
	t_nev = getenv("RV_ONE") ? sizeof one / sizeof *one : sizeof two / sizeof *two;
	snprintf(t_b, sizeof t_b, "%s/b.txt", dir);
	snprintf(t_c, sizeof t_c, "%s/c.c", dir);
	snprintf(t_l, sizeof t_l, "%s/l.txt", dir);
	CHECK((f = fopen(t_c, "w")) && fputs("int x;\n", f) >= 0 && !fclose(f));
	t_ev = ev;
	CHECK(!pipe(t_pipe));
	/* a byte per key or event; the checks run here, so they take none */
	int bytes = 0;
	for (int i = 0; i < t_nev; i++) bytes += ev[i].op == 'k' ? (int)strlen(ev[i].s) : ev[i].op != 't';
	if (!fork()) { for (int i = 0; i < bytes; i++) { usleep(100000); if (write(t_pipe[1], "x", 1) != 1) _exit(1); } _exit(0); }
	b = &t_backend;
	char *argv[] = { "homeros", path, NULL };
	/* the checks run when the event after them is read: main.c has run
	   every key before by then (it reads between commands, one key a call) */
	homeros_main(2, argv);
	return 0;
}
