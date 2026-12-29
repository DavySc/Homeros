/* The crash journal.  Layout (native byte order: it is read back on the
   machine that wrote it), every record closed by its own sum so a torn or
   unwritten tail is found and dropped:
     base: "homeros\2", u64 pathlen, path, u64 exists dev ino size,
           i64 mtime_ns, u32 state, u64 n, n bytes, u32 sum
     edit: u64 pos ndel nins, u32 state, nins bytes, u32 sum
   A later base takes the place of all before it (its magic is no edit's pos).
   A sum is str_hash, but the base's n bytes go into it as sum_text's lanes.
   "homeros\1" is an older build's: its base is summed as an edit is, a byte
   at a time, and it is still recovered and appended to.
   The base is the whole buffer, as Vim's swap file holds the whole buffer, so
   recovery needs nothing from the file, which may have changed meanwhile. */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "file.h"
#include "loop.h"
#include "state.h"
#include "str.h"

enum { SYNC_MS = 1000 };   /* DESIGN.md: fsync at most once per second */
static const char MAGIC[8] = { 'h', 'o', 'm', 'e', 'r', 'o', 's', 2 };

#ifdef _WIN32
static const char SEP[] = "/\\:";
#else
static const char SEP[] = "/";
#endif

int state_name(const char *kind, const char *abs, char *out, size_t outsz)
{
	char sub[64];
	snprintf(sub, sizeof sub, "/%s/", kind);
	file_stdpath(out, outsz, 1, sub);
	size_t k = strlen(out);
	if (k + strlen(abs) + 1 >= outsz) { errno = ENAMETOOLONG; return -1; }
	strcpy(out + k, abs);
	for (char *c = out + k; *(c += strcspn(c, SEP)); ) *c = '%';
	return 0;
}

struct Journal {
	int fd;
	int based;          /* the base is written (since open or journal_saved), and no record missing since */
	size_t len;         /* of the whole records; what follows is a failed write's */
	size_t durable;     /* of len, what the last sync that worked covers */
	int dirty;          /* appended since the last sync, from first_ms on */
	int dir_synced;     /* the journal's own directory entry is durable */
	long long first_ms;
	char name[PATH_MAX], file[PATH_MAX];
};


int file_same(const FileId *a, const FileId *b)
{
	return a->exists == b->exists && (!a->exists || (a->dev == b->dev && a->ino == b->ino
	       && a->size == b->size && a->mtime_ns == b->mtime_ns));
}

typedef struct iovec Piece;   /* iov_base, iov_len */
#define PIECE(p, n) { (void *)(p), (n) }

static uint32_t sums(uint32_t h, const Piece *v, int k)
{
	for (int i = 0; i < k; i++) h = str_hash(h, v[i].iov_base, v[i].iov_len);
	return h;
}

/* The base's text, summed 32 bytes at a time: str_hash takes a multiply a
   byte, each waiting for the one before, two thirds of the first edit's time
   in a 100 MB file.  XXH64's round in its four lanes (xxHash, Yann Collet);
   the lanes themselves go into the sum after it, so any change in one word
   shows in its lane.  Only the last call's n may not be a multiple of 32: its
   rest counts as filled up with zeros, the length being in the head. */
static void sum_text(uint64_t h[4], const char *p, size_t n)
{
	for (size_t i = 0; i < n; i += 32) {
		uint64_t w[4] = { 0 };
		memcpy(w, p + i, n - i < 32 ? n - i : 32);
		for (int l = 0; l < 4; l++) {
			uint64_t x = h[l] + w[l] * 0xC2B2AE3D27D4EB4FULL;
			h[l] = (x << 31 | x >> 33) * 0x9E3779B185EBCA87ULL;
		}
	}
}

/* Appends one record with one writev.  A failed write may leave part of it:
   nothing follows it, since the next change cuts it off and writes a new base
   (journal_base), and replay drops it should we crash first. */
