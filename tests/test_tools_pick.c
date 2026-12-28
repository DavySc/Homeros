/* requirements (design/FEATURES.md): F4.2 */
/* The pickers end to end: a scratch tree, the real loop and rg, keys typed
   into the picker, the list read back from the drawn grid.  The orders are
   snacks.picker's own on the same tree (src/tools/conform/pick.lua). */
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <math.h>
#include <time.h>
#include <unistd.h>
#include "check.h"
#include "core.h"
#include "keys.h"
#include "loop.h"
#include "shada.h"
#include "tools.h"
#include "paste.h"
static Editor e;
static Grid g;

/* every path has its own length, so rg's order (it lists in parallel) never
   decides a tie */
static const char *tree[] = {
	"Makefile", "README.md", "picker.lua", "docs/READ.md", "src/core/core.c", "src/core/coredd.hpp",
	"src/tools/pick.c", "tests/test_pick.c", "src/tools/match.hh", "src/tools/matchx.ccc", ".hidden/x.c", NULL
};

static long long ms(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000LL + t.tv_nsec / 1000000;
}

/* until 300 ms pass with nothing for the picker: the finder is done (a
   killed finder's end wakes the loop too, so the wait is timed) */
static void settle(void)
{
	long long t0 = ms();
	while (ms() - t0 < 300) {
		core_changed = 0;
		CHECK(!loop_once(300));
		if (core_changed) t0 = ms();
	}
}

static void type(const char *s)
{
	for (; *s; s++) CHECK(tools_key(&e, (unsigned char)*s));
	settle();
}

static int by_str(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }

/* The list as drawn: one name per row, the selected row first if sel.  If
   set, sorted, a grep row "path:line:col:text" cut to "path:line" (rg
   lists files in parallel, and so in no fixed order; git untracked files
   after its index). */
static void rows(char *out, size_t cap, int set)
{
	core_draw(&e, NULL, &g);
	tools_draw(&e, &g);
	size_t n = 0;
	out[0] = 0;
	for (int r = 0; r < g.rows; r++) {
		char line[1024];
		size_t k = 0;
		for (int c = 0; c < g.cols && k + 4 < sizeof line; c++) {
			Cell *x = &g.c[r * g.cols + c];
			memcpy(line + k, x->ch, x->len); k += x->len;
		}
		line[k] = 0;
		/* a list row is "│ path ││preview│": take what is between the first two bars */
		char *s = strstr(line, "\xe2\x94\x82"), *z;
		if (strstr(line, "\xe2\x94\x9c")) continue;     /* the prompt's underline */
		if (!s || !(z = strstr(s + 3, "\xe2\x94\x82"))) continue;
		s += 3; *z = 0;
		while (*s == ' ') s++;
		while (z > s && z[-1] == ' ') *--z = 0;
		if (!*s || strstr(s, "> ") == s || !strcmp(s, "No matches")) continue;
		if (n + strlen(s) + 2 < cap) { n += (size_t)snprintf(out + n, cap - n, "%s|", s); }
	}
	if (!set) return;
	char got[4096], *row[64];
	int k = 0;
	snprintf(got, sizeof got, "%s", out);
	for (char *s = got, *z; (z = strchr(s, '|')); s = z + 1) {
		*z = 0;
		char *c = strchr(s, ':');
		if (c && (c = strchr(c + 1, ':'))) *c = 0;
		CHECK(k < 64);
		row[k++] = s;
	}
	qsort(row, (size_t)k, sizeof *row, by_str);
	n = 0;
	out[0] = 0;
	for (int i = 0; i < k; i++) n += (size_t)snprintf(out + n, cap - n, "%s|", row[i]);
}

/* The list once it is want, or as it is after 10 s: 300 ms with nothing
   new is not the finder's end on a loaded machine (an rg that paused
   longer, PR 289's CI) */
static void until_rows(char *got, size_t cap, const char *want, int set)
{
	for (long long t0 = ms(); rows(got, cap, set), strcmp(got, want) && ms() - t0 < 10000; ) loop_once(100);
}

