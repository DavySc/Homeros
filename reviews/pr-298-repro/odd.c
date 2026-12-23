/* Review of PR 298: file_text against file_load + file_eol + text_new on odd
   files, under short reads, EINTR, read errors, failed allocations and an
   outside writer between reads.
   gcc -std=c17 -D_DEFAULT_SOURCE -Iinclude -Isrc/file -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all \
     -Wl,--wrap=malloc,--wrap=calloc,--wrap=realloc \
     -o /tmp/odd reviews/pr-298-repro/odd.c src/file/{eol,file,load,state,journal}.c src/text/text.c
   /tmp/odd [seed] [files] */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <stdint.h>
#include "file.h"

/* the journal's needs, unused here */
uint32_t str_hash(uint32_t h, const void *p, size_t n) { (void)p; (void)n; return h; }
long long loop_now(void) { return 0; }

static unsigned long long s = 1;
static unsigned rnd(unsigned n) { s = s * 6364136223846793005ull + 1442695040888963407ull; return (unsigned)(s >> 33) % n; }

/* ---- interposed ---- */
static int shorts, eintr_every, fail_read_at, reads, write_at;
static void (*writer)(void);
static long fail_alloc_at, allocs;
static int in_load;
ssize_t read(int fd, void *b, size_t n)
{
	if (!in_load) return syscall(SYS_read, fd, b, n);
	reads++;
	if (reads == write_at && writer) { in_load = 0; writer(); in_load = 1; }
	if (reads == fail_read_at) { errno = EIO; return -1; }
	if (eintr_every && rnd((unsigned)eintr_every) == 0) { errno = EINTR; return -1; }
	if (shorts && n > 1) n = shorts == 1 ? 1 + rnd(n > 70000 ? 70000 : (unsigned)n) : 1 + rnd(3);
	return syscall(SYS_read, fd, b, n);
}
void *__real_malloc(size_t); void *__real_calloc(size_t, size_t); void *__real_realloc(void *, size_t);
static int nope(void) { return in_load && ++allocs == fail_alloc_at; }
void *__wrap_malloc(size_t n) { return nope() ? NULL : __real_malloc(n); }
void *__wrap_calloc(size_t a, size_t b) { return nope() ? NULL : __real_calloc(a, b); }
void *__wrap_realloc(void *p, size_t n) { return nope() ? NULL : __real_realloc(p, n); }

#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s (seed %llu file %d len %zu)\n", __FILE__, __LINE__, #c, seed0, filei, len); fails++; } } while (0)
static unsigned long long seed0;
static int filei, fails;
static size_t len;
enum { BLOCK = 1 << 16, MAX = 4 * BLOCK + 64 };
static char a[MAX], got[MAX + 1], path[] = "/tmp/pr298-odd-XXXXXX";

static void put(const char *d, size_t n)
{
	int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (fd < 0 || write(fd, d, n) != (ssize_t)n) abort();
	close(fd);
}

/* odd bytes: line ends in every mix, NULs, invalid and cut UTF-8, long runs
   of CR, and all of it again around each block edge */
