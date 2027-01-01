/* End-to-end flows (Davy, 2026-12-06: "The aim is to ensure the
   overarching architecture remains effective"): the editor binary itself,
   in a terminal, driven by a script as a person would, across every module
   a task touches (main.c's loop, the keys, the core, the terminal, the
   servers and processes it talks to), and the screen read back through the
   terminal model of the frame tests (test_tty_vt.h, which also refuses any
   sequence the backend should not send).
   usage: flow HOMEROS SCRIPT; exit 1 on failure.  Each tests/flow_*.txt is
   a script; its lines:
     # ...         a comment (a requirement id here counts for tools/trace.py)
     $ COMMAND     sh -c COMMAND in the flow's folder, the editor running on; it
                   must exit 0; a see right after it counts the frames shown
                   while it ran too
                   ($FLOW_DIR that folder, $FLOW_SRC tests/)
     cd DIR        the next commands and the editor run in DIR (in the folder)
     start ARGS    HOMEROS -t ARGS in a 30 x 100 terminal
     window ARGS   HOMEROS ARGS there: with no display it falls back to the
                   terminal, but is itself as in its own window
     keys KEYS     typed, in Neovim's notation (keyname.h's, and <F5> <S-F5>
                   <F8> <F9> <F10> <F11> <S-F11> <C-S-F9> <Up> <Down> <Home> <End>
                   <PageUp> <PageDown>), and the mouse at a
                   cell as tools/conform.py writes it, <ScrollWheelDown:ROW,COL>,
                   sent as the SGR report a terminal sends; <PasteStart> and
                   <PasteEnd> as it marks a paste)
     see TEXT      the screen shows TEXT within a row, within 60 s
     lit TEXT      as see, all of TEXT in colours that are not the text's own
                   (the cursor's line has them everywhere)
     not TEXT      the screen, once still for 200 ms, does not show TEXT
     unlit TEXT    as not, TEXT in such colours
     title TEXT    the terminal's title is TEXT within 60 s
     clip TEXT     the system clipboard holds TEXT (\n for a line break) within
                   60 s
     end           the editor has exited 0 (under ASan: no leak) within 60 s
     kill          the editor is killed where it stands, as by a crash
   The folder is new, and HOME and the XDG folders are in it, so nothing of
   the person's leaks in and nothing of a run is left for the next; it is
   removed after a pass and kept after a failure. */
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pty.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "check.h"
#include "grid.h"
#include "uni.h"
#include "test_tty_vt.h"

enum { ROWS = 30, COLS = 100, WAIT_MS = 60000 };
static Vt t;
static int fd = -1, status = -1;
static pid_t pid;
static const char *script;
static int lineno;

static int width(const unsigned char *s, int n) { return uni_width(s, (size_t)n, 0); }

