/* Terminal backend: raw mode, the alternate screen, changed cells only,
   inside a synchronized update (CSI ? 2026) so a frame is never shown half
   drawn.  A resize arrives through a self-pipe, so poll never misses it.
   On Windows the console speaks the same sequences both ways (virtual
   terminal input and output, as libuv's raw VT mode gives Neovim there),
   so only reading, writing, the modes and the size differ. */
#include <stdio.h>
#include <string.h>
#include "backend.h"
#include "keys.h"
#include "match.h"
#include "str.h"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "uni.h"
#else
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>
#endif

enum { TTIMEOUTLEN = 50 };          /* ms, Neovim's 'ttimeoutlen' default */

static int raw_on;
static unsigned char ob[1 << 16];   /* output, flushed when full: no allocation per frame */
static size_t on;
static int raw(void);
static void cooked(void);

#ifdef _WIN32
static HANDLE hin, hout;
static DWORD inmode, outmode;
static UINT outcp;
static int rows0, cols0;           /* the size last seen, to tell a resize */

static long put(const unsigned char *s, size_t n)
{
	DWORD w;
	return WriteFile(hout, s, (DWORD)n, &w, NULL) ? (long)w : -1;
}

/* libuv's UV_TTY_MODE_RAW_VT, which Neovim's input uses: keys as VT
   sequences in UTF-16, Ctrl-C as a key, resizes as records; the output
   takes the sequences, and its code page UTF-8 for the cells' text */
static int mode(int raw)
{
	return raw ? SetConsoleMode(hin, ENABLE_VIRTUAL_TERMINAL_INPUT | ENABLE_WINDOW_INPUT)
	             && SetConsoleMode(hout, ENABLE_PROCESSED_OUTPUT | ENABLE_VIRTUAL_TERMINAL_PROCESSING | DISABLE_NEWLINE_AUTO_RETURN)
	             && SetConsoleOutputCP(CP_UTF8) ? 0 : -1
	           : (SetConsoleMode(hin, inmode), SetConsoleMode(hout, outmode), SetConsoleOutputCP(outcp), 0);
}

static int tty_fds(int fds[2]) { fds[0] = (int)(INT_PTR)hin; return 1; }

static void tty_size(int id, int *rows, int *cols)
{
	(void)id;
	CONSOLE_SCREEN_BUFFER_INFO i;
	if (!GetConsoleScreenBufferInfo(hout, &i)) { *rows = 24; *cols = 80; return; }
	*rows = i.srWindow.Bottom - i.srWindow.Top + 1;
	*cols = i.srWindow.Right - i.srWindow.Left + 1;
}

/* The console's resize record only wakes the wait (read() drops it): a
   changed size is what tells, so a record read in a call with no slot to
   spare is never a resize lost */
static int resized(void)
{
	int r, c;
	tty_size(0, &r, &c);
	if (r == rows0 && c == cols0) return 0;
	rows0 = r;
	cols0 = c;
	return 1;
}

static int tty_open(void)
{
	hin = GetStdHandle(STD_INPUT_HANDLE);
	hout = GetStdHandle(STD_OUTPUT_HANDLE);
	if (!GetConsoleMode(hin, &inmode) || !GetConsoleMode(hout, &outmode)) return -1;
	outcp = GetConsoleOutputCP();
	resized();
	return raw();
}

/* The key-down records' characters as UTF-8, at most room bytes: 4 a
   record, a surrogate pair's 4 on its second half, whose first is kept
   for the next record; a half alone gives nothing or U+FFFD, as broken
   UTF-8 does. */
static long rd(unsigned char *b, int room)
{
	static unsigned hi;
	INPUT_RECORD r[64];
	DWORD n = (DWORD)room / 4, a;
	long len = 0;
	if (n > 64) n = 64;
	if (!n || !GetNumberOfConsoleInputEvents(hin, &a) || !a || !ReadConsoleInputW(hin, r, a < n ? a : n, &n)) return 0;
	for (DWORD i = 0; i < n; i++) {
		const KEY_EVENT_RECORD *e = &r[i].Event.KeyEvent;
		/* key-up records only for Alt's, which carry a character typed
		   as Alt and its number (libuv's uv_process_tty_read_raw_req) */
		if (r[i].EventType != KEY_EVENT || (!e->bKeyDown && e->wVirtualKeyCode != VK_MENU)) continue;
		unsigned c = e->uChar.UnicodeChar;
		if (!c) continue;   /* no character (Shift, Alt's key-down): a pair's halves stay joined across it */
		if (c >= 0xD800 && c < 0xDC00) { hi = c; continue; }
		if (c >= 0xDC00 && c < 0xE000) c = hi ? 0x10000 + (hi - 0xD800) * 0x400 + (c - 0xDC00) : 0xFFFD;
		hi = 0;
		len += uni_put(b + len, c);
	}
	return len;
}