static int append(Journal *j, Piece *v, int k)
{
	for (int i = 0; i < k;) {
		ssize_t w = writev(j->fd, v + i, k - i);
		if (w < 0 && errno == EINTR) continue;
		if (w < 0) return -1;
		j->len += (size_t)w;
		for (; i < k && (size_t)w >= v[i].iov_len; i++) w -= (ssize_t)v[i].iov_len;
		if (i < k) { v[i].iov_base = (char *)v[i].iov_base + w; v[i].iov_len -= (size_t)w; }
	}
	if (!j->dirty) { j->dirty = 1; j->first_ms = loop_now() / 1000000; }
	return 0;
}

typedef struct { const char *p; size_t n; int ok; } Rd;
static void take(Rd *r, void *out, size_t n)
{
	if (!r->ok || r->n < n) { r->ok = 0; return; }
	memcpy(out, r->p, n);
	r->p += n; r->n -= n;
}

/* A base at *r into *t, in place of the text there; an empty file takes the
   base's own.  1 done, 0 not whole, -1 out of memory, or another file's
   or a newer build's (EEXIST). */
static int replay_base(Rd *r, char *file, Text **t, unsigned *state, FileId *id)
{
	const char *b = r->p;
	char m[8] = { 0 };   /* an empty journal is read no further */
	uint64_t pl, f[4], len, h[4] = { 0 };
	int64_t mt;
	uint32_t st, s;
	take(r, m, 8);
	take(r, &pl, 8);
	/* a newer build's: not ours to read, nor to cut off or remove */
	errno = EEXIST;
	if (r->ok && !memcmp(m, MAGIC, 7) && m[7] > MAGIC[7]) return -1;
	int old = m[7] == 1;
	if (!r->ok || memcmp(m, MAGIC, (size_t)(8 - old)) || pl > r->n) return 0;
	const char *p = r->p;
	r->p += pl; r->n -= (size_t)pl;
	take(r, f, sizeof f);
	take(r, &mt, 8);
	take(r, &st, 4);
	take(r, &len, 8);
	if (!r->ok || len > r->n) return 0;
	const char *base = r->p;
	r->p += len; r->n -= (size_t)len;
	take(r, &s, 4);
	if (!r->ok) return 0;
	if (!old) sum_text(h, base, (size_t)len);
	uint32_t want = str_hash(STR_HASH0, b, (size_t)((old ? r->p - 4 : base) - b));
	if (s != (old ? want : str_hash(want, h, sizeof h))) return 0;
	if (!*file && pl < PATH_MAX) memcpy(file, p, pl), file[pl] = 0;
	errno = EEXIST;
	if (pl != strlen(file) || memcmp(p, file, pl)) return -1;
	text_free(*t);
	if (!(*t = text_new(base, (size_t)len))) return -1;
	*id = (FileId){ (int)f[0], f[1], f[2], f[3], mt };
	*state = st;
	return 1;
}

/* Replays the journal in b into *t (NULL: no whole base); *end is the length
   of the whole records that apply.  0 ok, -1 as replay_base: the journal is
   then left untouched. */
static int replay(const char *b, size_t n, char *file, Text **t, unsigned *state,
                  FileId *id, size_t *end)
{
	Rd r = { b, n, 1 };
	for (;; *end = (size_t)(r.p - b)) {
		if (!*t || (r.n >= 8 && !memcmp(r.p, MAGIC, 7))) {
			int k = replay_base(&r, file, t, state, id);
			if (k <= 0) return k;
			continue;
		}
		const char *at = r.p;
		uint64_t e[3];
		uint32_t st, s;
		take(&r, e, sizeof e);
		take(&r, &st, 4);
		if (!r.ok || e[2] > r.n) return 0;
		const char *ins = r.p;
		r.p += e[2]; r.n -= (size_t)e[2];
		take(&r, &s, 4);
		if (!r.ok || s != str_hash(STR_HASH0, at, (size_t)(r.p - 4 - at))) return 0;
		/* a whole record that does not apply ends the journal like a torn
		   one: only a bug writes it, and refusing it would keep the file
		   without a journal for good */
		if (e[0] > text_len(*t) || e[1] > text_len(*t) - e[0]) return 0;
		if (text_delete(*t, (size_t)e[0], (size_t)e[1]) || text_insert(*t, (size_t)e[0], ins, (size_t)e[2])) return -1;
		*state = st;
	}
}

