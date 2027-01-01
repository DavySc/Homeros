/* src/git/win.c, the Windows half of package 17:
   1. git_real: an existing path comes back full, '/'-separated, its drive
      letter upper case, its names as stored (on Windows only: Wine returns
      them as typed, measured 1 run); a missing one fails.
   2. The watch (Git.tla's Outside): a change in the work tree, a directory
      of it or .git counts; one under an ignored directory or in a nested repository's
      .git does not; one git_drain takes every change before it, not only
      the first batch (Git.tla ActsOnSeen: write.c's gate is one git_drain);
      a linked work tree's common directory outside the work tree is
      watched too; after git_unwatch nothing is seen.
   3. git_trash: the file goes to the Recycle Bin, not away.
   4. The core's file watch (file_unwatch): once a folder's files' buffers
      are gone (:bd, then the editor's end), its parent can be renamed and
      removed, as an open change notification refuses the rename on Windows
      (ERROR_ACCESS_DENIED) and leaves the folder delete-pending under Wine
      (the parent's removal: ERROR_DIR_NOT_EMPTY; both measured); a buffer
      left in a folder still sees outside changes after :bd of another file
      there, and a folder opened again is watched again.
   Runs on Windows (CI's windows job) or under Wine (src/git/check.sh);
   elsewhere it says so. */
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "check.h"
#include "loop.h"
#include "core.h"
#include "text.h"
#include "../src/git/gitint.h"

static char top[MAX_PATH];

static void put(const char *rel, const char *s)
{
	char p[2 * MAX_PATH];
	snprintf(p, sizeof p, "%s/%s", top, rel);
	FILE *f = fopen(p, "wb");
	CHECK(f && fputs(s, f) >= 0);
	fclose(f);
}

static void dir(const char *rel)
{
	char p[2 * MAX_PATH];
	snprintf(p, sizeof p, "%s/%s", top, rel);
	CHECK(CreateDirectoryA(p, NULL));
}

/* Runs the loop until the repository's version moves or ms pass; then
   lets the rest of that change's notifications arrive and be taken */
static int seen(Repo *r, int ms)
{
	unsigned long v = r->ver;
	for (DWORD t0 = GetTickCount(); r->ver == v && GetTickCount() - t0 < (DWORD)ms; ) loop_once(50);
	int moved = r->ver != v;
	for (DWORD t0 = GetTickCount(); GetTickCount() - t0 < 300; ) loop_once(50);
	return moved;
}

