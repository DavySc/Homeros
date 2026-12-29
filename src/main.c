/* The editor's main loop, Render.tla "ok": draw only between commands, at
   most BATCH commands per frame, and only when the backend says a frame may
   be drawn (the compositor's frame callback, Present.tla).  The window
   backends show each tab page in its own OS window (Emacs's frames), each
   with its own grids, dirty flag and frame callback (Frames.tla "ok"); the
   terminal shows the current one.  Which tab page a key acts on: Focus.tla
   "asked". */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#if defined _WIN32
#include <windows.h>
#endif
#include "backend.h"
#include "bridge.h"
#include "core.h"
#include "git.h"
#include "kitten.h"
#include "loop.h"
#include "lsp.h"
#include "remote.h"
#include "session.h"
#include "shada.h"
#include "sql.h"
#include "syntax.h"
#include "tools.h"

enum { BATCH = 64, QMAX = 4096, FMAX = 32, AMAX = 64 };

static const Backend *b = &backend_tty;
static Editor e;
static int q[QMAX], qw[QMAX], qh, qn;   /* keys read but not yet run, and their windows */
static int running;            /* inside a command */
static int lost;               /* the editor cannot go on (its input gone for good, poll or memory failed): it exits with the journals kept */
/* an OS window per tab page (the terminal: one, id 0, showing the current) */
static struct { int id, dirty, resized; char key; Grid g, shown; } fr[FMAX];
static int nfr;

/* fr[i]'s title names its tab page's SPC 5 letter, sent only when that
   changes (a new window, SPC 5 n); one with none keeps the backend's
   "homeros" */
static void title(int i, const Tab *t)
{
	char s[16];
	if (fr[i].key == t->key) return;
	fr[i].key = t->key;
	snprintf(s, sizeof s, "homeros [%c]", t->key);
	b->title(fr[i].id, s);
}
/* Focus.tla: the windows raised whose sync's done (KEY_RAISED) has not
   come, oldest first, and the last one raised */
static int asked[AMAX], na, wanted = -1;

static Tab *tab_of(int id)
{
	if (e.tabline) return e.tab;
	for (Tab *t = e.tabs; t; t = t->next) if (t->id == id) return t;
	return NULL;
}

/* Every buffer's journal due is made durable, all pending ones if now, or
   E297 says it is not; the ms until the next is due, -1 if nothing is
   pending. */
static int journals(int now)
{
	int r = -1;
	for (Buf *f = e.bufs; f; f = f->next) {
		int d = f->journal ? journal_due(f->journal) : -1;
		if (!d || (now && d > 0)) {
			if (journal_sync(f->journal)) core_msg(&e, "E297: Write error in journal"), core_changed = 1;
		}
		else if (d > 0 && (r < 0 || d < r)) r = d;
	}
	return r;
}

/* fr[i] takes its window's size; 0 ok, else out of memory,
   now or before (lost) */
static int size(int i)
{
	int rows, cols;
	b->size(fr[i].id, &rows, &cols);
	fr[i].resized = 0;
	fr[i].dirty = 1;
	return lost |= grid_resize(&fr[i].g, rows, cols) != 0;
}

/* Opens a window for each new tab page and closes the window of each gone
   one; a tab page whose window cannot open closes again (E: in msg).  0 ok,
   -1 out of memory. */
static int windows(void)
{
	for (int i = 0; i < nfr;)
		if (tab_of(fr[i].id)) i++;
		else {
			b->win_close(fr[i].id);
			grid_free(&fr[i].g);
			grid_free(&fr[i].shown);
			fr[i] = fr[--nfr];
			memset(&fr[nfr], 0, sizeof fr[nfr]);   /* its grids are fr[i]'s now */
		}
	for (Tab *t = e.tabline ? NULL : e.tabs, *n; t; t = n) {
		n = t->next;
		int i = 0;
		while (i < nfr && fr[i].id != t->id) i++;
		if (i < nfr) continue;
		if (nfr == FMAX || b->win_open(t->id)) {
			core_tabclose(&e, t);
			snprintf(e.msg, sizeof e.msg, "E: no window for another tab page");
			continue;
		}
		fr[nfr].id = t->id;
		title(nfr, t);
		if (size(nfr++)) return -1;
	}
	return 0;
}

