/* The journal driven at random with failing writes, cuts and syncs, and what a
   kill would give back after each step, for JournalFollow.tla.
   Usage: journal HISTORIES SEED prints module JournalT. */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/syscall.h>
#include <sys/uio.h>
#include <unistd.h>
#include "check.h"
#include "file.h"

static char dir[] = "/tmp/homeros-jtrace-XXXXXX", live[64], dead[64], file[64];
static int quiet, cuts, syncs, bad_cut, bad_sync, room = -1;   /* room: bytes the disk still takes */

ssize_t writev(int fd, const struct iovec *v, int k)
{
	size_t n = 0, w = 0;
	for (int i = 0; i < k; i++) n += v[i].iov_len;
	if (quiet || room < 0) return syscall(SYS_writev, fd, v, k);
	if (!room) { errno = ENOSPC; return -1; }
	for (int i = 0; i < k && room; i++) {
		size_t m = v[i].iov_len < (size_t)room ? v[i].iov_len : (size_t)room;
		CHECK(syscall(SYS_write, fd, v[i].iov_base, m) == (ssize_t)m);
		w += m; room -= (int)m;
	}
	return (ssize_t)w;
}
int ftruncate(int fd, off_t n) { cuts += !quiet; if (!quiet && bad_cut) { errno = EIO; return -1; } return (int)syscall(SYS_ftruncate, fd, n); }
int fdatasync(int fd) { syncs++; if (bad_sync) { errno = EIO; return -1; } return (int)syscall(SYS_fdatasync, fd); }

/* what a kill now would give back: 0 nothing */
static int recovered(void)
{
	char cmd[256], b[16] = "";
	Journal *j;
	Text *t;
	unsigned st;
	FileId id;
	quiet = 1;
	snprintf(cmd, sizeof cmd, "rm -rf %s && cp -r %s %s", dead, live, dead);
	CHECK(!system(cmd) && !setenv("XDG_STATE_HOME", dead, 1));
	CHECK(journal_open(file, &j, &t, &st, &id) >= 0);
	if (t) b[text_read(t, 0, b, sizeof b - 1)] = 0;
	text_free(t);
	journal_close(j);
	CHECK(!setenv("XDG_STATE_HOME", live, 1));
	quiet = 0;
	return atoi(b);
}
static const char *sep;
static void put(const char *s, int v) { printf("%s<<\"%s\", %d>>", sep, s, v), sep = ", "; }
static void step(const char *s) { put(s, recovered()); }

int main(int argc, char **argv)
{
	CHECK(argc == 3 && mkdtemp(dir));
	srand((unsigned)atoi(argv[2]));
	snprintf(live, sizeof live, "%s/live", dir), snprintf(dead, sizeof dead, "%s/dead", dir), snprintf(file, sizeof file, "%s/f", dir);
	CHECK(!setenv("XDG_STATE_HOME", live, 1));
	puts("---- MODULE JournalT ----\nT == {");
	for (int h = atoi(argv[1]); h; h--) {
		Journal *j;
		Text *t;
		unsigned st = 0;
		FileId id = { 0 };
		int v = 1;
		char b[16];
		CHECK(journal_open(file, &j, &t, &st, &id) == 0 && !t && (t = text_new("1", 1)));
		sep = "<<";
		for (int k = 12; k; k--) switch (rand() % 8) {
		case 0: journal_saved(j); step("Save"); break;
		case 1: case 2:
			syncs = 0, bad_sync = rand() % 2;
			int r = journal_sync(j);
			if (syncs) step(r ? "SyncFail" : "Sync");   /* nothing new: no sync */
			break;
		default:
			step("Edit");
			bad_cut = rand() % 3 == 0;
			cuts = 0, room = rand() % 3 ? -1 : rand() % 130;
			r = journal_base(j, t, st, &id);
			if (cuts && bad_cut && r) step("TruncFail");
			else if (cuts) put("Trunc", 99), step(r ? "FillFail" : "Fill");
			if (!r) {
				size_t n = text_len(t);
				int w = snprintf(b, sizeof b, "%d", v + 1);
				if (rand() % 3 == 0) room = rand() % 40;
				step(journal_edit(j, 0, n, b, (size_t)w, st) ? "RecordFail" : "Record");
			}
			bad_cut = 0, room = -1;
			int w = snprintf(b, sizeof b, "%d", ++v);
			CHECK(!text_delete(t, 0, text_len(t)) && !text_insert(t, 0, b, (size_t)w));
		}
		puts(h > 1 ? ">>," : ">>}\n====");
		text_free(t);
		journal_close(j);
	}
	char cmd[128];
	snprintf(cmd, sizeof cmd, "rm -rf %s", dir);
	return !!system(cmd);
}