/* set: sorted, a grep row cut to "path:line" (rows) */
static void expect_in(int what, const char *prompt, const char *want, int set)
{
	char got[4096];
	CHECK(!tools_pick(&e, what));
	type(prompt);
	until_rows(got, sizeof got, want, set);
	if (strcmp(got, want) && getenv("SHOW")) for (int r = 0; r < g.rows; r++) { for (int c = 0; c < g.cols; c++) { Cell *x = &g.c[r * g.cols + c]; fwrite(x->ch, 1, x->len, stderr); } fputc('\n', stderr); }
	if (strcmp(got, want)) { fprintf(stderr, "picker %d \"%s\"\n  want %s\n  ours %s\n", what, prompt, want, got); exit(1); }
	tools_key(&e, KEY_ESC); tools_key(&e, KEY_ESC);
}

static void expect_src(int what, const char *prompt, const char *want) { expect_in(what, prompt, want, 0); }
static void expect(const char *prompt, const char *want) { expect_src(PICK_SMART, prompt, want); }

static void expect_set(int what, const char *prompt, const char *want) { expect_in(what, prompt, want, 1); }

static void expect_grep(const char *prompt, const char *want) { expect_set(PICK_GREP, prompt, want); }

/* Opens the picker what, types prompt, then key (Enter, CTRL-S, -V, -T). */
static void choose(int what, const char *prompt, int key)
{
	CHECK(!tools_pick(&e, what));
	type(prompt);
	CHECK(tools_key(&e, key));
	settle();
}

/* Is s anywhere on the drawn screen? */
static int drawn(const char *s)
{
	core_draw(&e, NULL, &g);
	tools_draw(&e, &g);
	for (int r = 0; r < g.rows; r++) {
		char line[4096];
		size_t k = 0;
		for (int c = 0; c < g.cols && k + 4 < sizeof line; c++) { Cell *x = &g.c[r * g.cols + c]; memcpy(line + k, x->ch, x->len); k += x->len; }
		line[k] = 0;
		if (strstr(line, s)) return 1;
	}
	return 0;
}

/* the cell where the text s starts on the drawn screen (one byte a cell), or NULL */
static const Cell *cell_of(const char *s)
{
	size_t n = strlen(s);
	for (int i = 0; i < g.rows * g.cols; i++) {
		size_t k = 0;
		while (k < n && i + (int)k < g.rows * g.cols && g.c[i + (int)k].len == 1 && g.c[i + (int)k].ch[0] == s[k]) k++;
		if (k == n) return &g.c[i];
	}
	return NULL;
}

static int count_wins(void) { int n = 0; for (Win *w = e.wins; w; w = w->next) n++; core_draw(&e, NULL, &g); return n; }
static int count_tabs(void) { int n = 0; for (Tab *t = e.tabs; t; t = t->next) n++; return n; }

/* Davy, 2026-11-30: the pickers search the current file's git project,
   whatever the cwd; git lists its files (tracked and untracked, its
   ignores kept, dotfiles too, as projectile); SPC p p lists the projects
   of the open and recent files and opens one's files. */