int main(void)
{
	char tmp[MAX_PATH], low[MAX_PATH], out[PATH_MAX];
	CHECK(GetTempPathA(sizeof tmp, tmp));
	snprintf(top, sizeof top, "%shomeros-git-%lu-%lu", tmp, (unsigned long)GetCurrentProcessId(), (unsigned long)GetTickCount());
	CHECK(CreateDirectoryA(top, NULL));

	/* 1 */
	snprintf(low, sizeof low, "%s\\", top);
	low[0] = (char)(low[0] | 0x20);
	CHECK(!git_real(low, out));
	CHECK(out[0] >= 'A' && out[0] <= 'Z' && out[1] == ':' && !strchr(out, '\\'));
	/* the last name only: Windows may give the temporary directory by its
	   short (8.3) name, which git_real makes long */
	CHECK(out[strlen(out) - 1] != '/' && !strcmp(strrchr(out, '/') + 1, strrchr(top, '\\') + 1));
	snprintf(top, sizeof top, "%s", out);
	snprintf(low, sizeof low, "%s/missing", top);
	CHECK(git_real(low, out));
	if (!GetProcAddress(GetModuleHandleA("ntdll.dll"), "wine_get_version")) {
		dir("MixedCase");
		snprintf(low, sizeof low, "%s/mixedcase", top);
		CHECK(!git_real(low, out) && !strcmp(out + strlen(top), "/MixedCase"));
	}

	/* 2: status listed build/ as ignored */
	Repo *r = calloc(1, sizeof *r);
	CHECK(r);
	r->top = top;
	char common[2 * MAX_PATH];
	snprintf(common, sizeof common, "%s/.git", top);
	r->common = r->gitdir = common;
	str_add(&r->ignp, "build/", 7);
	size_t at = 0;
	r->ign = &at; r->nign = 1;
	r->busy = 1;   /* git_schedule starts nothing */
	git_watch(r);
	CHECK(r->wt);
	/* made after the watch: Wine reports changes in a subdirectory only if
	   it saw it made (measured, 1 run); Windows watches the whole tree
	   (ReadDirectoryChangesW's bWatchSubtree, as Microsoft documents it) */
	dir(".git"); dir("build"); dir("sub"); dir("sub/.git");
	seen(r, 1000);
	put("a.txt", "a\n");
	CHECK(seen(r, 5000));
	put(".git/HEAD", "ref: refs/heads/main\n");
	CHECK(seen(r, 5000));
	put("sub/y.txt", "y");
	CHECK(seen(r, 5000));
	put("build/x.o", "x");
	CHECK(!seen(r, 1000));
	put("sub/.git/index", "x");
	CHECK(!seen(r, 1000));
	put("a.txt", "b\n");
	CHECK(seen(r, 5000));
	/* a batch as Wine packs it: an entry that does not count, then one
	   that does at offset 30, not DWORD-aligned (measured, 1 run); made
	   here, as Wine's batching depends on timing (two CI misses) */
	{
		static const WCHAR n1[] = L"build\\x.o", n2[] = L"a.txt";
		char b[64] = { 0 };
		DWORD o1 = 12 + sizeof n1 - sizeof(WCHAR), l1 = sizeof n1 - sizeof(WCHAR), l2 = sizeof n2 - sizeof(WCHAR), z = 0;
		memcpy(b, &o1, 4); memcpy(b + 8, &l1, 4); memcpy(b + 12, n1, l1);
		memcpy(b + o1, &z, 4); memcpy(b + o1 + 8, &l2, 4); memcpy(b + o1 + 12, n2, l2);
		CHECK(o1 % 4 && git_batch(r, top, b, o1 + 12 + l2));
		r->refs = 0;
		CHECK(git_batch(r, top, b, 0) && r->refs);   /* empty: too large for the buffer */
		memcpy(b, &z, 4);
		CHECK(!git_batch(r, top, b, o1));      /* the ignored entry alone */
	}
	/* a batch whose first change is the index, its second a ref: the log is read again */
	{
		static const WCHAR n1[] = L".git\\index", n2[] = L".git\\HEAD";
		char b[64] = { 0 };
		DWORD o1 = 12 + sizeof n1 - sizeof(WCHAR), l1 = sizeof n1 - sizeof(WCHAR), l2 = sizeof n2 - sizeof(WCHAR);
		memcpy(b, &o1, 4); memcpy(b + 8, &l1, 4); memcpy(b + 12, n1, l1);
		memcpy(b + o1 + 8, &l2, 4); memcpy(b + o1 + 12, n2, l2);
		r->refs = 0;
		CHECK(git_batch(r, top, b, o1 + 12 + l2) && r->refs);
		r->refs = 0;
		memset(b, 0, 4);
		CHECK(git_batch(r, top, b, o1) && !r->refs);
	}
	/* Git for Windows' own git, not the program on PATH that starts it */
	{
		char path[4 * MAX_PATH], want[2 * MAX_PATH];
		dir("Git x"); dir("Git x/cmd"); dir("Git x/mingw64"); dir("Git x/mingw64/bin");
		put("Git x/cmd/git.exe", ""); put("Git x/mingw64/bin/git.exe", "");
		snprintf(path, sizeof path, "PATH=%s/Git x/cmd;%s", top, getenv("PATH"));
		snprintf(want, sizeof want, "%s/Git x/mingw64/bin/git.exe", top);
		_putenv(path);
		CHECK(!strcmp(git_exe(), want));
		Cmd c = { 0 };
		cmd_sh(&c, "true", "");
		CHECK(!strcmp(c.args.s, want));
		cmd_free(&c);
		seen(r, 300);                          /* these changes count: none left for the drain below */
	}
	put("build/y.o", "y");
	Sleep(200);
	put("a.txt", "a\n");
	Sleep(200);
	unsigned long v = r->ver;
	git_drain(r);
	CHECK(r->ver != v);
	seen(r, 300);
	git_unwatch(r);
	CHECK(!r->wt);
	put("a.txt", "c\n");
	CHECK(!seen(r, 1000));
	/* a linked work tree: its refs live in the common directory, elsewhere */
	dir("main.git");
	snprintf(common, sizeof common, "%s/main.git", top);
	char wt[2 * MAX_PATH];
	snprintf(wt, sizeof wt, "%s/wt", top);
	dir("wt");
	r->top = wt;
	git_watch(r);
	put("main.git/packed-refs", "x\n");
	CHECK(seen(r, 5000) && !r->blind);
	/* a watch that cannot go on: what it would have told is read every time.
	   Its directory's handle (in win.c's struct Watch, after the count) is
	   away for one change, as Wine goes on watching a removed directory
	   (measured, 1 run) */
	HANDLE h, *dirp = (HANDLE *)r->wt + 1;
	h = *dirp;
	*dirp = NULL;
	put("wt/a.txt", "a\n");
	CHECK(seen(r, 5000) && r->blind);
	*dirp = h;
	git_unwatch(r);

	/* 3: the bin of the file's drive holds one more */
	wchar_t drive[] = { (wchar_t)top[0], L':', L'\\', 0 };
	SHQUERYRBINFO q0 = { 0 }, q1 = { 0 };
	q0.cbSize = q1.cbSize = sizeof q0;
	CHECK(SHQueryRecycleBinW(drive, &q0) == S_OK);
	char victim[2 * MAX_PATH], name[64];
	snprintf(name, sizeof name, "trash-%lu.txt", (unsigned long)GetCurrentProcessId());
	put(name, "t\n");
	snprintf(victim, sizeof victim, "%s/%s", top, name);
	CHECK(!git_trash(victim));
	CHECK(GetFileAttributesA(victim) == INVALID_FILE_ATTRIBUTES);
	CHECK(SHQueryRecycleBinW(drive, &q1) == S_OK && q1.i64NumItems == q0.i64NumItems + 1);

	/* 4: px\\x holds a, py\\y holds b and c */
	char px[MAX_PATH + 32], py[MAX_PATH + 32], pz[MAX_PATH + 32], x[2 * MAX_PATH], y[2 * MAX_PATH], a[3 * MAX_PATH], b[3 * MAX_PATH], c[3 * MAX_PATH];
	snprintf(px, sizeof px, "%s-x", top);
	snprintf(py, sizeof py, "%s-y", top);
	snprintf(pz, sizeof pz, "%s-z", top);
	snprintf(x, sizeof x, "%s\\x", px);
	snprintf(y, sizeof y, "%s\\y", py);
	CHECK(CreateDirectoryA(px, NULL) && CreateDirectoryA(py, NULL) && CreateDirectoryA(x, NULL) && CreateDirectoryA(y, NULL));
	snprintf(a, sizeof a, "%s\\a.txt", x);
	snprintf(b, sizeof b, "%s\\b.txt", y);
	snprintf(c, sizeof c, "%s\\c.txt", y);
	FILE *f;
	CHECK((f = fopen(a, "wb")) && fputs("a\n", f) >= 0 && !fclose(f));
	CHECK((f = fopen(b, "wb")) && fputs("b\n", f) >= 0 && !fclose(f));
	CHECK((f = fopen(c, "wb")) && fputs("c\n", f) >= 0 && !fclose(f));
	Editor e;
	CHECK(!core_open(&e, a) && !core_edit_file(&e, c, 0) && !core_edit_file(&e, b, 0));
	CHECK(!core_buf_delete(&e, 1, 0) && !core_buf_delete(&e, 2, 0));
	/* a folder opened again after its last buffer went is watched again */
	CHECK(!core_edit_file(&e, a, 0) && e.buf->nr == 1);
	CHECK((f = fopen(a, "wb")) && fputs("aa\n", f) >= 0 && !fclose(f));
	for (DWORD t0 = GetTickCount(); text_len(e.buf->text) != 3 && GetTickCount() - t0 < 5000; ) loop_once(50);
	CHECK(text_len(e.buf->text) == 3);   /* read again (autoread) */
	CHECK(!core_edit_file(&e, b, 0) && !core_buf_delete(&e, 1, 0));
	/* Windows refuses the rename with a watch open (ERROR_ACCESS_DENIED,
	   measured on build 26100, where the removal succeeds), Wine the removal */
	CHECK(MoveFileA(px, pz) && MoveFileA(pz, px));
	CHECK(DeleteFileA(a) && RemoveDirectoryA(x) && RemoveDirectoryA(px));
	CHECK((f = fopen(b, "wb")) && fputs("bb\n", f) >= 0 && !fclose(f));
	for (DWORD t0 = GetTickCount(); text_len(e.buf->text) != 3 && GetTickCount() - t0 < 5000; ) loop_once(50);
	CHECK(text_len(e.buf->text) == 3);   /* read again (autoread) */
	core_free(&e);
	CHECK(MoveFileA(py, pz) && MoveFileA(pz, py));
	CHECK(DeleteFileA(b) && DeleteFileA(c) && RemoveDirectoryA(y) && RemoveDirectoryA(py));
	puts("test_git_win: paths full and '/'-separated; the watch sees the work tree, .git and a linked work tree's common directory but not ignored or nested repositories, one drain takes all, and it stops; the trash is the Recycle Bin; a folder's watch ends with its last buffer");
	return 0;
}
#else
#include <stdio.h>
int main(void) { puts("test_git_win: Windows only (src/git/check.sh runs it under Wine)"); return 0; }
#endif