/* TRY: the lock is ours or another editor's.  WAIT: a lock that goes within
   TRIES ms was only another's look.  LOOK: read, not ours to write; no lock is
   held meanwhile, so that no editor is refused its own journal for it */
enum how { LOOK, TRY, WAIT };
enum { TRIES = 20 };

/* the journal kept under name, of file ("": whichever its base names) */
static int open_as(const char *kind, const char *name, const char *file, enum how how, Journal **jp, Text **t, unsigned *state, FileId *id)
{
	Journal *j = calloc(1, sizeof *j);
	long long size;
	int l, tries = how == WAIT ? TRIES : 0;
	*jp = NULL; *t = NULL;
	if (!j) goto fail;
	strcpy(j->file, file);
	for (;;) {
		j->fd = state_open(kind, name, j->name, sizeof j->name, how == LOOK ? O_RDONLY : O_RDWR | O_CREAT | O_APPEND);
		if (j->fd < 0) goto fail;
		if (!(l = state_lock(j->fd, j->name, &size, how == LOOK))) break;
		if (l < 0 && (errno != EWOULDBLOCK || !tries--)) goto fail_fd;
		close(j->fd);
		if (l < 0) usleep(1000);
	}
	/* just opened, so the read starts at 0 */
	char *buf = malloc((size_t)size + 1);
	size_t got = 0, k = 1;
	/* a read gives at most 2 GiB */
	while (buf && k && (k = file_read(j->fd, buf + got, (size_t)size - got)) != (size_t)-1) got += k;
	/* two paths can share a name ('%' in a path); leave the other's alone */
	if (!buf || k || replay(buf, got, j->file, t, state, id, &j->len)) { free(buf); goto fail_fd; }
	free(buf);
	*jp = j;
	if (how == LOOK) return *t != NULL;
	/* a torn tail goes before anything is appended; one that stays makes the
	   next change write a base, which tries again */
	j->based = !ftruncate(j->fd, (off_t)j->len) && *t;
	/* what a crash left is all there is of it: a refused sync later must not
	   cut it off (Journal.tla "safe") */
	if (*t && !fdatasync(j->fd)) j->durable = j->len;
	return *t != NULL;
fail_fd:
	{ int e = errno; text_free(*t); *t = NULL; close(j->fd); errno = e; }
fail:
	{ int e = errno; free(j); errno = e; }
	return -1;
}

int journal_open(const char *path, Journal **j, Text **t, unsigned *state, FileId *id)
{
	char file[PATH_MAX];
	return file_real(path, file) ? -1 : open_as(JOURNAL_TEXT, file, file, WAIT, j, t, state, id);
}

int journal_nr(const Journal *j) { return atoi(j->file); }   /* a path starts with no digit */

void journal_leave(Journal *j)
{
	close(j->fd);
	free(j);
}

int journal_nameless(const char *kind, int n, Journal **j, Text **t, unsigned *state, FileId *id)
{
	char nr[16];
	for (int i = n ? n : 1;; i++) {
		snprintf(nr, sizeof nr, "%d", i);
		int r = open_as(kind, nr, nr, n ? WAIT : TRY, j, t, state, id);
		if (n || !r || (r < 0 && errno != EWOULDBLOCK && errno != EEXIST)) return r;
		if (r == 1) journal_leave(*j), text_free(*t), *j = NULL, *t = NULL;   /* a crash's: not ours to write over */
	}
}

typedef struct { const char *kind; void (*fn)(void *ctx, const char *path, int n); void *ctx; int n; } Left;

static void left(void *ctx, const char *name)
{
	Left *l = ctx;
	Journal *j;
	Text *t;
	unsigned st;
	FileId id;
	char path[PATH_MAX];
	int r = open_as(l->kind, name, "", LOOK, &j, &t, &st, &id);
	if (!r) {   /* no text in it: nobody misses it */
		journal_leave(j);
		if (!(r = open_as(l->kind, name, "", TRY, &j, &t, &st, &id))) journal_close(j);
	}
	if (r != 1) return;
	strcpy(path, j->file);
	int n = journal_nr(j);
	text_free(t);
	journal_leave(j);
	l->n++;
	if (l->fn) l->fn(l->ctx, n ? NULL : path, n);
}

