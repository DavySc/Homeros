/* Lean's abbreviations (snip.c, package 19).  Replays the cases
   src/snip/conform/abbrev.py recorded from its model of VS Code's Lean
   extension (src/snip/conform/abbrev.txt): keys typed at the end of a line
   of a .lean buffer, one at a time as main.c feeds them, and after each the
   line and the cursor's byte must match; then again as typeahead (main.c's
   pending: a paste, fast typing), which must change nothing.  Then the
   underline: over the abbreviation being typed, gone once it is replaced. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "check.h"
#include "core.h"
#include "grid.h"
#include "keyname.h"
#include "snip.h"

static Editor e;

static void feed(int k, int pending) { if (e.ks.pending || !snip_key(&e, k, pending)) keys_feed(&e, k, pending); }   /* as main.c */

static void type(const char *k) { while (*k) feed(test_key(&k), 0); }

static void start_in(const char *path, const char *line)
{
	static int open;
	if (open) core_free(&e);
	memset(&e, 0, sizeof e), open = 1;
	CHECK(!core_open(&e, path));
	CHECK(!core_edit(&e, 0, 0, line, strlen(line)));
	feed('A', 0);
}

static void start(const char *line) { start_in("/tmp/homeros-abbrev.lean", line); }

/* the text of row 0's underlined cells, drawn as the core draws them */
static const char *underlined(void)
{
	static Grid g;
	static char b[64];
	size_t n = 0;
	CHECK(!grid_resize(&g, 5, 30));
	core_update(&e);
	core_draw(&e, NULL, &g);
	for (int c = 0; c < g.cols; c++)
		if (g.c[c].ul == FACE_MARKUP_UNDERLINE) memcpy(b + n, grid_text(&g.c[c]), g.c[c].len), n += g.c[c].len;
	b[n] = 0;
	return b;
}

static const char *line(void)
{
	static char b[4096];
	size_t n;
	const unsigned char *l = core_line(&e, 0, &n);
	CHECK(n < sizeof b);
	memcpy(b, l, n), b[n] = 0;
	return b;
}

/* the cases of file path, each key with pending; how many keys */
static int replay(const char *path, int pending)
{
	FILE *f = fopen(path, "r");
	CHECK(f);
	char s[8192];
	int cases = 0, keys = 0;
	while (fgets(s, sizeof s, f)) {
		s[strcspn(s, "\n")] = 0;
		if (!strncmp(s, "case\t", 5)) { start(s + 5), cases++; continue; }
		char *col = strchr(s, '\t'), *want = col ? strchr(col + 1, '\t') : NULL;
		CHECK(want);
		*col = *want = 0;
		const char *k = s;
		feed(test_key(&k), pending), keys++;
		if (strcmp(line(), want + 1) || e.win->col != strtoul(col + 1, NULL, 10)) {
			fprintf(stderr, "test_snip_abbrev: case %d (pending %d), after %s: \"%s\" col %zu, want \"%s\" col %s\n",
			        cases, pending, s, line(), e.win->col, want + 1, col + 1);
			exit(1);
		}
	}
	fclose(f);
	return keys;
}

int main(int argc, char **argv)
{
	const char *path = argc > 1 ? argv[1] : "src/snip/conform/abbrev.txt";
	int keys = replay(path, 0);
	CHECK(replay(path, 1) == keys);
	/* the underline over "\alp" (with its '\'), none once replaced */
	start("x ");
	feed('\\', 0), feed('a', 0), feed('l', 0), feed('p', 0);
	CHECK(!strcmp(underlined(), "\\alp"));
	feed(KEY_TAB, 0);
	CHECK(!strcmp(line(), "x α") && !*underlined());
	/* the cursor before the '\' replaces it at once; a deleted '\' ends
	   it; a '\' in a file that is not Lean starts none */
	start("x ");
	type("\\alp<Left><Left><Left><Left>");
	CHECK(!strcmp(line(), "x \\alp"));
	type("<Left>");
	CHECK(!strcmp(line(), "x α"));
	start("");
	type("\\<BS>ab");
	CHECK(!*underlined());
	type("<BS><BS>\\<BS><Tab>");
	CHECK(*line());   /* Tab typed, not taken to convert */
	start_in("/tmp/homeros-abbrev.sql", "");
	type("\\alpha ");
	CHECK(!strcmp(line(), "\\alpha "));
	printf("test_snip_abbrev: %d keys as VS Code's Lean extension, typed and as typeahead\n", keys);
	core_free(&e);
	return 0;
}