static void gen(void)
{
	static const char *const bits[] = { "\n", "\r\n", "\r", "\r\r\n", "\n\r", "x", "", "\xff", "\xc3", "\xe2\x82\xac", "\xf0\x9f\x98\x80", "\xed\xa0\x80", "\xc0\xaf", "\xe2\x82", "abc def" };
	static const size_t bl[] = { 1, 2, 1, 3, 2, 1, 1, 1, 1, 3, 4, 3, 2, 2, 7 };
	int kind = (int)rnd(8);   /* 0 all kinds, 1 dos mostly, 2 unix, 3 no line end, 4 dos then one LF, 5 CR runs, 6 tiny, 7 dos with multibyte */
	len = kind == 6 ? rnd(12) : rnd(4) * BLOCK + (rnd(3) ? rnd(40) : BLOCK - 20 + rnd(40));
	if (kind == 6 && !rnd(3)) len = 0;
	size_t p = 0;
	while (p < len) {
		unsigned b;
		switch (kind) {
		case 1: b = rnd(40) ? (rnd(6) ? 14 : 1) : rnd(15); break;
		case 2: b = rnd(6) ? 14 : rnd(4) ? 0 : 2; break;
		case 3: b = rnd(5) ? 14 : 2 + 5 * rnd(2) ; break;
		case 4: b = rnd(6) ? 14 : 1; break;
		case 5: b = rnd(3) ? 2 : rnd(3) ? 1 : 5; break;
		case 7: b = rnd(3) ? 9 + rnd(2) : 1; break;
		default: b = rnd(15);
		}
		size_t k = bl[b];
		if (p + k > len) k = len - p;
		memcpy(a + p, bits[b], k);
		p += k;
	}
	/* the edges: anything */
	for (size_t e = BLOCK; e <= len + 6 && rnd(4); e += BLOCK)
		for (size_t q = e - 6; q < e + 6 && q < len; q++) a[q] = "x\r\r\n\n\0\xff\r"[rnd(8)];
	if (kind == 1 || kind == 7) for (size_t e = BLOCK; e < len; e += BLOCK) if (rnd(2)) memcpy(a + e - 1 - rnd(2), "\r\n", 2);
	if (kind == 4 && len > 3) { size_t q = rnd(3) ? len - 1 - rnd(3) : rnd((unsigned)len); a[q] = '\n'; if (q) a[q - 1] = 'y'; }
}

static int same_text(Text *t, const char *d, size_t n, Text *ref)
{
	if (text_len(t) != n || text_read(t, 0, got, n + 1) != n || memcmp(got, d, n)) return 0;
	if (text_lines(t) != text_lines(ref)) return 0;
	for (int i = 0; i < 50; i++) {
		size_t l = rnd((unsigned)text_lines(ref) + 2), q = rnd((unsigned)n + 2);
		if (text_line_start(t, l) != text_line_start(ref, l) || text_line_of(t, q) != text_line_of(ref, q)) return 0;
	}
	/* chunks cover it */
	for (size_t q = 0, k; q < n; q += k) { const char *c = text_chunk(t, q, &k); if (!c || !k || q + k > n || memcmp(c, d + q, k)) return 0; }
	return 1;
}

static char alt[MAX];
static size_t altn;
static int wrote;
static void rewrite(void) { put(alt, altn); wrote = 1; }