/* more input within 'ttimeoutlen'? */
static int more(void) { return WaitForSingleObject(hin, TTIMEOUTLEN) != WAIT_TIMEOUT; }

/* no job control: Ctrl-Z does nothing, as in Neovim on Windows */
static void tty_suspend(void) {}
#else
static struct termios saved;
static int sigpipe[2] = { -1, -1 };

static long put(const unsigned char *s, size_t n)
{
	ssize_t w = write(1, s, n);
	return w < 0 && errno == EINTR ? 0 : w;
}

static int mode(int raw)
{
	if (!raw) return tcsetattr(0, TCSAFLUSH, &saved);
	struct termios t = saved;
	t.c_iflag &= ~(tcflag_t)(BRKINT | ICRNL | INPCK | ISTRIP | IXON);
	t.c_oflag &= ~(tcflag_t)OPOST;
	t.c_cflag |= CS8;
	t.c_lflag &= ~(tcflag_t)(ECHO | ICANON | IEXTEN | ISIG);
	t.c_cc[VMIN] = 0;
	t.c_cc[VTIME] = 0;
	return tcsetattr(0, TCSAFLUSH, &t);
}

static void on_winch(int sig)
{
	int e = errno;
	(void)sig;
	if (write(sigpipe[1], "w", 1) < 0) {}   /* full pipe: a resize is pending anyway */
	errno = e;
}

static int tty_open(void)
{
	if (!isatty(1) || tcgetattr(0, &saved) || pipe(sigpipe)) return -1;
	fcntl(sigpipe[0], F_SETFL, O_NONBLOCK);
	fcntl(sigpipe[1], F_SETFL, O_NONBLOCK);
	struct sigaction sa = { .sa_handler = on_winch };
	sigaction(SIGWINCH, &sa, NULL);
	return raw();
}

static int tty_fds(int fds[2]) { fds[0] = 0; fds[1] = sigpipe[0]; return 2; }

static void tty_size(int id, int *rows, int *cols)
{
	(void)id;
	struct winsize ws;
	if (ioctl(1, TIOCGWINSZ, &ws) || !ws.ws_row || !ws.ws_col) { *rows = 24; *cols = 80; return; }
	*rows = ws.ws_row;
	*cols = ws.ws_col;
}

static int resized(void)
{
	unsigned char c;
	int r = 0;
	while (read(sigpipe[0], &c, 1) == 1) r = 1;
	return r;
}

static long rd(unsigned char *b, int room)
{
	ssize_t r = room > 0 ? read(0, b, (size_t)room) : 0;
	/* VMIN is 0, so no key and no terminal both read as 0 bytes */
	struct pollfd p = { .fd = 0 };
	return r > 0 ? r : room > 0 && poll(&p, 1, 0) > 0 ? -1 : 0;
}

static int more(void)
{
	struct pollfd p = { .fd = 0, .events = POLLIN };
	return poll(&p, 1, TTIMEOUTLEN) < 0 || p.revents & POLLIN;
}

static void tty_suspend(void)
{
	cooked();
	kill(0, SIGTSTP);
	raw();
	/* a resize while stopped went to the shell, the foreground job then */
	if (write(sigpipe[1], "w", 1) < 0) {}
}
#endif

static void flush(void)
{
	for (size_t i = 0; i < on;) {
		long w = put(ob + i, on - i);
		if (w < 0) break;
		i += (size_t)w;
	}
	on = 0;
}

static void out(const void *s, size_t n)
{
	for (const unsigned char *p = s; n;) {
		size_t k = n < sizeof ob - on ? n : sizeof ob - on;
		memcpy(ob + on, p, k);
		p += k, n -= k;
		if ((on += k) == sizeof ob) flush();
	}
}

static void outs(const char *s) { out(s, strlen(s)); }

