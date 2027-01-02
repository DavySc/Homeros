/* An allocation that fails inside an edit or an undo leaves nothing half
   done (NoMemory.tla): the text is as it was, no follower has heard of the
   change, so a kill afterwards recovers the text that was on screen, and the
   next u undoes the right change. */
#include <errno.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include "check.h"
#include "core.h"
#include "file.h"

#ifdef __SANITIZE_ADDRESS__
#define REAL __interceptor_malloc
#else
#define REAL __libc_malloc   /* make mcdc's build */
#endif
void *REAL(size_t n);
static long left = -1;   /* mallocs until the one that fails, -1: none does */
void *malloc(size_t n)
{
	if (left >= 0 && !left--) { errno = ENOMEM; return NULL; }
	return REAL(n);
}

static Editor e;
static char big[600001];

static int is(const Text *t, const char *s)
{
	char b[64];
	size_t n = text_len(t);
	return n == strlen(s) && text_read(t, 0, b, sizeof b) == n && !memcmp(b, s, n);
}

int main(void)
{
	char dir[] = "/tmp/homeros-nomem-XXXXXX", path[64];
	CHECK(mkdtemp(dir) && !setenv("XDG_STATE_HOME", dir, 1));
	snprintf(path, sizeof path, "%s/a.c", dir);
	FILE *f = fopen(path, "w");
	CHECK(f && fputs("int x;\n", f) >= 0 && !fclose(f));
	memset(big, 'z', sizeof big - 1);
	int failed = 0;
	for (long k = 0;; k++) {   /* the k-th malloc of the edit fails, until none does */
		int st;
		pid_t p = fork();
		if (!p) {
			CHECK(!core_open(&e, path) && !core_edit(&e, 0, 0, "ab ", 3));
			undo_close(e.buf->undo);
			left = k;
			int r = core_edit(&e, 0, 2, big, sizeof big - 1);
			int spare = left >= 0;
			left = -1;
			CHECK(!r || is(e.buf->text, "ab int x;\n"));
			if (e.buf->journal) journal_sync(e.buf->journal);
			_exit(!r ? spare ? 3 : 4 : 5);   /* no clean exit: the journal stays */
		}
		CHECK(p > 0 && waitpid(p, &st, 0) == p && WIFEXITED(st) && WEXITSTATUS(st) >= 3);
		Journal *j;
		Text *t;
		unsigned s;
		FileId id;
		CHECK(journal_open(path, &j, &t, &s, &id) == 1);
		failed += WEXITSTATUS(st) == 5;
		CHECK(WEXITSTATUS(st) == 5 ? is(t, "ab int x;\n") : text_len(t) == sizeof big - 1 + 8);
		text_free(t);
		journal_close(j);
		if (WEXITSTATUS(st) == 3) break;
	}
	CHECK(failed > 2);

	/* a start that puts a crash's text on top of the file's: refused, or the
	   text is there and u gives the file's; the journal is kept throughout */
	int refused = 0;
	snprintf(path, sizeof path, "%s/a.txt", dir);
	CHECK((f = fopen(path, "w")) && fputs("int x;\n", f) >= 0 && !fclose(f));
	for (int in = 0; in < 2; in++) {
		pid_t p = fork();
		if (!p) { CHECK(!core_open(&e, path) && !core_edit(&e, 0, 0, "ab ", 3)); _exit(0); }
		CHECK(waitpid(p, NULL, 0) == p);
		for (long k = 0, spare = 0; !spare; k++) {
			int st;
			if (!(p = fork())) {
				if (in) CHECK(!core_open(&e, NULL));   /* or :e in the empty buffer, which then stays */
				left = k;
				int r = in ? core_edit_file(&e, path, 0) : core_open(&e, path);
				spare = left >= 0;
				left = -1;
				if (r && in) CHECK(!e.buf->path && is(e.buf->text, "\n") && !core_edit(&e, 0, 0, "ab", 2) && core_undo(&e, 0) >= 0);
				if (r) _exit(5);
				/* no memory for the journal itself: E303, the file as it is */
				CHECK(!e.buf->journal ? is(e.buf->text, "int x;\n") : is(e.buf->text, "ab int x;\n") && core_modified(e.buf) && core_undo(&e, 0) >= 0 && is(e.buf->text, "int x;\n") && !core_modified(e.buf));
				_exit(spare ? 3 : 4);
			}
			CHECK(waitpid(p, &st, 0) == p && WIFEXITED(st) && WEXITSTATUS(st) > 2 && WEXITSTATUS(st) < 6);
			refused += WEXITSTATUS(st) == 5;
			spare = WEXITSTATUS(st) == 3;
		}
	}
	CHECK(refused > 2);

	/* u, Ctrl-R, g- and g+ over a change of three edits, the middle one big
	   both ways, so that one done before it has to go back */
	enum { N = 100000 };
	char *was = malloc(N + 1), *now = malloc(N + 5), *got = malloc(N + 5);
	CHECK(was && now && got);
	memset(was, 'a', N), was[N] = '\n';
	memset(now, 'b', N + 4), memcpy(now, "2 1 ", 4), now[N + 4] = '\n';
	Text *t = text_new(now, N + 5);
	Undo *u = undo_new();
	UndoWhere w;
	UndoCursor c = { 0, 0, 0 };
	CHECK(t && u && !undo_record(u, 0, "", 0, "1 ", 2, c, 0) && !undo_record(u, 2, was, N, now + 4, N, c, 0)
	      && !undo_record(u, 0, "", 0, "2 ", 2, c, 0));
	int stopped = 0;
	for (int i = 0; i < 4; i++)
		for (long k = 0;; k++) {
			if (i > 1) CHECK(undo_time(u, i == 2 ? -1 : 1, UNDO_SEQ) == 1);
			left = k;
			int r = i > 1 ? undo_step(u, t, &w) : i ? undo_redo(u, t, &w) : undo_undo(u, t, &w);
			left = -1;
			int back = r == 1 ? !(i & 1) : i & 1;   /* the older text stands */
			size_t n = back ? N + 1 : N + 5;
			CHECK((r == 1 || r == -1) && undo_seq(u) == !back && text_len(t) == n);
			CHECK(text_read(t, 0, got, n) == n && !memcmp(got, back ? was : now, n));
			if (r == 1) break;
			stopped++;
		}
	CHECK(stopped > 8);
	free(was), free(now), free(got);
	undo_free(u);
	text_free(t);
	CHECK(!unlink(path));
	printf("test_core_nomem: %d mallocs of an edit fail one by one: the text and what a kill recovers are as before it; so for %d of undo and redo; a start refused at %d of its own keeps the crash's text\n", failed, stopped, refused);
	return 0;
}
