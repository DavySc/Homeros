/* review of PR 299: one journal call per run, so a journal written by one
   build can be read by another.
     drv write FILE TEXTFILE NEDITS SEED   base + NEDITS random edits, then _exit (a crash);
                                           prints the expected text to FILE.want
     drv read  FILE OUT                    journal_open: prints r, state, len; writes the text to OUT, then _exit
     drv more  FILE WANT NEDITS SEED       journal_open, NEDITS more edits appended, expected text to WANT
     drv time  TEXTFILE                    ms of journal_base + one journal_edit (the first edit) */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "file.h"
static unsigned long long rs;
static unsigned rnd(unsigned n) { rs = rs * 6364136223846793005ULL + 1442695040888963407ULL; return (unsigned)(rs >> 33) % n; }
static char *slurp(const char *f, size_t *n)
{
	FILE *F = fopen(f, "rb"); if (!F) { perror(f); exit(2); }
	fseek(F, 0, SEEK_END); *n = (size_t)ftell(F); rewind(F);
	char *b = malloc(*n + 1); if (fread(b, 1, *n, F) != *n) exit(2); fclose(F); return b;
}
static void dump(const Text *t, const char *f)
{
	size_t n = text_len(t); char *b = malloc(n + 1);
	if (text_read(t, 0, b, n) != n) exit(2);
	FILE *F = fopen(f, "wb"); if (fwrite(b, 1, n, F) != n) exit(2); fclose(F); free(b);
}
static void edits(Journal *j, Text *t, int k)
{
	for (int i = 0; i < k; i++) {
		size_t len = text_len(t), pos = rnd((unsigned)len + 1), del = rnd(2) ? rnd((unsigned)(len - pos < 40 ? len - pos + 1 : 40)) : 0;
		char s[64]; size_t ins = rnd(64);
		for (size_t q = 0; q < ins; q++) s[q] = (char)(rnd(5) ? 'a' + rnd(26) : rnd(256));
		if (text_delete(t, pos, del) || text_insert(t, pos, s, ins)) exit(3);
		if (journal_edit(j, pos, del, s, ins, (unsigned)i & 3)) exit(4);
	}
}
int main(int c, char **v)
{
	Journal *j; Text *t = NULL; unsigned st = 0; FileId id = { 1, 2, 3, 4, 5 };
	if (c < 3) return 2;
	if (!strcmp(v[1], "write")) {
		size_t n; char *b = slurp(v[3], &n), w[4096];
		rs = strtoull(v[5], 0, 10);
		int r = journal_open(v[2], &j, &t, &st, &id);
		if (r) { fprintf(stderr, "open %d\n", r); return 5; }
		t = text_new(b, n);
		/* some edits before the base, so the rope has many leaves of odd sizes */
		for (int i = 0; i < 50; i++) { size_t p = rnd((unsigned)text_len(t) + 1); text_insert(t, p, "xyzzy", rnd(6)); }
		if (journal_base(j, t, 9, &id)) return 6;
		edits(j, t, atoi(v[4]));
		snprintf(w, sizeof w, "%s.want", v[2]); dump(t, w);
		_exit(0);
	}
	if (!strcmp(v[1], "read") || !strcmp(v[1], "more")) {
		int r = journal_open(v[2], &j, &t, &st, &id);
		printf("r=%d state=%u len=%zu ino=%llu\n", r, st, t ? text_len(t) : 0, (unsigned long long)id.ino);
		if (r == 1 && v[1][0] == 'r') dump(t, v[3]);
		if (r == 1 && v[1][0] == 'm') { rs = strtoull(v[5], 0, 10); edits(j, t, atoi(v[4])); dump(t, v[3]); }
		fflush(stdout);
		_exit(r == 1 ? 0 : 1);
	}
	if (!strcmp(v[1], "time")) {
		size_t n; char *b = slurp(v[2], &n);
		char f[] = "/tmp/rvtime.txt";
		if (journal_open(f, &j, &t, &st, &id)) return 5;
		t = text_new(b, n);
		struct timespec a, z;
		clock_gettime(CLOCK_MONOTONIC, &a);
		if (journal_base(j, t, 1, &id) || journal_edit(j, 0, 0, "x", 1, 1)) return 6;
		clock_gettime(CLOCK_MONOTONIC, &z);
		printf("%.3f\n", (double)(z.tv_sec - a.tv_sec) * 1e3 + (double)(z.tv_nsec - a.tv_nsec) / 1e6);
		journal_close(j);
		return 0;
	}
	return 2;
}