int main(int argc, char **argv)
{
	seed0 = argc > 1 ? strtoull(argv[1], 0, 10) : 1;
	int N = argc > 2 ? atoi(argv[2]) : 300, ndos = 0, nmixed = 0, nfailalloc = 0, nfailread = 0, nwr = 0;
	s = seed0;
	close(mkstemp(path));
	for (filei = 0; filei < N; filei++) {
		gen();
		put(a, len);
		char *d;
		size_t n, m;
		FileId x, y;
		int f, g;
		CHECK(!file_load(path, &d, &n, &x) && n == len && !memcmp(d, a, len));
		f = file_eol(d, &n);
		Text *ref = text_new(d, n);
		ndos += f;
		/* whole reads, short reads of two kinds, with EINTR */
		for (int mode = 0; mode < 4; mode++) {
			if (mode == 2 && len > 3000) continue;   /* 1 to 3 bytes a read: small files only */
			shorts = mode < 3 ? mode : 1; eintr_every = mode == 3 ? 3 : 0;
			in_load = 1; reads = 0;
			Text *t = file_text(path, &g, &m, &y);
			in_load = 0;
			CHECK(t && m == len && g == f && same_text(t, d, n, ref));
			CHECK(x.exists == y.exists && x.ino == y.ino && x.size == y.size && x.mtime_ns == y.mtime_ns);
			text_free(t);
		}
		shorts = eintr_every = 0;
		in_load = 1; reads = 0;
		Text *t0 = file_text(path, &g, &m, &y);
		int nreads = reads; long nallocs;
		in_load = 0;
		text_free(t0);
		if (nreads > (int)(len / BLOCK) + 2) nmixed++;
		/* a read that fails: NULL, the id zero, nothing leaked (ASan) */
		if (filei % 4 == 0) for (int k = 1; k <= nreads; k++) {
			FileId z; memset(&z, 1, sizeof z);
			in_load = 1; reads = 0; fail_read_at = k;
			Text *t = file_text(path, &g, &m, &z);
			in_load = 0; fail_read_at = 0;
			CHECK(!t && !z.exists && !z.size && !z.ino);
			nfailread++;
		}
		/* an allocation that fails: NULL or the whole text */
		in_load = 1; allocs = 0; fail_alloc_at = 0;
		t0 = file_text(path, &g, &m, &y);
		in_load = 0; nallocs = allocs; text_free(t0);
		if (filei % 4 == 1) for (long k = 1; k <= nallocs; k += 1 + (nallocs > 200 ? rnd(7) : 0)) {
			in_load = 1; allocs = 0; fail_alloc_at = k;
			Text *t = file_text(path, &g, &m, &y);
			in_load = 0; fail_alloc_at = 0;
			CHECK(!t || (g == f && same_text(t, d, n, ref)));
			text_free(t);
			nfailalloc++;
		}
		/* an outside writer before read k: the text is the old file's, the new
		   one's, or the id no longer matches the file (so a save refuses) */
		if (filei % 4 >= 2) {
			memcpy(alt, a, len); altn = len;
			switch (rnd(4)) {
			case 0: altn = rnd((unsigned)len + 1); break;                              /* cut */
			case 1: if (len) alt[rnd((unsigned)len)] = '\n'; break;                    /* a lone LF somewhere */
			case 2: for (size_t q = 1; q < altn; q++) if (alt[q] == '\n' && alt[q - 1] != '\r') alt[q] = 'z'; break;   /* now dos */
			default: altn = len + rnd(64); if (altn > MAX) altn = len; memset(alt + len, '\n', altn - len);
			}
			for (int k = 1; k <= nreads + 1; k++) {
				put(a, len);
				/* an old file: the writer's time differs whatever the clock's step */
				utimensat(AT_FDCWD, path, (struct timespec[2]){ { 1000000000, 0 }, { 1000000000, 0 } }, 0);
				FileId z, now;
				in_load = 1; reads = 0; write_at = k; writer = rewrite; wrote = 0;
				Text *t = file_text(path, &g, &m, &z);
				in_load = 0; write_at = 0;
				CHECK(t != NULL);
				if (!t) continue;
				size_t tn = text_len(t);
				CHECK(text_read(t, 0, got, tn) == tn);
				/* what the text would save as */
				static char out[2 * MAX];
				size_t on = 0;
				for (size_t q = 0; q < tn; q++) { if (g && got[q] == '\n') out[on++] = '\r'; out[on++] = got[q]; }
				int is_old = on == len && !memcmp(out, a, len), is_new = on == altn && !memcmp(out, alt, altn);
				CHECK(!file_id(path, &now));
				int same = z.exists == now.exists && z.ino == now.ino && z.size == now.size && z.mtime_ns == now.mtime_ns;
				/* the new file's bytes under the new file's id is fine; anything else must show as changed */
				if (!wrote) { CHECK(is_old && same); text_free(t); continue; }
				if (!(is_new || !same)) printf("  writer before read %d of %d, text %zu bytes dos %d, old %d\n", k, nreads, tn, g, is_old);
				CHECK(is_new || !same);
				text_free(t);
				nwr++;
			}
		}
		text_free(ref);
		free(d);
	}
	unlink(path);
	printf("%d files (%d dos, %d read twice): %d failed reads, %d failed allocations, %d outside writes; %d failures\n", N, ndos, nmixed, nfailread, nfailalloc, nwr, fails);
	return fails != 0;
}