static void projects(void)
{
	CHECK(!system("mkdir -p proj/sub proj/build proj/.github proj2 && cd proj && git init -q && printf 'build/\\n' > .gitignore"
	              " && touch a.c build/x.o .github/ci.yml && printf 'needle\\n' > sub/b.c && printf 'int\\tpreviewme;\\n' > sub/p.c && git add a.c .gitignore"
	              " && cd ../proj2 && git init -q && touch c.c"));
	CHECK(!core_edit_file(&e, "proj2/c.c", 0) && !core_edit_file(&e, "proj/sub/b.c", 0));
	expect_set(PICK_FILES, "", ".github/ci.yml|.gitignore|a.c|sub/b.c|sub/p.c|");
	/* a git that fails: rg lists them, hidden files left out as fd's */
	setenv("GIT_DIR", "/nonexistent", 1);
	expect_set(PICK_FILES, "", "a.c|sub/b.c|sub/p.c|");
	unsetenv("GIT_DIR");
	/* grep and the preview in the project too, not in the cwd */
	expect_grep("needle", "sub/b.c:1|");
	/* not in a submodule, as the file list; its name alone does not hide
	   another folder's */
	CHECK(!system("cd proj && mkdir -p ext/lib sub/ext/lib && echo needle | tee ext/lib/l.c > sub/ext/lib/m.c"
	              " && printf '[submodule \"l\"]\\n\\tpath = ext/lib\\n\\turl = x\\n[submodule \"k\"]\\n\\tpath = ext/none\\n' > .gitmodules"));
	expect_grep("needle", "sub/b.c:1|sub/ext/lib/m.c:1|");
	expect_grep("needle -- -g *.c", "sub/b.c:1|sub/ext/lib/m.c:1|");
	CHECK(!system("cd proj && printf '[submodule \"l\"]\\n\\tpath = ext/lib' > .gitmodules"));
	expect_grep("needle", "sub/b.c:1|sub/ext/lib/m.c:1|");
	CHECK(!system("cd proj && rm -r .gitmodules ext sub/ext"));
	CHECK(!tools_pick(&e, PICK_FILES));
	type("sub/p");
	CHECK(drawn("previewme"));
	/* its line number, its colours, its Tab to the next multiple of 8 */
	const Cell *in = cell_of("int"), *pv = cell_of("previewme");
	CHECK(in && pv && pv - in == 8 && in->face != FACE_NONE && in[-2].ch[0] == '1' && in[-2].face == FACE_LINE_NR);
	type("zzqq");
	CHECK(drawn("No matches"));
	tools_key(&e, KEY_ESC); tools_key(&e, KEY_ESC);
	/* a previewed line that starts with a NUL byte: fgets gives it as
	   empty, and the preview reads nothing before it */
	CHECK(!system("cd proj && printf 'top\\n\\0nul\\nend\\n' > sub/z.bin"));
	CHECK(!tools_pick(&e, PICK_FILES));
	type("sub/z.bin");
	for (long long t0 = ms(); !drawn("top") && ms() - t0 < 10000; ) loop_once(100);
	CHECK(drawn("top"));
	tools_key(&e, KEY_ESC); tools_key(&e, KEY_ESC);
	/* a comment opened above the shown lines colours them too */
	CHECK(!system("cd proj && { echo '/*'; seq 99 | sed 's/^/filler /'; echo 'deepneedle */'; } > sub/d.c"));
	CHECK(!tools_pick(&e, PICK_GREP));
	type("deepneedle");
	for (long long t0 = ms(); !drawn("filler 99") && ms() - t0 < 10000; ) loop_once(100);   /* rg's pace (until_rows) */
	CHECK(cell_of("filler 99") && cell_of("filler 99")->face == FACE_COMMENT);
	tools_key(&e, KEY_ESC); tools_key(&e, KEY_ESC);
	CHECK(!tools_pick(&e, PICK_SMART) && drawn(" Files ") && !drawn("No matches"));
	/* catppuccin's snacks colours: the border FloatBorder, the title
	   FloatTitle, the prompt SnacksPickerPrompt, the selected row on
	   CursorLine (not reversed), the rest on NormalFloat */
	const Cell *ti = cell_of("Files"), *pr = cell_of("> ");
	CHECK(ti && ti->face == FACE_FLOAT_TITLE && ti[-2].face == FACE_FLOAT_BORDER && !memcmp(ti[-2].ch, "\xe2\x94\x80", 3));
	CHECK(pr && pr->face == FACE_PICK_PROMPT && pr->bg == FACE_NORMAL_FLOAT && pr[-2].face == FACE_FLOAT_BORDER);
	int sel = (int)(pr - g.c) / g.cols + 2, x0 = (int)(pr - g.c) % g.cols;
	for (int r = sel; r < sel + 2; r++)
		CHECK(g.c[r * g.cols + x0].bg == (r == sel ? FACE_CURSOR_LINE : FACE_NORMAL_FLOAT) && !(g.c[r * g.cols + x0].attr & ATTR_REV));
	/* the selected row's borders stay NormalFloat, the box's right side
	   FloatBorder too; the preview beside it on NormalFloat */
	int x1 = x0;
	while (x1 < g.cols && memcmp(g.c[sel * g.cols + x1].ch, "\xe2\x94\x82", 3)) x1++;
	CHECK(x1 + 2 < g.cols && g.c[sel * g.cols + x0 - 2].bg == FACE_NORMAL_FLOAT && g.c[sel * g.cols + x1].bg == FACE_NORMAL_FLOAT
	      && g.c[sel * g.cols + x1].face == FACE_FLOAT_BORDER && g.c[sel * g.cols + x1 + 2].bg == FACE_NORMAL_FLOAT);
	/* CursorLine follows the selection; with nothing listed no row has it */
	tools_key(&e, KEY_DOWN);
	CHECK(drawn(" Files ") && g.c[sel * g.cols + x0].bg == FACE_NORMAL_FLOAT && g.c[(sel + 1) * g.cols + x0].bg == FACE_CURSOR_LINE);
	type("zzqq");
	for (long long t0 = ms(); !drawn("No matches") && ms() - t0 < 10000; ) loop_once(100);   /* the finder's pace (until_rows) */
	CHECK(drawn("No matches"));
	for (int c = x0 - 1; c < x1; c++) CHECK(g.c[sel * g.cols + c].bg == FACE_NORMAL_FLOAT);
	tools_key(&e, KEY_ESC); tools_key(&e, KEY_ESC);
	/* Enter opens the project's a.c, not the cwd's */
	choose(PICK_FILES, "a.c", KEY_ENTER);
	CHECK(!strcmp(e.buf->full, "/tmp/hp/proj/a.c"));
	/* CTRL-V: a vertical split; CTRL-S: a split */
	int w = count_wins();
	choose(PICK_FILES, "sub/b", 22);
	CHECK(count_wins() == w + 1 && e.win->x > 0 && !e.win->y && !strcmp(e.buf->full, "/tmp/hp/proj/sub/b.c"));
	choose(PICK_FILES, "a.c", 19);
	CHECK(count_wins() == w + 2 && e.win->y > 0 && !strcmp(e.buf->full, "/tmp/hp/proj/a.c"));
	/* the projects, the current one too; one in a new frame opens its files */
	expect_set(PICK_PROJECTS, "", "/tmp/hp/proj|/tmp/hp/proj2|");
	/* proj2 has no file but the current one */
	CHECK(!core_edit_file(&e, "proj2/c.c", 0));
	expect_set(PICK_PROJECTS, "", "/tmp/hp/proj|/tmp/hp/proj2|");
	int t = count_tabs();
	choose(PICK_PROJECTS, "proj", 20);
	CHECK(count_tabs() == t + 1);
	type("b.c");
	CHECK(tools_key(&e, KEY_ENTER));
	CHECK(!strcmp(e.buf->full, "/tmp/hp/proj/sub/b.c"));
	/* Enter on a project opens its files */
	choose(PICK_PROJECTS, "proj2", KEY_ENTER);
	type("c.c");
	CHECK(tools_key(&e, KEY_ENTER));
	CHECK(!strcmp(e.buf->full, "/tmp/hp/proj2/c.c"));
	/* the nearest project, not the outermost */
	CHECK(!system("mkdir -p outer/inner && cd outer && git init -q && touch o.c && cd inner && git init -q && touch i.c"));
	CHECK(!core_edit_file(&e, "outer/inner/i.c", 0));
	expect_set(PICK_FILES, "", "i.c|");
	/* no file (the start screen, :enew): the cwd's project, with git alone
	   on PATH as in the Windows zip; a file in a merge conflict (three
	   index stages) listed once */
	CHECK(!system("mkdir -p gitbin many && ln -sf \"$(command -v git)\" gitbin/git && cd many && git init -q && git config user.name t"
	              " && git config user.email t@e && echo a > a.c && git add a.c && git commit -qm a && git checkout -qb b && echo b > a.c"
	              " && git commit -qam b && git checkout -q - && echo c > a.c && git commit -qam c && { git merge -q b >/dev/null 2>&1; true; }"));
	/* a list past one 4096-byte chunk of on_out's: a stand-in git writes
	   it at once, and the loop reads it (64 KiB a read) only after the
	   second below, so it comes in one read whatever the pipe's pace */
	CHECK(!system("mkdir -p gitlong && printf '#!%s\\nimport os\\nos.write(1, bytes().join(b\"long-name-%%d.c\\\\0\" %% i for i in range(100, 600)))\\n'"
	              " \"$(command -v python3)\" > gitlong/git && chmod +x gitlong/git"));
	char *path = strdup(getenv("PATH"));
	CHECK(path && !setenv("PATH", "/tmp/hp/gitbin", 1) && !chdir("many") && !core_edit_file(&e, "", 0));
	expect_set(PICK_FILES, "^a.c", "a.c|");
	CHECK(!setenv("PATH", "/tmp/hp/gitlong", 1) && !tools_pick(&e, PICK_FILES));
	sleep(1);
	type("599");
	char got[4096];
	until_rows(got, sizeof got, "long-name-599.c|", 0);
	CHECK(!strcmp(got, "long-name-599.c|"));
	tools_key(&e, KEY_ESC); tools_key(&e, KEY_ESC);
	/* no git, fd or rg, outside a project (the Windows zip): our own walk
	   by fd's rules, files and links, not hidden ones, not into links;
	   40,000 files take more than one of its steps.  A file made after one look
	   shows in the next (Davy, 2026-12-02) */
	CHECK(!chdir("..") && !setenv("PATH", path, 1) && !system("mkdir -p plain/sub plain/.hid plain/m && cd plain && touch a.c sub/b.c .dot .hid/x.c && ln -sf sub ln"
	                               " && cd m && seq -f f%g 0 39999 | xargs touch"));
	CHECK(!setenv("PATH", "/tmp/hp/none", 1) && !chdir("plain"));
	CHECK(!tools_pick(&e, PICK_FILES));
	type("");
	CHECK(drawn("40003/40003"));
	tools_key(&e, KEY_ESC); tools_key(&e, KEY_ESC);
	/* closed before the walk's next step: the step finds no walk */
	CHECK(!tools_pick(&e, PICK_FILES));
	tools_key(&e, KEY_ESC); tools_key(&e, KEY_ESC);
	settle();
	expect_set(PICK_FILES, "sub/", "sub/b.c|");
	FILE *nf = fopen("sub/new.c", "w");
	CHECK(nf && !fclose(nf));
	expect_set(PICK_FILES, "sub/", "sub/b.c|sub/new.c|");
	expect_set(PICK_FILES, "ln", "ln|");   /* listed, not followed */
	/* past the walk's bounds (64 folders deep, PATH_MAX long): left out,
	   not overrun (review of PR 206) */
	CHECK(!chdir("..") && !setenv("PATH", path, 1) && !system("mkdir -p deep/s && touch deep/s/z && cd deep && mkdir -p"
	      " $(printf 'd/%.0s' $(seq 70)) && touch $(printf 'd/%.0s' $(seq 70))z"));
	CHECK(!system("cd deep && python3 -c \"import os\nfor i in range(24): os.mkdir('L' * 200); os.chdir('L' * 200)\nopen('z', 'w')\""));
	CHECK(!setenv("PATH", "/tmp/hp/none", 1) && !chdir("deep") && !tools_pick(&e, PICK_FILES));
	type("");
	CHECK(drawn(" 1/1 "));
	tools_key(&e, KEY_ESC); tools_key(&e, KEY_ESC);
	CHECK(!chdir("..") && !setenv("PATH", path, 1));
	free(path);
	/* a paste in the prompt: its first line, at the cursor */
	CHECK(!tools_pick(&e, PICK_FILES));
	type("sc");
	tools_key(&e, KEY_LEFT);
	paste(&e, "ub/b.\nggdG");
	settle();
	until_rows(got, sizeof got, "proj/sub/b.c|plain/sub/b.c|", 0);
	CHECK(!strcmp(got, "proj/sub/b.c|plain/sub/b.c|"));
	tools_key(&e, KEY_ESC); tools_key(&e, KEY_ESC);
	/* SPC p p opens the projects */
	keys_input(&e, ' ', 1); keys_input(&e, 'p', 1); keys_input(&e, 'p', 0);
	CHECK(drawn(" Projects "));
	tools_key(&e, KEY_ESC); tools_key(&e, KEY_ESC);
	/* an empty picker shows no preview left from the last one */
	CHECK(!tools_pick(&e, PICK_RECENT) && drawn("int pick(void)"));
	tools_key(&e, KEY_ESC); tools_key(&e, KEY_ESC);
	CHECK(!tools_pick(&e, PICK_GREP) && !drawn("int pick(void)"));
	tools_key(&e, KEY_ESC); tools_key(&e, KEY_ESC);
}