static int raw(void)
{
	if (mode(1)) return -1;
	raw_on = 1;
	/* the mouse as Neovim's TUI asks for it ('mouse' nvi): buttons and
	   their drags (1002) in SGR reports (1006);
	   2004: bracketed paste; 22: keep the title, for 23 (Neovim's) */
	outs("\x1b[22;0t\x1b[?1049h\x1b[?1002h\x1b[?1006h\x1b[?2004h\x1b[H\x1b[2J");
	flush();
	return 0;
}

static void cooked(void)
{
	if (!raw_on) return;
	outs("\x1b[0m\x1b[?25h\x1b[?1002l\x1b[?1006l\x1b[?2004l\x1b[?1049l\x1b[23;0t");
	flush();
	mode(0);
	raw_on = 0;
}

static void tty_close(void) { cooked(); }

/* one screen for every tab page: nothing to open, close or raise */
static int  tty_frame_open(int id) { (void)id; return 0; }
static void tty_frame_none(int id) { (void)id; }

static int tty_ready(int id) { (void)id; return 1; }   /* a terminal has no frame callback */

/* The key at s[0..n): its length in bytes, 0 if s may be the start of a
   longer key (Neovim's TERMKEY_RES_AGAIN), or with force the first byte
   alone.  *k is the key, or -1 for a sequence that gives none.  A byte that
   is not part of well-formed UTF-8 is U+FFFD: keys.h has no raw bytes, and
   text must never decode to a KEY_* code. */
static int key(const unsigned char *s, int n, int force, int *k)
{
	static int paste, cr;                        /* in a paste: its length so far, from 1; its last byte was a CR */
	*k = s[0] < 0x80 ? s[0] : 0xFFFD;
	if (paste) {
		/* every byte up to CSI 201 ~ is text, an Esc too, so a tail that
		   may be the end waits for the rest however long it takes; CR
		   and CR LF, which terminals send for a line break, are one */
		int j = 0;
		while (j < n && j < 6 && s[j] == "\x1b[201~"[j]) j++;
		if (j == 6) { *k = KEY_PASTE_END + paste - 1; paste = 0; return 6; }
		if (j == n) return 0;
		*k = s[0] == '\n' && cr ? -1 : KEY_PASTE + (s[0] == '\r' ? '\n' : s[0]);
		cr = s[0] == '\r';
		paste += *k >= 0;
		return 1;
	}
	if (s[0] == 27) {
		if (n == 1) return force;                    /* Esc, or the start of a sequence */
		if (s[1] != '[') return 1;
		int j = 2;                                   /* CSI: parameters, then a final byte */
		while (j < n && (s[j] < 0x40 || s[j] > 0x7e)) j++;
		if (j == n) return force;
		*k = s[2] == 'A' ? KEY_UP : s[2] == 'B' ? KEY_DOWN : s[2] == 'C' ? KEY_RIGHT : s[2] == 'D' ? KEY_LEFT
		   : s[2] == '3' && s[3] == '~' ? KEY_DEL      /* Delete: termkey's CSI 3 ~ */
		   : s[2] == 'Z' ? KEY_S_TAB : -1;             /* Shift-Tab: termkey's CSI Z */
		/* xterm's F5, F8, F9, F10, F11, Shift (;2) with F5 and F11, Control
		   (;5) with F10 and Control+Shift (;6) with F10 and F9; a paste's start */
		static const char *const fs[] = { "15~", "19~", "20~", "21~", "23~", "15;2~", "23;2~", "21;5~", "21;6~", "20;6~",
			"H", "F", "1~", "4~", "7~", "8~", "5~", "6~", "200~" };   /* tmux's Home and End are 1~ and 4~, rxvt's 7~ and 8~ */
		static const int fk[] = { KEY_F5, KEY_F8, KEY_F9, KEY_F10, KEY_F11, KEY_S_F5, KEY_S_F11, KEY_C_F10, KEY_CS_F10, KEY_CS_F9,
			KEY_HOME, KEY_END, KEY_HOME, KEY_END, KEY_HOME, KEY_END, KEY_PGUP, KEY_PGDN, KEY_PASTE_START };
		for (size_t i = 0; i < sizeof fk / sizeof *fk; i++)
			if ((size_t)j - 1 == strlen(fs[i]) && !memcmp(s + 2, fs[i], strlen(fs[i]))) *k = fk[i];
		if (*k == KEY_PASTE_START) paste = 1, cr = 0;
		/* an SGR mouse report, CSI < button ; column ; row M (m: a
		   release): the left button (0), its drag (32), its release and
		   the wheel up, down, left, right (64 to 67), Shift, Alt and Ctrl
		   (4, 8, 16) dropped, as no modifier reaches the mouse keys;
		   another button gives none (termkey's numbers, as Neovim's
		   forward_mouse_event() names them) */
		if (s[2] == '<' && (s[j] == 'M' || s[j] == 'm')) {
			const char *p = (const char *)s + 3, *e = (const char *)s + j;
			long b = match_num(&p, e), c = p < e ? (p++, match_num(&p, e)) : -1, r = p < e ? (p++, match_num(&p, e)) : -1;
			b = b % 4 + b / 32 * 32;
			int what = b == 0 ? (s[j] == 'M' ? KEY_MOUSE_LEFT : KEY_MOUSE_RELEASE) : b == 32 ? KEY_MOUSE_DRAG
			         : b == 64 ? KEY_WHEEL_UP : b == 65 ? KEY_WHEEL_DOWN : b == 66 ? KEY_WHEEL_LEFT : b == 67 ? KEY_WHEEL_RIGHT : 0;
			*k = what && c > 0 && r > 0 && p == e ? key_mouse(what, (int)(r > 4096 ? 4096 : r) - 1, (int)(c > 4096 ? 4096 : c) - 1) : -1;
		}
		return j + 1;
	}
	if (s[0] < 0xC2 || s[0] > 0xF4) return 1;      /* ASCII, or no UTF-8 lead */
	int len = s[0] >= 0xF0 ? 4 : s[0] >= 0xE0 ? 3 : 2, j = 1;
	while (j < len && j < n && (s[j] & 0xC0) == 0x80) j++;
	if (j < len) return j == n ? force : 1;          /* cut short, or broken: the byte alone */
	unsigned v = s[0] & (len == 2 ? 0x1Fu : 0x0Fu);  /* a 4-byte lead's bit 3 is 0 */
	for (j = 1; j < len; j++) v = v * 64 + (s[j] & 0x3Fu);
	/* overlong (2-byte ones are refused by the lead), surrogate, past U+10FFFF */
	if ((len == 3 && (v < 0x800 || (v >= 0xD800 && v <= 0xDFFF))) || (len == 4 && (v < 0x10000 || v > 0x10FFFF)))
		return 1;
	*k = (int)v;
	return len;
}