int journal_left(const char *kind, void (*fn)(void *ctx, const char *path, int n), void *ctx)
{
	Left l = { kind, fn, ctx, 0 };
	state_each(kind, left, &l);
	return l.n;
}

int journal_base(Journal *j, const Text *t, unsigned state, const FileId *id)
{
	if (j->based) return 0;
	uint64_t pl = strlen(j->file), f[4] = { (uint64_t)id->exists, id->dev, id->ino, id->size };
	int64_t mt = id->mtime_ns;
	uint32_t st = state;
	uint64_t n = text_len(t);
	Piece head[] = { PIECE(MAGIC, 8), PIECE(&pl, 8), PIECE(j->file, pl), PIECE(f, sizeof f),
	                 PIECE(&mt, 8), PIECE(&st, 4), PIECE(&n, 8) };
	uint32_t s = sums(STR_HASH0, head, 7);   /* first: append moves the pieces on when a write stops short */
	uint64_t h[4] = { 0 };
	char b[1 << 16];
	size_t len = j->len;
	/* after what is there, not over it: until this base is whole, that is all a
	   crash could give back (Journal.tla) */
	if (ftruncate(j->fd, (off_t)len)) return -1;
	if (append(j, head, 7)) goto fail;
	for (size_t pos = 0; pos < n;) {
		size_t k = text_read(t, pos, b, n - pos < sizeof b ? n - pos : sizeof b);
		Piece v = PIECE(b, k);
		sum_text(h, b, k);
		if (append(j, &v, 1)) goto fail;
		pos += k;
	}
	s = str_hash(s, h, sizeof h);
	Piece v = PIECE(&s, 4);
	if (append(j, &v, 1)) goto fail;
	j->based = 1;
	return 0;
fail:
	/* a torn base is no base; the core has said E297 */
	j->len = len;
	if (ftruncate(j->fd, (off_t)len)) {}   /* the room it took */
	return -1;
}

int journal_edit(Journal *j, size_t pos, size_t ndel, const char *ins, size_t nins, unsigned state)
{
	uint64_t e[3] = { pos, ndel, nins };
	uint32_t st = state, h;
	/* no base (or a hole since it): a record now would replay onto the
	   wrong text, so it waits for journal_base */
	if (!j->based) { errno = EINVAL; return -1; }
	Piece v[] = { PIECE(e, sizeof e), PIECE(&st, 4), PIECE(ins, nins), PIECE(&h, 4) };
	h = sums(STR_HASH0, v, 3);
	size_t len = j->len;
	if (!append(j, v, 4)) return 0;
	/* the change is not in the journal, so later ones would replay onto the
	   wrong text: the next change writes a new base instead */
	j->len = len;
	j->based = 0;
	return -1;
}

void journal_saved(Journal *j)
{
	/* not synced: should a crash bring the old journal back, it recovers
	   exactly the text just saved, which the core sees equals the file */
	if (ftruncate(j->fd, 0)) {}
	j->len = j->durable = 0;
	j->based = 0;
}

int journal_due(const Journal *j)
{
	if (!j->dirty) return -1;
	long long d = j->first_ms + SYNC_MS - loop_now() / 1000000;
	return d < 0 ? 0 : (int)d;
}

int journal_sync(Journal *j)
{
	if (!j->dirty) return 0;
	int r = fdatasync(j->fd);
	/* the name, once, or a power loss can lose the whole file */
	if (!j->dir_synced) j->dir_synced = !state_sync_dir(j->name);
	j->dirty = 0;
	/* the kernel may have dropped what it could not write and call the next
	   sync good (fsync(2)): the next change cuts that off and writes a base */
	if (r) j->len = j->durable, j->based = 0;
	else j->durable = j->len;
	return r;
}

void journal_close(Journal *j)
{
	if (!j) return;
	state_close(j->fd, j->name);   /* removes the name before closing: the lock covers the removal */
	free(j);
}