int main(void)
{
	/* the buffer's text holds the full path, so the tree is where snacks'
	   was when it was recorded */
	const char *dir = "/tmp/hp";
	CHECK(!system("rm -rf /tmp/hp /tmp/hp-data") && !mkdir(dir, 0700) && !chdir(dir));
	/* the oracle's history (pick.lua): match.hh visited three times, then
	   READ.md once, so a deadline is now + ln(visits) / LAMBDA */
	char data[64], store[96];
	snprintf(data, sizeof data, "%s-data", dir);
	setenv("XDG_DATA_HOME", data, 1);
	snprintf(store, sizeof store, "%s/homeros", data);
	CHECK(!mkdir(data, 0700) && !mkdir(store, 0700));
	strcat(store, "/picker-frecency");
	FILE *fs = fopen(store, "w");
	double now = (double)time(NULL);
	CHECK(fs && fprintf(fs, "%.17g /tmp/hp/src/tools/match.hh\n%.17g /tmp/hp/docs/READ.md\n",
	                    now + log(3.0) / (log(2.0) / (30.0 * 24 * 3600)), now) > 0 && !fclose(fs));
	for (const char **p = tree; *p; p++) {
		char d[256];
		strcpy(d, *p);
		for (char *s = strchr(d, '/'); s; s = strchr(s + 1, '/')) { *s = 0; mkdir(d, 0700); *s = '/'; }
		FILE *f = fopen(*p, "w");
		CHECK(f);
		fputs("line one\nint pick(void) { return 1; }\nlast line\n", f);
		fclose(f);
	}
	/* pick.sh's mtimes: the recent files a day ahead */
	for (const char **p = (const char *[]){ "README.md", "src/tools/pick.c", "tests/test_pick.c", NULL }; *p; p++) {
		struct timeval tv[2] = { { (time_t)now + 86400, 0 }, { (time_t)now + 86400, 0 } };
		CHECK(!utimes(*p, tv));
	}
	/* the oracle's v:oldfiles (pick.lua), as shada.c reads them */
	char old[4096];
	snprintf(old, sizeof old, "%s", getenv("XDG_STATE_HOME"));
	mkdir(old, 0700);
	strcat(old, "/homeros");
	mkdir(old, 0700);
	strcat(old, "/oldfiles");
	fs = fopen(old, "w");
	/* and homeros' own file, which the recent source leaves out */
	CHECK(fs && fprintf(fs, "9 /tmp/hp/README.md\n8 /tmp/hp/nothere.c\n7 /tmp/hp/src/tools/pick.c\n"
	                    "6 /tmp/hp/src/core/core.c\n5 /tmp/hp/README.md\n4 /tmp/hp/tests/test_pick.c\n3 %s\n", old) > 0 && !fclose(fs));
	CHECK(!shada_read());
	CHECK(!core_open(&e, "src/core/core.c"));
	CHECK(!grid_resize(&g, 40, 140));
	e.rows = 40; e.cols = 140;
	expect_set(PICK_PROJECTS, "x", "");   /* typed into the first picker, empty: no array yet to sort */
#include "../src/tools/conform/pick-expect.inc"
	/* this session's buffers first, the last used first (b_last_used) */
	CHECK(!core_edit_file(&e, "Makefile", 0) && !core_edit_file(&e, "picker.lua", 0) && !core_edit_file(&e, "src/core/core.c", 0));
	for (Buf *b = e.bufs; b; b = b->next) b->lastused = b->path && !strcmp(b->path, "Makefile") ? 200 : 100;
	expect_src(PICK_RECENT, "", "Makefile|picker.lua|README.md|src/tools/pick.c|tests/test_pick.c|");
	projects();
	char rm[160];
	snprintf(rm, sizeof rm, "rm -rf %s %s", dir, data);
	CHECK(!system(rm));
	core_free(&e);
	grid_free(&g);
	printf("test_tools_pick: ok\n");
	return 0;
}
