/* requirements (design/FEATURES.md): F1.6
   Undo across restarts (UndoKeep.tla): an editor edits, undoes and saves at
   random, then quits, crashes, or crashes with its undo file torn or gone, another
   program may write the file, while it is open too, and the next editor opens it.  Its u must walk
   back through exactly the texts the last save could reach, below the text a
   crash left, and Ctrl-R forth again. */
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "check.h"
#include "core.h"

enum { MAX = 400 };
typedef struct { char *s[MAX]; int n; } List;   /* the text, then what each u gives */

static char dir[] = "/var/tmp/homeros-undo-XXXXXX";
static char path[64], undo[256], journal[256], aside[64];

static char *text(const Editor *e)
{
	size_t n = text_len(e->buf->text);
	char *s = malloc(n + 1);
	CHECK(s && text_read(e->buf->text, 0, s, n) == n);
	return s[n] = 0, s;
}
static void clear(List *l) { while (l->n) free(l->s[--l->n]); }
static void push(List *l, char *s) { CHECK(l->n < MAX); l->s[l->n++] = s; }

/* walks back and forth, so the editor is as it was */
static void walk(Editor *e, List *l)
{
	clear(l);
	do push(l, text(e)); while (core_undo(e, 0) >= 0);
	for (int i = l->n - 1; i--;) {
		CHECK(core_undo(e, 1) >= 0);
		char *s = text(e);
		CHECK(!strcmp(s, l->s[i]));
		free(s);
	}
}

static void put(const char *s)
{
	FILE *f = fopen(path, "w");
	CHECK(f && fputs(s, f) >= 0 && !fclose(f));
}

/* a change that keeps the last newline */
static void change(Editor *e)
{
	size_t n = text_len(e->buf->text) - 1, at = rnd((unsigned)n + 1), del = rnd((unsigned)(n - at < 9 ? n - at : 9) + 1);
	char s[16];
	int k = snprintf(s, sizeof s, rnd(4) ? "%u" : "%u\n", rnd(1000));
	CHECK(!core_edit(e, at, del, s, (size_t)k));
	undo_close(e->buf->undo);
}

int main(void)
{
	CHECK(mkdtemp(dir) && !setenv("XDG_STATE_HOME", dir, 1) && !setenv("XDG_CONFIG_HOME", dir, 1));
	snprintf(path, sizeof path, "%s/a.txt", dir);
	snprintf(aside, sizeof aside, "%s/aside", dir);
	snprintf(undo, sizeof undo, "%s/homeros/undo/%%var%%tmp%%%s%%a.txt", dir, dir + strlen("/var/tmp/"));
	snprintf(journal, sizeof journal, "%s/homeros/journal/%%var%%tmp%%%s%%a.txt", dir, dir + strlen("/var/tmp/"));
	List kept = { 0 }, now = { 0 };
	int crashes = 0, deep = 0, torn = 0, others = 0, again = 0;
	put("start\n");
	push(&kept, strdup("start\n"));
	Editor e;
	CHECK(!core_open(&e, path));
	for (int s = 0; s < 1000; s++) {
		char o[32];
		for (int i = (int)rnd(8); i--;)
			switch (rnd(5)) {
			case 0: core_undo(&e, 0); break;
			case 1: if (core_modified(e.buf)) { CHECK(!core_write(&e, e.buf, 0)); walk(&e, &kept); } break;
			case 2:   /* written by another program and read again */
				if (rnd(4)) break;
				snprintf(o, sizeof o, "theirs %d\n", again++);
				put(o);
				CHECK(!core_edit_file(&e, NULL, 1));
				walk(&e, &kept);
				break;
			default: change(&e);
			}
		if (kept.n > MAX / 2) {   /* a new file now and then: the next start has nothing */
			core_free(&e);
			put("again\n");
			clear(&kept), push(&kept, strdup("again\n"));
			CHECK(!core_open(&e, path));
			continue;
		}
		char *left = core_modified(e.buf) && rnd(3) ? text(&e) : NULL;
		if (left && !strcmp(left, kept.s[0])) free(left), left = NULL;   /* typed back to the file's: nothing is lost */
		if (left) CHECK(!rename(journal, aside));
		core_free(&e);
		crashes += !!left;
		if (left) CHECK(!rename(aside, journal));
		struct stat st;
		if (!rnd(8) && !stat(undo, &st)) {
			CHECK((st.st_mode & 0777) == 0600 && !(rnd(2) ? truncate(undo, (off_t)rnd((unsigned)st.st_size)) : unlink(undo)));
			while (kept.n > 1) free(kept.s[--kept.n]);
			torn++;
		}
		if (!rnd(8)) {
			snprintf(o, sizeof o, "other %d\n", s);
			put(o);
			clear(&kept), push(&kept, strdup(o));
			others++;
		}
		CHECK(!core_open(&e, path));
		/* the text on the screen, unsaved if it is not the file's (Mine, Honest) */
		CHECK(core_modified(e.buf) == !!left);
		if (left) {   /* the next typing is a change of its own */
			change(&e);
			CHECK(core_undo(&e, 0) >= 0);
		}
		walk(&e, &now);
		if (left) {
			CHECK(!strcmp(now.s[0], left));
			CHECK(core_undo(&e, 0) >= 0 && !core_modified(e.buf) && core_undo(&e, 1) >= 0);   /* Disk */
			free(left);
		}
		CHECK(now.n == kept.n + !!left);
		for (int i = 0; i < kept.n; i++) CHECK(!strcmp(now.s[i + !!left], kept.s[i]));
		deep += kept.n > 1;
		if (e.buf->changed) {   /* refused at :w: the next editor starts over */
			CHECK(core_write(&e, e.buf, 0) == -1 && !core_write(&e, e.buf, 1));
			walk(&e, &kept);
		}
	}
	core_free(&e);
	CHECK(crashes > 100 && deep > 300 && torn > 50 && others > 50 && again > 50);

	/* no place for it: the file is saved, and the message says so */
	put("x\n");
	CHECK(!unlink(undo) && !mkdir(undo, 0700) && !core_open(&e, path));
	change(&e);
	CHECK(!core_write(&e, e.buf, 0) && !core_modified(e.buf) && !strncmp(e.msg, "E828", 4) && strstr(e.msg, "written"));
	core_free(&e);

	/* the connections file under another name (its passwords): none is kept */
	char conns[96];
	snprintf(conns, sizeof conns, "%s/homeros/sql", dir);
	CHECK(!rmdir(undo) && !link(path, conns) && !core_open(&e, path));
	change(&e);
	CHECK(!core_write(&e, e.buf, 0) && access(undo, F_OK) == -1 && errno == ENOENT);
	/* nor once both names are gone, when nothing tells it was that file */
	CHECK(!unlink(path) && !unlink(conns) && !core_edit_file(&e, NULL, 1) && access(undo, F_OK) == -1 && errno == ENOENT);
	core_free(&e);

	clear(&kept), clear(&now);
	char rm[64];
	snprintf(rm, sizeof rm, "rm -r %s", dir);
	CHECK(!system(rm));
	printf("test_core_undo_kept: 1000 editors one after another, %d crashed with unsaved text, %d undo files torn or gone, %d files written by others, %d read again: "
	       "%d had a history, each walked back and forth exactly; a full place said, the connections file left out\n", crashes, torn, others, again, deep);
	return 0;
}