static void on_input(void *ctx, int fd)
{
	(void)ctx; (void)fd;
	int k[256], from[256];
	/* Between commands the loop drains the queue, so a full queue leaves the
	   input waiting in the terminal and nothing is lost.  Inside a command
	   (loop_breakcheck) it reads on, so a Ctrl-C behind a long paste still
	   stops the command; keys that do not fit then are dropped. */
	int room = QMAX - qn;
	if (!room && !running) return;
	int n = b->input(k, from, room && room < 256 ? room : 256);
	if (n < 0) { lost = 1; loop_int = 1; return; }
	for (int i = 0; i < n; i++) {
		if (k[i] == KEY_RESIZE) {
			for (int j = 0; j < nfr; j++) fr[j].resized |= fr[j].id == from[i] || e.tabline;
			continue;
		}
		/* Neovim's got_int; the keys typed before it go (Vim's
		   fill_input_buf() drops what was typed before a CTRL-C) */
		if (k[i] == KEY_CTRL_C) { loop_int = 1; qn = 0; }
		if (qn < QMAX) q[(qh + qn) % QMAX] = k[i], qw[(qh + qn++) % QMAX] = from[i];
	}
}

/* Another tab page than was became current (SPC 5 o, gt, a file from
   another launch): ask the system to follow, and keep the answers apart. */
static void follow(int was)
{
	if (e.tab->id != was && !e.tabline && !windows() && na < AMAX) {
		asked[na++] = wanted = e.tab->id;
		b->raise(wanted);
	}
}

/* a key to run now; one the git window holds stays first in the queue, but
   a picker or the terminal over it takes every key */
static int ready(void) { return qn && (tools_open() || !git_hold(&e, q[qh])); }

/* One key from window w.  A focus change acts as Focus.tla's rule says;
   KEY_CLOSE closes its window's tab page, the last one as :qa (keys); a
   mouse key's cell is in its window's layout, so one from a tab page not
   current (before its focus change arrives) is dropped; any other key acts
   on the current tab page, wherever it was typed. */
static void key(int k, int w)
{
	int was = e.tab->id, i = 0;
	Tab *t = tab_of(w);
	if (k == KEY_RAISED) {
		if (na) memmove(asked, asked + 1, (size_t)--na * sizeof *asked);
		return;
	}
	if (k == KEY_FOCUS) {
		while (i < na && asked[i] != w) i++;
		if (!t || (w != wanted && i < na)) return;   /* answers an earlier raise */
		if (i == na) keys_input(&e, k, 0);              /* the user's: half-done work ends */
		core_tab_enter(&e, t);
		return;
	}
	if (k >= KEY_MOUSE && t != e.tab) return;
	if (k == KEY_CLOSE && t && e.tabs->next && !e.tabline) core_tabclose(&e, t);
	else keys_input(&e, k, qn > 0);
	while (i < nfr && fr[i].id != e.tab->id) i++;
	if (i < nfr) title(i, e.tab);   /* SPC 5 n */
	follow(was);
}

