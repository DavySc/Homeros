/* requirements (design/FEATURES.md): F5.7 */
/* BQN's backslash keymap (snip.c's BQN table on the abbreviations of
   Lean's): replays what tests/test_bqn_keys.lua recorded from Neovim with
   BQN's own ftplugin, keys typed after A in a .bqn buffer, then Esc; the
   line and the cursor's byte must be Neovim's.  Then as typeahead (a
   paste, fast typing), which must change nothing. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "check.h"
#include "core.h"
#include "keyname.h"
#include "snip.h"

static Editor e;

static void feed(int k, int pending) { if (e.ks.pending || !snip_key(&e, k, pending)) keys_feed(&e, k, pending); }   /* as main.c */

static size_t unhex(const char *h, char *b)
{
	size_t n = 0;
	for (unsigned c; h[0] && h[1] && sscanf(h, "%2x", &c) == 1; h += 2) b[n++] = (char)c;
	return n;
}

static int replay(const char *path, int pending)
{
	FILE *f = fopen(path, "r");
	CHECK(f);
	static char s[8192], t[4096], want[4096], K[8192]; int bad = 0;
	int cases = 0;
	while (fgets(s, sizeof s, f)) {
		s[strcspn(s, "\n")] = 0;
		if (s[0] == 'T') {
			/* the line from a file, as Neovim reads it: one core_edit put
			   would be a change, and a '\\' changed in starts one */
			size_t n = unhex(s + 2, t);
			FILE *o = fopen("k.bqn", "w");
			CHECK(o && fwrite(t, 1, n, o) == n && fputs("\nsecond\n", o) >= 0 && !fclose(o));
			core_free(&e), memset(&e, 0, sizeof e);
			CHECK(!core_open(&e, "k.bqn"));
			feed('A', 0);
		} else if (s[0] == 'K') { strcpy(K, s);
			for (char *k = strtok(s + 2, " "); k; k = strtok(NULL, " ")) {
				const char *p = k;
				feed(test_key(&p), pending);
			}
			feed(KEY_ESC, 0);
		} else if (s[0] == 'R') {
			char *h = strchr(s + 2, ' ');
			size_t col = strtoul(s + 2, NULL, 10), n = h ? unhex(h + 1, want) : 0, ln;
			static char all[8192]; ln = 0; for (size_t i = 0; i < core_lines(&e); i++) { size_t q; const unsigned char *x = core_line(&e, i, &q); if (i) all[ln++] = '$'; memcpy(all + ln, x, q); ln += q; } const char *l = all;
			if (ln != n || memcmp(l, want, n) || e.win->col != col) {
				if (bad++ < 400) fprintf(stderr, "DIFF case %d (pending %d) [%s]: \"%.*s\" col %zu, Neovim \"%.*s\" col %zu\n",
				        cases, pending, K, (int)ln, l, e.win->col, (int)n, want, col);
			}
			else if (getenv("SHOW")) fprintf(stderr, "same [%s]: \"%.*s\" col %zu\n", K, (int)ln, l, e.win->col);
			cases++;
		}
	}
	fclose(f);
	fprintf(stderr, "%d of %d differ (pending %d)\n", bad, cases, pending);
	return cases;
}

int main(int argc, char **argv)
{
	char path[4096], dir[] = "/tmp/bqnkeysXXXXXX";
	CHECK(realpath(argc > 1 ? argv[1] : "tests/test_bqn_keys.txt", path) && mkdtemp(dir) && !chdir(dir));
	int n = replay(path, 0);
	CHECK(n && replay(path, 1) == n);
	printf("test_bqn_keys: %d cases typed as Neovim types them, twice\n", n);
	return 0;
}