/* Bytes to keys: UTF-8 to code points, CSI arrows, Delete and mouse reports
   to KEY_*, other CSI sequences dropped.  A read that ends inside a key keeps that tail and, if
   no more input comes within TTIMEOUTLEN ms, takes it byte by byte: an Esc
   typed alone is Esc, as in Neovim (tinput_timer_cb). */
static int tty_input(int *k, int *from, int max)
{
	static unsigned char b[256];
	static int held;
	int n = 0;
	if (resized() && max > 0) k[n++] = KEY_RESIZE;
	/* each byte gives at most one key, so never read more than there are
	   slots: what is not read stays in the terminal and keeps poll waking */
	int room = max - n - held;
	if (room > (int)sizeof b - held) room = (int)sizeof b - held;
	long r = rd(b + held, room);
	if (r < 0) return -1;
	r += held;
	int i = 0, force = 0, x, len;
	for (;;) {
		while (i < r && n < max && (len = key(b + i, (int)(r - i), force, &x)) > 0) {
			if (x >= 0) k[n++] = x;
			i += len;
		}
		/* The tail of a key: wait for the rest.  With no slots to spare
		   for it, keep it for a call with more; a "key" as long as the
		   buffer cannot grow; a signal (a resize) ends the wait early. */
		if (force || i == r || n == max || room <= 0) break;
		if (r - i < (long)sizeof b && more()) break;
		force = 1;
	}
	held = (int)(r - i);
	memmove(b, b + i, (size_t)held);
	for (i = 0; i < n; i++) from[i] = -1;   /* the one screen: no window */
	return n;
}

/* SGR 0, the attribute, then the face's style and colours from the shared
   table (ref/theme.c), in that order; an undercurl and its colour are
   kitty's SGR 4:3 and 58, which Ghostty and WezTerm take (Neovim's
   default Smulx and Setulc) */