int main(int argc, char **argv)
{
	struct timespec t0;
	timespec_get(&t0, TIME_UTC);   /* for the dashboard's "loaded in" */
	int host = sql_host(argc, argv);   /* the editor's own child */
	if (host >= 0) return host;
	int fds[2], tty = argc > 1 && !strcmp(argv[1], "-t");
	if (argc > 2 + tty) { fprintf(stderr, "usage: homeros [-t] [FILE]\n"); return 2; }
#if defined _WIN32
	if (!tty) b = &backend_win;
#elif defined HOMEROS_WL
	if (!tty && getenv("WAYLAND_DISPLAY")) b = &backend_wl;
#endif
	/* no file: an empty buffer without a name, under the dashboard */
	const char *file = argc > 1 + tty ? argv[1 + tty] : NULL;
	if (!tty && remote_open(file)) return 0;   /* the editor already open took it */
#if defined _WIN32
	/* homeros.exe is a console program, so a shell waits for -t, and its
	   manifest's consoleAllocationPolicy "detached" (Windows 11 24H2) gives
	   it no console from Explorer.  A window started from a shell runs again
	   without the console and gives the shell back at once, as the window
	   program it was before -t (loop.h's child gets a hidden console of its
	   own, and its job does not end it when this one exits; no function
	   is called back, as no loop runs here); an older Windows' console
	   from Explorer, ours alone, closes. */
	DWORD pid;
	if (!tty && GetConsoleProcessList(&pid, 1) > 1 && proc_spawn(argv, NULL, NULL, NULL) >= 0) return 0;
	if (!tty) FreeConsole();
#endif
	if (shada_read()) { fprintf(stderr, "homeros: out of memory\n"); return 1; }
	if (core_open(&e, file)) { fprintf(stderr, "homeros: %s\n", e.msg); return 1; }
	if (b->open() || b->win_open(0)) { fprintf(stderr, "homeros: no terminal or window\n"); return 1; }   /* no core_free: it removes the journal core_open recovered */
	e.clip_set = b->clip_set;
	e.clip_get = b->clip_get;
	e.tabline = b == &backend_tty;
	for (int i = 0, n = b->fds(fds); i < n; i++) loop_watch(fds[i], on_input, NULL);
	fr[nfr++].id = 0;
	title(0, e.tab);
	if (size(0)) goto out;
	/* also with a file: the first draw measures "loaded in" for a later
	   :Dashboard (thread 0's, agreed) */
	tools_dash(&e, (long long)t0.tv_sec * 1000000000 + t0.tv_nsec);
	if (!tty) core_session_start(&e, !file);
	core_left(&e, 0);
	int dirty = 1, syn = 0;   /* dirty: a command ran; syn: a reparse may be pending */
	while (!e.quit) {
		for (int i = 0; i < nfr; i++) if (fr[i].resized && size(i)) goto out;
		for (int i = 0; i < BATCH && ready() && !e.quit && !lost; i++) {
			int k = q[qh], w = qw[qh];
			qh = (qh + 1) % QMAX;
			qn--;
			/* a paste is one command, its KEY_PASTE_END: its text shows
			   nothing yet, so it neither counts nor draws */
			if (k >= KEY_PASTE && k < KEY_PASTE_END) { keys_input(&e, k, 0); i--; continue; }
			dirty = 1;
			kitten_key();   /* any key sends the save kitten away (vim.on_key) */
			if (k == KEY_CTRL_Z && e.mode == MODE_NORMAL && !tools_term()) {
				b->suspend();
				grid_free(&fr[0].shown);   /* the terminal was used meanwhile: redraw all */
			} else {
				running = 1;
				key(k, w);
				running = 0;
				lsp_flush(e.buf->lsp);   /* one didChange per command (Helix) */
				tools_moved(&e);
				git_moved(&e);
				shada_track(&e);
				core_session_track(&e);
				bridge_update(&e);
				lsp_goals(&e);
			}
			loop_int = 0;
		}
		/* a file another launch handed over (remote.h): it was told the file
		   was taken, so it opens even after a :qa in this batch */
		for (char *p; !lost && (p = remote_next()); free(p), dirty = 1) {
			int was = e.tab->id;
			e.quit = 0;
			keys_input(&e, KEY_FOCUS, 0);   /* half-done work ends, as on the user's focus change */
			core_tabnew(&e, p);
			follow(was);
		}
		if (e.quit || lost || windows()) break;
		syn |= dirty;
		int wait = 0;   /* the current tab page's frame waits for its callback */
		for (int i = 0; i < nfr; i++) {
			/* an edit may show in every tab page (one buffer in two frames) */
			Tab *t = tab_of(fr[i].id);
			if (!(fr[i].dirty |= dirty) || !b->ready(fr[i].id)) { wait |= fr[i].dirty && t == e.tab; continue; }
			/* the cluster store was emptied: every grid's numbers mean
			   nothing now, so all draw again (Neovim's update_screen,
			   UPD_CLEAR) */
			if (grid_frame()) for (int j = 0; j < nfr; j++) grid_free(&fr[j].shown), fr[j].dirty = 1;
			Grid *g = &fr[i].g;
			core_draw(&e, t, g);
			if (t == e.tab) tools_draw(&e, g), keys_draw(&e, g), kitten_draw(&e, g);
			b->present(fr[i].id, g, &fr[i].shown);
			fr[i].dirty = 0;
		}
		dirty = 0;
		/* deferred work only once the frame is out and no key waits */
		if (syn && !wait && !qn) {
			int r = core_parse(&e, e.buf, loop_waiting);
			/* then what other windows show: a session brings back many files at once */
			for (Buf *x = e.bufs; x && !r; x = x->next)
				if (x->syn && x != e.buf && core_buf_nwindows(&e, x)) r = core_parse(&e, x, loop_waiting);
			syn = r == 2;
			dirty = r == 1;
		}
		int draw = 0;
		for (int i = 0; i < nfr; i++) draw |= (fr[i].dirty || dirty) && b->ready(fr[i].id);
		/* the journal is made durable at most a second after a change; only
		   then is there a timeout, so an idle editor is never woken */
		int due = journals(0);
		if (loop_once(ready() || (syn && !wait) || draw || core_changed ? 0 : due)) { lost = 1; break; }
		if (core_changed) { core_changed = 0; dirty = 1; }
	}
out:
	remote_stop();   /* before b->close reads messages */
	git_free();
	bridge_free();
	b->close();
	for (int i = 0; i < nfr; i++) grid_free(&fr[i].g), grid_free(&fr[i].shown);
	core_session_end(&e, !lost);
	/* core_free would remove the journals as after a clean exit */
	if (lost) { journals(1); return 1; }
	shada_write(&e);   /* Neovim writes its ShaDa file at exit (getout()) */
	core_free(&e);
	return 0;
}