static long long now_ms(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static int lit;   /* only what is coloured counts */

/* the screen as text, a row a line */
static const char *screen(void)
{
	static char s[ROWS * (COLS * GRID_CLUSTER_MAX + 1) + 1];
	size_t n = 0;
	for (int r = 0; r < t.rows; r++, s[n++] = '\n')
		for (int c = 0; c < t.cols; c++) {
			const VtCell *x = vt_at(&t, r, c);
			if (lit && !x->face) s[n++] = ' ';
			else memcpy(s + n, x->ch, x->len), n += x->len;
		}
	return s[n] = 0, s;
}

static void fail(const char *what, const char *arg)
{
	fprintf(stderr, "%s:%d: FAIL %s %s\n%s%s%s", script, lineno, what, arg, t.bad ? "terminal: " : "", t.bad ? t.why : "", t.bad ? "\n" : "");
	fprintf(stderr, "screen:\n%sthe flow's folder, kept: %s\n", screen(), getenv("FLOW_DIR"));
	if (pid > 0 && status < 0) kill(pid, SIGKILL), waitpid(pid, NULL, 0);
	exit(1);
}

static const char *want;   /* a see's text, looked for at every frame's end */
static int seen;

/* reads what the editor writes within ms: 1 something, 0 nothing, -1 the
   editor closed the terminal (it ended) */
static int pump(int ms)
{
	unsigned char b[65536];
	struct pollfd p = { .fd = fd, .events = POLLIN };
	if (fd < 0) return -1;
	if (poll(&p, 1, ms) <= 0) return 0;
	ssize_t n = read(fd, b, sizeof b);
	if (n > 0) {
		/* one read can hold several frames: a see's text counts if any showed it */
		for (ssize_t i = 0; i < n; i++) {
			int was = t.sync;
			vt_feed(&t, b + i, 1);
			seen |= want && was && !t.sync && strstr(screen(), want);
		}
		return 1;
	}
	if (n < 0 && errno == EINTR) return 0;
	return close(fd), fd = -1;   /* EIO */
}

/* sh -c c, the editor's writes read meanwhile: with the terminal full it
   waits, so a command that waits for the editor would wait for ever */
static int sh(const char *c)
{
	int st = 1;   /* waitpid failing is no success */
	pid_t p = fork();
	CHECK(p >= 0);
	if (!p) execl("/bin/sh", "sh", "-c", c, (char *)NULL), _exit(127);
	while (!waitpid(p, &st, WNOHANG)) if (pump(10) < 0) usleep(1000);
	return st;
}

static void type(const char *s)
{
	static const struct { const char *n, *b; } named[] = {
		{ "<F5>", "\x1b[15~" }, { "<S-F5>", "\x1b[15;2~" }, { "<F8>", "\x1b[19~" }, { "<F9>", "\x1b[20~" }, { "<F10>", "\x1b[21~" },
		{ "<F11>", "\x1b[23~" }, { "<S-F11>", "\x1b[23;2~" }, { "<C-S-F9>", "\x1b[20;6~" }, { "<Up>", "\x1b[A" }, { "<Down>", "\x1b[B" }, { "<Left>", "\x1b[D" }, { "<Right>", "\x1b[C" },
		{ "<Home>", "\x1b[H" }, { "<End>", "\x1b[F" }, { "<PageUp>", "\x1b[5~" }, { "<PageDown>", "\x1b[6~" },
		{ "<Esc>", "\x1b" }, { "<CR>", "\r" }, { "<Tab>", "\t" }, { "<BS>", "\x7f" }, { "<Space>", " " },
		{ "<PasteStart>", "\x1b[200~" }, { "<PasteEnd>", "\x1b[201~" },
	};
	while (*s) {
		const char *b = NULL;
		char c[2] = { 0 };
		for (size_t i = 0; i < sizeof named / sizeof *named && !b; i++)
			if (!strncmp(s, named[i].n, strlen(named[i].n))) b = named[i].b, s += strlen(named[i].n);
		if (!b && !strncmp(s, "<C-", 3) && s[3] >= 'a' && s[3] <= 'z' && s[4] == '>') c[0] = (char)(s[3] - 'a' + 1), b = c, s += 5;
		static const char *const mouse[] = { "<LeftMouse:", "<LeftDrag:", "<LeftRelease:", "<ScrollWheelUp:", "<ScrollWheelDown:", "<ScrollWheelLeft:", "<ScrollWheelRight:" };
		static char m[32];
		for (int i = 0, r, col, n = 0; i < 7 && !b; i++)
			if (!strncmp(s, mouse[i], strlen(mouse[i])) && sscanf(s + strlen(mouse[i]), "%d,%d>%n", &r, &col, &n) == 2 && n) {
				snprintf(m, sizeof m, "\x1b[<%d;%d;%d%c", (int[]){ 0, 32, 0, 64, 65, 66, 67 }[i], col + 1, r + 1, i == 2 ? 'm' : 'M');
				b = m, s += strlen(mouse[i]) + (size_t)n;
			}
		if (!b) c[0] = *s++, b = c;
		if (write(fd, b, strlen(b)) != (ssize_t)strlen(b)) fail("keys", "not written");
		/* an Esc and a key at once are Alt and the key (tty.c's TTIMEOUTLEN) */
		if (!strcmp(b, "\x1b")) for (long long z = now_ms() + 120; now_ms() < z; ) pump(10);
	}
}

static void start(const char *argv0, char *args, int tty)
{
	struct winsize ws = { .ws_row = ROWS, .ws_col = COLS };
	char *argv[16] = { (char *)argv0, tty ? "-t" : NULL };
	int n = 1 + tty;
	for (char *a = strtok(args, " "); a && n < 15; a = strtok(NULL, " ")) argv[n++] = a;
	argv[n] = NULL;
	vt_init(&t, ROWS, COLS, width);
	pid = forkpty(&fd, NULL, NULL, &ws);
	CHECK(pid >= 0);
	if (!pid) execv(argv0, argv), _exit(127);
	status = -1;
}

int main(int argc, char **argv)
{
	CHECK(argc == 3);
	static char dir[] = "/var/tmp/flowXXXXXX", line[4096], bin[4096], src[4096];
	FILE *f = fopen(script = argv[2], "r");
	CHECK(f && realpath(argv[1], bin) && realpath("tests", src) && !setenv("FLOW_SRC", src, 1) && mkdtemp(dir) && !chdir(dir));
	static const char *const env[] = { "HOME", "XDG_CONFIG_HOME", "XDG_STATE_HOME", "XDG_DATA_HOME", "XDG_CACHE_HOME" };
	for (size_t i = 0; i < sizeof env / sizeof *env; i++) {
		char p[64];
		snprintf(p, sizeof p, "%s/%s", dir, i ? env[i] + 4 : "home");
		CHECK(!mkdir(p, 0700) && !setenv(env[i], p, 1));
	}
	setenv("FLOW_DIR", dir, 1);
	unsetenv("WAYLAND_DISPLAY");
	while (fgets(line, sizeof line, f)) {
		lineno++;
		line[strcspn(line, "\n")] = 0;
		char *a = strchr(line, ' ');
		a = a ? a + 1 : line + strlen(line);
		if (!*line || *line == '#') continue;
		if (*line == '$') {
			/* a see after it counts the frames read while it runs too */
			static char next[sizeof line];
			long at = ftell(f);
			if (fgets(next, sizeof next, f) && !strncmp(next, "see ", 4)) next[strcspn(next, "\n")] = 0, want = next + 4;
			CHECK(!fseek(f, at, SEEK_SET));
			if (sh(a)) fail("command", a);
		}
		else if (!strncmp(line, "cd ", 3)) { if (chdir(a)) fail("cd", a); }
		else if (!strncmp(line, "start", 5)) start(bin, a, 1);
		else if (!strncmp(line, "window", 6)) start(bin, a, 0);   /* no -t: as its own window, here in the terminal */
		else if (!strncmp(line, "keys ", 5)) type(a);
		else if (!strncmp(line, "see ", 4) || (lit = !strncmp(line, "lit ", 4))) {
			for (long long z = now_ms() + WAIT_MS; !strstr(screen(), want = a) && !seen && !t.bad; ) if (now_ms() > z || pump(50) < 0) fail(lit ? "lit" : "see", a);
			if (t.bad) fail("see", a);
			want = NULL, seen = lit = 0;
		}
		else if (!strncmp(line, "not ", 4) || (lit = !strncmp(line, "unlit ", 6))) {
			while (pump(200) > 0 && !t.bad) continue;
			if (t.bad || strstr(screen(), a)) fail(lit ? "unlit" : "not", a);
			lit = 0;
		}
		else if (!strncmp(line, "title ", 6) || !strncmp(line, "clip ", 5)) {
			const char *is = *line == 't' ? t.title : t.clip;
			for (char *p; (p = strstr(a, "\\n")); ) *p = '\n', memmove(p + 1, p + 2, strlen(p + 1));
			for (long long z = now_ms() + WAIT_MS; strcmp(is, a); ) if (now_ms() > z || t.bad || pump(50) < 0) fail(line, is);
		}
		else if (!strcmp(line, "end")) {
			for (long long z = now_ms() + WAIT_MS; status < 0 && now_ms() < z; ) {
				pump(50);
				if (waitpid(pid, &status, WNOHANG) <= 0) status = -1;
			}
			char w[32];
			snprintf(w, sizeof w, "%d (wait status)", status);
			if (status) fail("end", status < 0 ? "still running" : w);
			pid = 0;
		}
		else if (!strcmp(line, "kill")) {
			CHECK(!kill(pid, SIGKILL) && waitpid(pid, NULL, 0) == pid);
			close(fd), fd = -1, pid = 0;
		}
		else fail("unknown line", line);
	}
	if (pid > 0) fail("script", "ends with the editor running (end it with :q! and end)");
	printf("flow %s: ok\n", script);
	snprintf(line, sizeof line, "rm -rf %s", dir);
	return system(line) != 0;
}