static void style(const Cell *x)
{
	char s[96];
	const Face *b, *u, *f = grid_face(x, &b, &u);
	int n = snprintf(s, sizeof s, "\x1b[0%s%s%s%s%s", x->attr == ATTR_REV ? ";7" : x->attr == ATTR_DIM ? ";2" : "",
	                 f->style & FACE_BOLD ? ";1" : "", f->style & FACE_ITALIC ? ";3" : "",
	                 u->style & FACE_UNDERCURL ? ";4:3" : u->style & FACE_UNDERLINE ? ";4" : "", f->style & FACE_STRIKE ? ";9" : "");
	if (f->style & FACE_FG) n += snprintf(s + n, sizeof s - (size_t)n, ";38;2;%d;%d;%d", f->fg[0], f->fg[1], f->fg[2]);
	if (b->style & FACE_BG) n += snprintf(s + n, sizeof s - (size_t)n, ";48;2;%d;%d;%d", b->bg[0], b->bg[1], b->bg[2]);
	if (u->style & FACE_SP) n += snprintf(s + n, sizeof s - (size_t)n, ";58:2::%d:%d:%d", u->sp[0], u->sp[1], u->sp[2]);
	s[n] = 'm'; s[n + 1] = 0;
	outs(s);
}

static void tty_present(int id, const Grid *g, Grid *shown)
{
	(void)id;
	char b[64];
	outs("\x1b[?2026h\x1b[?25l");
	if (shown->rows != g->rows || shown->cols != g->cols) {
		if (grid_resize(shown, g->rows, g->cols)) { outs("\x1b[?25h\x1b[?2026l"); flush(); return; }
		outs("\x1b[0m\x1b[H\x1b[2J");
	}
	unsigned long a = -1;           /* the style sent last: ul, bg, face and attr */
	int pr = -1, pc = -1;
	for (int r = 0; r < g->rows; r++)
		for (int c = 0; c < g->cols; c++) {
			const Cell *x = &g->c[r * g->cols + c];
			Cell *y = &shown->c[r * g->cols + c];
			if (grid_cell_eq(x, y)) continue;
			*y = *x;
			if (!x->len) continue;
			int wide = c + 1 < g->cols && !x[1].len;
			unsigned long k = (unsigned long)x->ul << 24 | (unsigned long)x->bg << 16 | x->face << 8 | x->attr;
			if (k != a) { a = k; style(x); }
			/* The terminal may give a non-ASCII character another width
			   than the grid does (East Asian ambiguous, newer emoji), so
			   Neovim's print_cell_at_pos() clears both cells of a wide one
			   first and moves the cursor again after it.  Its test is
			   "ambiguous width"; uni.h has none, so this takes every
			   cluster that is not one ASCII byte, which costs bytes, never
			   cells. */
			if (wide && x->len > 1) {
				if (r != pr || c != pc) { snprintf(b, sizeof b, "\x1b[%d;%dH", r + 1, c + 1); outs(b); }
				outs("  ");
				pr = -1;
			}
			if (r != pr || c != pc) { snprintf(b, sizeof b, "\x1b[%d;%dH", r + 1, c + 1); outs(b); }
			out(grid_text(x), x->len);
			pr = x->len == 1 ? r : -1;
			pc = c + 1 + wide;
		}
	snprintf(b, sizeof b, "\x1b[%d;%dH\x1b[?25h\x1b[?2026l", g->crow + 1, g->ccol + 1);
	outs(b);
	flush();
}

/* OSC 52, as Neovim's vim.ui.clipboard.osc52.  Never read: most terminals
   refuse, or ask the person, and Neovim waits a second for the answer; a put
   takes the editor's own last yank, and a paste is the terminal's */
static int tty_clip_set(const char *s, size_t n)
{
	Str b = { 0 };
	int bad = str_base64(&b, (const unsigned char *)s, n);
	if (!bad) outs("\x1b]52;c;"), out(b.s, b.n), out("==", (3 - n % 3) % 3), outs("\x1b\\"), flush();
	str_free(&b);
	return bad;
}
static long tty_clip_get(char *buf, size_t max) { (void)buf; (void)max; return -1; }
/* no pixels, so no images (Backend.cell, thread 0's, agreed) */
static void tty_none(int *a, int *b) { *a = *b = 0; }
static void tty_cell(int id, int *w, int *h) { (void)id; tty_none(w, h); }
static void tty_title(int id, const char *s) { (void)id; outs("\x1b]2;"); outs(s); outs("\a"); flush(); }

const Backend backend_tty = {
	tty_open, tty_close, tty_frame_open, tty_frame_none, tty_frame_none, tty_fds, tty_input, tty_size, tty_ready,
	tty_present, tty_suspend, tty_clip_set, tty_clip_get, tty_cell, tty_title
};
