/* oil.nvim's model, from its Lua (the comments name the file): the cache
   of entries by id, a directory's lines, and the lines back to actions;
   then its buffer, maps and save.  Paths are oil's: "/a/b/" on POSIX,
   "/C/a/b/" for C:\a\b\ on Windows (fs.os_to_posix_path), turned back
   only where the file system or the editor sees them. */
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <io.h>
#else
#include <dirent.h>
#endif
#include "core.h"
#include "match.h"
#include "oil.h"
#include "syntax.h"
#include "term.h"
#include "tools.h"

#ifdef _WIN32
/* The calls below as libuv makes them on Windows, under the POSIX names
   the rest of this file uses, on oil's paths. */

/* fs.posix_to_os_path: "/C/a" is C:\a, "//srv/s" \\srv\s */
static void os_path(const char *p, char *out, size_t cap)
{
	if (p[0] == '/' && p[1] && p[1] != '/' && (!p[2] || p[2] == '/')) snprintf(out, cap, "%c:%s", p[1], p + 2);
	else snprintf(out, cap, "%s", p);
	for (char *c = out; *c; c++) if (*c == '/') *c = '\\';
}

/* fs.os_to_posix_path, the other way */
static void posix_path(const char *p, char *out, size_t cap)
{
	if (p[0] && p[1] == ':') snprintf(out, cap, "/%c%s", p[0], p + 2);
	else snprintf(out, cap, "%s", p);
	for (char *c = out; *c; c++) if (*c == '\\') *c = '/';
}

/* GetLastError as the errno libuv gives (uv_translate_sys_error) */
static int werr(void)
{
	DWORD e = GetLastError();
	errno = e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND || e == ERROR_INVALID_DRIVE ? ENOENT
	      : e == ERROR_ACCESS_DENIED || e == ERROR_PRIVILEGE_NOT_HELD ? EPERM
	      : e == ERROR_ALREADY_EXISTS || e == ERROR_FILE_EXISTS ? EEXIST
	      : e == ERROR_DIR_NOT_EMPTY ? ENOTEMPTY
	      : e == ERROR_SHARING_VIOLATION || e == ERROR_LOCK_VIOLATION ? EBUSY
	      : e == ERROR_NOT_SAME_DEVICE ? EXDEV
	      : e == ERROR_INVALID_NAME || e == ERROR_DIRECTORY ? ENOENT
	      : e == ERROR_DISK_FULL || e == ERROR_HANDLE_DISK_FULL ? ENOSPC
	      : e == ERROR_FILENAME_EXCED_RANGE ? ENAMETOOLONG : EIO;
	return -1;
}

static int wpath(const char *p, wchar_t *w)
{
	char t[PATH_MAX];
	os_path(p, t, sizeof t);
	return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, t, -1, w, PATH_MAX) ? 0 : (errno = ENOENT, -1);
}

typedef struct { HANDLE h; WIN32_FIND_DATAW f; int more; } DIR;
/* d_type as Linux's; hidden: the attribute, which fd counts as a dot */
struct dirent { char d_name[MAX_PATH * 3]; unsigned char d_type; int hidden; };
enum { DT_UNKNOWN, DT_DIR = 4, DT_REG = 8, DT_LNK = 10 };

static DIR *w_opendir(const char *p)
{
	char t[PATH_MAX];
	wchar_t w[PATH_MAX];
	snprintf(t, sizeof t, "%s/*", p);
	DIR *d = wpath(t, w) ? NULL : malloc(sizeof *d);
	if (d && (d->h = FindFirstFileExW(w, FindExInfoBasic, &d->f, FindExSearchNameMatch, NULL, 0)) == INVALID_HANDLE_VALUE) {
		werr();
		free(d);
		return NULL;
	}
	if (d) d->more = 1;
	return d;
}

static struct dirent *w_readdir(DIR *d)
{
	static struct dirent e;
	for (; d->more; d->more = FindNextFileW(d->h, &d->f))
		if (WideCharToMultiByte(CP_UTF8, 0, d->f.cFileName, -1, e.d_name, sizeof e.d_name, NULL, NULL)) {
			DWORD a = d->f.dwFileAttributes;
			e.d_type = a & FILE_ATTRIBUTE_REPARSE_POINT ? DT_LNK : a & FILE_ATTRIBUTE_DIRECTORY ? DT_DIR : DT_REG;
			e.hidden = !!(a & FILE_ATTRIBUTE_HIDDEN);
			d->more = FindNextFileW(d->h, &d->f);
			return &e;
		}
	return NULL;
}

static int w_closedir(DIR *d) { FindClose(d->h); free(d); return 0; }

/* lstat: a symbolic link or junction is a link (libuv's fs__stat_handle) */
#define S_IFLNK 0120000
#define S_ISLNK(m) (((m) & S_IFMT) == S_IFLNK)
static int w_lstat(const char *p, struct stat *st)
{
	wchar_t w[PATH_MAX];
	WIN32_FIND_DATAW f;
	HANDLE h = wpath(p, w) ? INVALID_HANDLE_VALUE : FindFirstFileW(w, &f);
	if (h == INVALID_HANDLE_VALUE) return werr();
	FindClose(h);
	memset(st, 0, sizeof *st);
	int link = f.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT
	           && (f.dwReserved0 == IO_REPARSE_TAG_SYMLINK || f.dwReserved0 == IO_REPARSE_TAG_MOUNT_POINT);
	st->st_mode = link ? S_IFLNK : f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY ? S_IFDIR | 0755 : S_IFREG | 0644;
	return 0;
}

/* the target, opened through the link */
static HANDLE target(const char *p)
{
	wchar_t w[PATH_MAX];
	HANDLE h = wpath(p, w) ? INVALID_HANDLE_VALUE
	         : CreateFileW(w, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
	if (h == INVALID_HANDLE_VALUE) werr();
	return h;
}

static int w_stat(const char *p, struct stat *st)
{
	BY_HANDLE_FILE_INFORMATION i;
	HANDLE h = target(p);
	if (h == INVALID_HANDLE_VALUE) return -1;
	int ok = GetFileInformationByHandle(h, &i);
	CloseHandle(h);
	if (!ok) return werr();
	memset(st, 0, sizeof *st);
	st->st_mode = i.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY ? S_IFDIR | 0755 : S_IFREG | 0644;
	return 0;
}

/* the target's full name (GetFinalPathNameByHandleW, without \\?\):
   what the link holds is not readable without the DDK's reparse buffer */
static ssize_t w_readlink(const char *p, char *out, size_t cap)
{
	wchar_t w[PATH_MAX];
	HANDLE h = target(p);
	if (h == INVALID_HANDLE_VALUE) return -1;
	DWORD n = GetFinalPathNameByHandleW(h, w, PATH_MAX, 0);
	CloseHandle(h);
	if (!n || n >= PATH_MAX) return werr();
	int k = WideCharToMultiByte(CP_UTF8, 0, w + (wcsncmp(w, L"\\\\?\\", 4) ? 0 : 4), -1, out, (int)cap, NULL, NULL);
	return k ? k - 1 : werr();
}

static int w_symlink(const char *to, const char *p)
{
	wchar_t w[PATH_MAX], t[PATH_MAX];
	struct stat st;
	int dir = !w_stat(to, &st) && S_ISDIR(st.st_mode);
	if (wpath(p, w) || MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, to, -1, t, PATH_MAX) == 0) return -1;
	/* 2: SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE (Developer Mode) */
	return CreateSymbolicLinkW(w, t, (dir ? SYMBOLIC_LINK_FLAG_DIRECTORY : 0) | 2) ? 0 : werr();
}

#define W1(name, call) static int name(const char *p) { wchar_t w[PATH_MAX]; return wpath(p, w) ? -1 : call ? 0 : werr(); }
W1(w_mkdir, CreateDirectoryW(w, NULL))
W1(w_rmdir, RemoveDirectoryW(w))
/* uv_fs_unlink: a read-only file made writable first, a link to a
   directory removed as a directory */
static int w_unlink(const char *p)
{
	wchar_t w[PATH_MAX];
	if (wpath(p, w)) return -1;
	DWORD a = GetFileAttributesW(w);
	if (a == INVALID_FILE_ATTRIBUTES) return werr();
	if (a & FILE_ATTRIBUTE_READONLY) SetFileAttributesW(w, a & ~(DWORD)FILE_ATTRIBUTE_READONLY);
	return (a & FILE_ATTRIBUTE_DIRECTORY ? RemoveDirectoryW(w) : DeleteFileW(w)) ? 0 : werr();
}
static int w_rename(const char *a, const char *b)
{
	wchar_t w[PATH_MAX], v[PATH_MAX];
	return wpath(a, w) || wpath(b, v) ? -1 : MoveFileExW(w, v, 0) ? 0 : werr();
}

/* a new empty file, or the one there (run's create) */
static int w_open(const char *p, int flags, int mode)
{
	wchar_t w[PATH_MAX];
	return wpath(p, w) ? -1 : _wopen(w, flags, mode);
}

/* the cwd in oil's spelling */
static char *w_getcwd(char *out, size_t cap)
{
	wchar_t w[PATH_MAX];
	char t[PATH_MAX];
	DWORD n = GetCurrentDirectoryW(PATH_MAX, w);
	if (!n || n >= PATH_MAX || !WideCharToMultiByte(CP_UTF8, 0, w, -1, t, sizeof t, NULL, NULL)) return werr(), NULL;
	posix_path(t, out, cap);
	return out;
}
#define opendir w_opendir
#define readdir w_readdir
#define closedir w_closedir
#define lstat w_lstat
#define stat(p, st) w_stat(p, st)
#define readlink w_readlink
#define symlink w_symlink
#define mkdir(p, mode) w_mkdir(p)
#define rmdir w_rmdir
#define unlink w_unlink
#define move w_rename
#define open w_open
#define getcwd w_getcwd
#else
/* the same on POSIX: a copy, cut to cap */
static void os_path(const char *p, char *out, size_t cap)
{
	size_t n = strlen(p);
	n = n < cap ? n : cap - 1;
	memcpy(out, p, n);
	out[n] = 0;
}
#define posix_path os_path

#define move file_move   /* a file made since the listing stays, as with copyfile's O_EXCL */
#endif

/* cache.lua: entries by id; dir NULL once forgotten.  old marks the
   entries of a directory being read again (tmp_url_directory). */
typedef struct { char *dir, *name, *link; int type, linkdir, old; } Ent;
static Ent *E;
static int nE = 1, capE;           /* id 0 is ".." and never stored */

void oil_reset(void)
{
	for (int i = 1; i < nE; i++) { free(E[i].dir); free(E[i].name); free(E[i].link); }
	free(E);
	E = NULL; nE = 1; capE = 0;
}

static int find(const char *dir, const char *name, size_t n)
{
	for (int i = 1; i < nE; i++)
		if (E[i].dir && !strcmp(E[i].dir, dir) && strlen(E[i].name) == n && !memcmp(E[i].name, name, n)) return i;
	return -1;
}

/* create_and_store_entry: a name already in the directory keeps its id.
   oil keeps its type too, so a file replaced by a directory outside the
   editor stays a file; that is not copied: the type is what is there now. */
static int store(int i, const char *dir, const char *name, int type, const char *link, int linkdir)
{
	if (i < 0) {
		if (nE >= capE) {
			int c = capE ? capE * 2 : 64;
			Ent *t = realloc(E, (size_t)c * sizeof *t);
			if (!t) return -1;
			E = t; capE = c;
		}
		i = nE++;
		E[i] = (Ent){ .dir = strdup(dir), .name = strdup(name) };
		if (!E[i].dir || !E[i].name) return -1;
	}
	E[i].old = 0;
	E[i].type = type;
	free(E[i].link);
	E[i].link = link ? strdup(link) : NULL;
	/* a broken link keeps the target's type it had (read_link_data) */
	if (linkdir >= 0) E[i].linkdir = linkdir;
	return i;
}

int oil_entry(const char *dir, const char *name, int type, const char *link, int linkdir)
{
	return store(find(dir, name, strlen(name)), dir, name, type, link, linkdir);
}

/* a directory's ids by name: a search per entry read, not a scan of the
   cache (20,000 entries took 1.8 s that way, review of PR 206) */
static int by_name(const void *a, const void *b) { return strcmp(E[*(const int *)a].name, E[*(const int *)b].name); }
static int to_name(const void *k, const void *b) { return strcmp(k, E[*(const int *)b].name); }

int oil_list(const char *dir)
{
	DIR *d = opendir(dir);
	if (!d && errno != ENOENT) return -1;
	/* begin_update_url */
	int *ids = malloc((size_t)nE * sizeof *ids), *f, k = 0, rc = ids ? 0 : -1;
	for (int i = 1; i < nE && ids; i++) if (E[i].dir && !strcmp(E[i].dir, dir)) E[i].old = 1, ids[k++] = i;
	if (k) qsort(ids, (size_t)k, sizeof *ids, by_name);
	char p[4096], t[4096];
	/* a directory that does not exist lists as empty (files.lua's list) */
	for (struct dirent *de; rc == 0 && d && (de = readdir(d));) {
		if (!strcmp(de->d_name, ".") || !strcmp(de->d_name, "..")) continue;
		struct stat st;
		snprintf(p, sizeof p, "%s%s", dir, de->d_name);
		if (lstat(p, &st)) continue;
		int type = S_ISDIR(st.st_mode) ? OIL_DIR : S_ISLNK(st.st_mode) ? OIL_LINK : OIL_FILE;
		const char *link = NULL;
		if (type == OIL_LINK) {
			ssize_t k = readlink(p, t, sizeof t - 1);
			t[k > 0 ? k : 0] = 0;
			link = t;
		}
		f = k ? bsearch(de->d_name, ids, (size_t)k, sizeof *ids, to_name) : NULL;
		if (store(f ? *f : -1, dir, de->d_name, type, link, type != OIL_LINK ? 0 : stat(p, &st) ? -1 : S_ISDIR(st.st_mode)) < 0) rc = -1;
	}
	if (d) closedir(d);
	free(ids);
	if (rc) return -1;
	/* end_update_url */
	for (int i = 1; i < nE; i++)
		if (E[i].dir && E[i].old) { free(E[i].dir); E[i].dir = NULL; E[i].old = 0; }
	return 0;
}

/* The picker's finder when there is none (fd's rules): the files and
   links under root, not hidden ones and not into links, by their path
   below it in the system's separators; a step of n entries at a time. */
enum { WALK_DEPTH = 64 };
/* the system's own, as fd and the recent files give it, so the smart
   picker sees one name once */
#ifdef _WIN32
#define SEP '\\'
#else
#define SEP '/'
#endif
struct OilWalk { size_t root; int depth; struct { DIR *d; size_t len; } s[WALK_DEPTH]; char p[PATH_MAX]; };

OilWalk *oil_walk_open(const char *root)
{
	OilWalk *w = calloc(1, sizeof *w);
	size_t n = strlen(root);
	if (!w || n + 2 > sizeof w->p || !(w->s[0].d = opendir(root))) { free(w); return NULL; }
	memcpy(w->p, root, n);
	w->p[n++] = SEP;
	w->root = w->s[0].len = n;
	w->depth = 1;
	return w;
}

int oil_walk(OilWalk *w, int n, void (*fn)(const char *s, size_t n))
{
	while (w->depth && n-- > 0) {
		struct dirent *de = readdir(w->s[w->depth - 1].d);
		size_t k = w->s[w->depth - 1].len, m;
		if (!de) { closedir(w->s[--w->depth].d); continue; }
#ifdef _WIN32
		if (de->hidden) continue;
#endif
		if (de->d_name[0] == '.' || k + (m = strlen(de->d_name)) + 2 > sizeof w->p) continue;
		memcpy(w->p + k, de->d_name, m + 1);
		int t = de->d_type;
		struct stat st;
		if (t == DT_UNKNOWN && !lstat(w->p, &st)) t = S_ISDIR(st.st_mode) ? DT_DIR : S_ISLNK(st.st_mode) ? DT_LNK : S_ISREG(st.st_mode) ? DT_REG : t;
		if (t == DT_DIR && w->depth < WALK_DEPTH && (w->s[w->depth].d = opendir(w->p))) {
			w->p[k + m] = SEP;
			w->s[w->depth++].len = k + m + 1;
		} else if (t == DT_REG || t == DT_LNK) fn(w->p + w->root, k + m - w->root);
	}
	return w->depth > 0;
}

void oil_walk_close(OilWalk *w)
{
	while (w && w->depth) closedir(w->s[--w->depth].d);
	free(w);
}

/* columns.lua's name sort value with natural_order "fast" (up to 5,000
   entries): each run of digits, leading zeros dropped, as its length in
   three digits and then the digits */
static size_t natural(const char *s, char *out, size_t cap, int nat)
{
	size_t k = 0;
	for (size_t i = 0; s[i] && k + 8 < cap;) {
		if (nat && s[i] >= '0' && s[i] <= '9') {
			while (s[i] == '0' && s[i + 1] >= '0' && s[i + 1] <= '9') i++;
			/* gsub("0*(%d+)"): zeros before the last digit go, the digits stay */
			size_t j = i;
			while (s[j] >= '0' && s[j] <= '9') j++;
			k += (size_t)snprintf(out + k, cap - k, "%03zu", j - i);
			for (; i < j && k + 1 < cap; i++) out[k++] = s[i];
		} else out[k++] = s[i++];
	}
	out[k] = 0;
	return k;
}

static int sort_nat;
/* view.lua's get_sort_function with sort { type asc, name asc }:
   directories (and links to them) first, then the names */
static int by_view(const void *x, const void *y)
{
	const Ent *a = &E[*(const int *)x], *b = &E[*(const int *)y];
	int da = a->type == OIL_DIR || a->linkdir, db = b->type == OIL_DIR || b->linkdir;
	if (da != db) return da ? -1 : 1;
	char na[1024], nb[1024];
	natural(a->name, na, sizeof na, sort_nat);
	natural(b->name, nb, sizeof nb, sort_nat);
	int c = strcmp(na, nb);
	return c ? c : strcmp(a->name, b->name);
}

/* the id width: cache.format_id, at least 3 digits */
static int idw(void)
{
	int w = 1;
	for (int n = nE; n >= 10; n /= 10) w++;
	return w > 3 ? w : 3;
}

const char *oil_icon(int type, const char *name);

int oil_render(const char *dir, char **out, size_t *n)
{
	int *ids = malloc((size_t)nE * sizeof *ids), k = 0;
	if (!ids) return -1;
	for (int i = 1; i < nE; i++) if (E[i].dir && !strcmp(E[i].dir, dir)) ids[k++] = i;
	sort_nat = k <= 5000;
	qsort(ids, (size_t)k, sizeof *ids, by_view);
	size_t cap = 256, len = 0;
	char *b = malloc(cap);
	int w = idw();
	if (!b) { free(ids); return -1; }
	for (int j = -1; j < k; j++) {
		const Ent *e = j < 0 ? NULL : &E[ids[j]];
		int type = e ? (e->type == OIL_LINK && e->linkdir ? OIL_DIR : e->type) : OIL_DIR;
		const char *name = e ? e->name : "..";
		/* render_table: the id, the icon padded with a space, the name */
		size_t need = (size_t)w + 32 + strlen(name) + (e && e->link ? strlen(e->link) + 4 : 0);
		if (len + need > cap) {
			while (len + need > cap) cap *= 2;
			char *t = realloc(b, cap);
			if (!t) { free(b); free(ids); return -1; }
			b = t;
		}
		len += (size_t)snprintf(b + len, cap - len, "/%0*d %s  %s%s", w, e ? ids[j] : 0,
		                       oil_icon(type, e && e->type == OIL_LINK && e->link ? e->link : name), name,
		                       !e || e->type == OIL_DIR || (e->type == OIL_LINK && e->linkdir) ? "/" : "");
		if (e && e->type == OIL_LINK && e->link) {
			/* get_link_text: util.addslash, so "sub/" keeps one slash */
			size_t k = strlen(e->link);
			len += (size_t)snprintf(b + len, cap - len, " -> %s%s", e->link, e->linkdir && k && e->link[k - 1] != '/' ? "/" : "");
		}
		b[len++] = '\n';
	}
	free(ids);
	*out = b; *n = len;
	return 0;
}

/* --- parsing (mutator/parser.lua) and actions (mutator/init.lua) --- */

typedef struct { int kind; int buf; const char *dir; char *name; int etype; int id; char *link; } Diff;
enum { D_NEW = 'n', D_DELETE = 'd' };

/* vim.trim into a new string */
static char *trim(const char *s, size_t n)
{
	n = match_trim(&s, n);
	char *t = malloc(n + 1);   /* strndup: not in Windows' C library */
	if (t) memcpy(t, s, n), t[n] = 0;
	return t;
}

/* parsedir: a trailing '/' makes a directory */
static int parsedir(char *name)
{
	size_t n = strlen(name);
	if (n && name[n - 1] == '/') { name[n - 1] = 0; return 1; }
	return 0;
}

/* compare_link_target: equal but for one trailing separator each */
static size_t trimsep(const char *s)
{
	size_t n = strlen(s);
	return n && (s[n - 1] == '/' || s[n - 1] == '\\') ? n - 1 : n;
}
static int same_target(const char *a, const char *b)
{
	size_t n = trimsep(a);
	return n == trimsep(b) && !memcmp(a, b, n);
}

typedef struct { Diff *d; int n, cap; OilError *err; int nerr, ecap; } Out;

static int push_diff(Out *o, Diff d)
{
	if (o->n == o->cap) {
		int c = o->cap ? o->cap * 2 : 32;
		Diff *t = realloc(o->d, (size_t)c * sizeof *t);
		if (!t) return -1;
		o->d = t; o->cap = c;
	}
	o->d[o->n++] = d;
	return 0;
}

static void push_err(Out *o, const char *msg, int buf, long line)
{
	if (o->nerr == o->ecap) {
		int c = o->ecap ? o->ecap * 2 : 8;
		OilError *t = realloc(o->err, (size_t)c * sizeof *t);
		if (!t) return;
		o->err = t; o->ecap = c;
	}
	o->err[o->nerr++] = (OilError){ msg, buf, line };
}

long oil_head(const char *l, size_t n, size_t *name)
{
	if (n < 2 || l[0] != '/' || l[1] < '0' || l[1] > '9') return -1;
	/* parse_line: ^/(%d+) (.+)$, then the icon column ^(%S+)%s+(.*)$ */
	/* Lua's tonumber of a long id is a float no entry has: saturate */
	const char *d = l + 1;
	long v = match_num(&d, l + n);
	size_t i = (size_t)(d - l);
	if (i + 1 >= n || l[i] != ' ') return -2;
	size_t r = ++i;
	while (r < n && match_space((unsigned char)l[r])) r++;
	/* parse_col's empty column: "-" and blanks */
	size_t q = r;
	if (q < n && l[q] == '-' && q + 1 < n && match_space((unsigned char)l[q + 1])) q++;
	else {
		while (q < n && !match_space((unsigned char)l[q])) q++;
		if (q == r || q == n) return -3;
	}
	while (q < n && match_space((unsigned char)l[q])) q++;
	*name = q;
	return v;
}

/* parser.lua's M.parse for one buffer */
static int parse(Out *o, int buf, const char *dir, const char *text, size_t len)
{
	/* original_entries: name -> id of what the directory holds */
	int *orig = calloc((size_t)nE, sizeof *orig);
	char **seen = NULL;
	int nseen = 0, rc = -1;
	if (!orig) return -1;
	for (int i = 1; i < nE; i++) orig[i] = E[i].dir && !strcmp(E[i].dir, dir);
	long ln = 0;
	for (size_t p = 0; p < len; ln++) {
		const char *l = text + p, *z = memchr(l, '\n', len - p);
		size_t n = z ? (size_t)(z - l) : len - p;
		p += n + (z != NULL);
		char *name = NULL, *link = NULL;
		int etype, id = -1, isdir;
		size_t q;
		long v = oil_head(l, n, &q);
		if (v < -1) { push_err(o, v == -2 ? "Malformed ID at start of line" : "Parsing icon failed", buf, ln); continue; }
		if (v >= 0) {
			if (!(name = trim(l + q, n - q))) goto out;
			isdir = parsedir(name);
			int noname = !name[0];       /* "/" alone too: parsedir first */
			etype = isdir ? OIL_DIR : OIL_FILE;
			id = v < nE && v > 0 && E[v].dir ? (int)v : -1;
			if (v == 0) { free(name); continue; }      /* the ../ entry */
			const char *bad = NULL;
			if (id > 0 && E[id].type == OIL_LINK && E[id].link) {
				/* name -> target */
				char *a = strstr(name, " -> ");
				/* parse_line returns without the entry here, so the
				   caller reports it missing */
				if (!a || strstr(a + 4, " -> ")) id = -1;
				else {
					*a = 0;
					char *t = trim(name, strlen(name));
					if (!t || !(link = strdup(a + 4))) { free(t); free(name); goto out; }
					free(name); name = t;
					parsedir(name);
					etype = OIL_LINK;
				}
			}
			if (id > 0 && E[id].type != OIL_DIR && E[id].type != OIL_FILE && etype != OIL_DIR) etype = E[id].type;
			if (noname) bad = "No filename found";
			else if (id < 0) bad = "Could not find existing entry (was the ID changed?)";
			else if (strchr(name, '/')) bad = "Filename cannot contain path separator";
			if (bad) { push_err(o, bad, buf, ln); free(name); free(link); continue; }
		} else {
			/* a new entry */
			if (!(name = trim(l, n))) goto out;
			isdir = parsedir(name);
			etype = isdir ? OIL_DIR : OIL_FILE;
			if (name[0] == '/') { push_err(o, "Paths cannot start with '/'", buf, ln); free(name); continue; }
			if (!name[0]) { free(name); continue; }
			char *a = strstr(name, " -> ");
			if (a && !strstr(a + 4, " -> ")) {
				*a = 0;
				if (!(link = strdup(a + 4))) { free(name); goto out; }
				etype = OIL_LINK;
			}
		}
		/* check_dupe: case matters on Linux */
		int dupe = 0;
		for (int s = 0; s < nseen && !dupe; s++) dupe = !strcmp(seen[s], name);
		if (dupe) push_err(o, "Duplicate filename", buf, ln);
		else {
			char **t = realloc(seen, (size_t)(nseen + 1) * sizeof *t);
			if (!t) { free(name); free(link); goto out; }
			seen = t; seen[nseen++] = name;
		}
		if (id > 0 && orig[id] && !strcmp(E[id].name, name)) {
			if (E[id].type == OIL_LINK && (!link || !E[id].link || !same_target(E[id].link, link))) {
				if (push_diff(o, (Diff){ D_NEW, buf, dir, strdup(name), OIL_LINK, -1, link })) goto out;
			} else if (E[id].type != etype) {
				if (push_diff(o, (Diff){ D_NEW, buf, dir, strdup(name), etype, -1, NULL })) goto out;
				free(link);
			} else { orig[id] = 0; free(link); }
		} else if (push_diff(o, (Diff){ D_NEW, buf, dir, strdup(name), etype, id, link })) goto out;
		if (dupe) free(name);
	}
	for (int i = 1; i < nE; i++)
		if (orig[i] && push_diff(o, (Diff){ D_DELETE, buf, dir, strdup(E[i].name), E[i].type, i, NULL })) goto out;
	rc = 0;
out:
	for (int s = 0; s < nseen; s++) free(seen[s]);
	free(seen);
	free(orig);
	return rc;
}

typedef struct { OilAction *a; int n, cap; } Acts;

static char *join(const char *dir, const char *name)
{
	size_t a = strlen(dir), b = strlen(name);
	char *s = malloc(a + b + 1);
	if (s) { memcpy(s, dir, a); memcpy(s + a, name, b + 1); }
	return s;
}

/* The first {[^}]+} in p[from..k) as Lua finds it: from each '{' the
   bytes up to the next '}', at least one. */
static int brace(const char *p, size_t k, size_t from, size_t *o, size_t *c)
{
	for (size_t i = from; i < k; i++) {
		if (p[i] != '{') continue;
		size_t j = i + 1;
		while (j < k && p[j] != '}') j++;
		if (j < k && j > i + 1) { *o = i; *c = j; return 1; }
	}
	return 0;
}

/* base's first u bytes, '/', then p[0..k) with every {...} group put as
   a[0..an) when a is not NULL (malloc'd, or NULL) */
static char *alt(const char *base, size_t u, const char *p, size_t k, const char *a, size_t an)
{
	size_t n = u + 1 + k, o, c;
	if (a) for (size_t i = 0; brace(p, k, i, &o, &c); i = c + 1) n = n - (c - o + 1) + an;
	char *s = malloc(n + 1), *w = s;
	if (!s) return NULL;
	memcpy(w, base, u); w += u;
	*w++ = '/';
	size_t i = 0;
	if (a) for (; brace(p, k, i, &o, &c); i = c + 1) { memcpy(w, p + i, o - i); w += o - i; memcpy(w, a, an); w += an; }
	memcpy(w, p + i, k - i); w += k - i;
	*w = 0;
	return s;
}

/* *at (if not NULL): the stored path, which outlives the call */
static int add_action(Acts *v, OilAction a, const char **at)
{
	/* seen_creates: one create per path */
	if (a.type == OIL_CREATE)
		for (int i = 0; i < v->n; i++)
			if (v->a[i].type == OIL_CREATE && !strcmp(v->a[i].src, a.src)) {
				if (at) *at = v->a[i].src;
				free(a.src); free(a.link);
				return 0;
			}
	if (at) *at = a.src;
	if (v->n == v->cap) {
		int c = v->cap ? v->cap * 2 : 16;
		OilAction *t = realloc(v->a, (size_t)c * sizeof *t);
		if (!t) return -1;
		v->a = t; v->cap = c;
	}
	v->a[v->n++] = a;
	return 0;
}

void oil_free(OilAction *a, int n)
{
	for (int i = 0; i < n; i++) { free(a[i].src); free(a[i].dst); free(a[i].link); }
	free(a);
}

/* --- enforce_action_order: each action waits for the ones it depends on.
   The tries are kept as the action list; a key is a path. --- */

static const char *key_src(const OilAction *a) { return a->type == OIL_MOVE || a->type == OIL_COPY ? a->src : a->type == OIL_CREATE ? NULL : a->src; }
static const char *key_dst(const OilAction *a) { return a->type == OIL_CREATE ? a->src : a->type == OIL_MOVE || a->type == OIL_COPY ? a->dst : NULL; }

/* Is c one level below p (trie.lua's accum_children_of only reaches the
   direct children: its _dfs walks children with ipairs, which skips their
   string keys)? */
static int child(const char *c, const char *p)
{
	size_t n = strlen(p);
	if (strncmp(c, p, n) || c[n] != '/') return 0;
	return !strchr(c + n + 1, '/');          /* "a/" is a's child "": vim.split keeps it */
}

enum { F_ANY, F_MOVEDEL, F_COPY };
static int pass(const OilAction *a, int f)
{
	return f == F_ANY || (f == F_MOVEDEL && (a->type == OIL_MOVE || a->type == OIL_DELETE)) || (f == F_COPY && a->type == OIL_COPY);
}

typedef struct { int *d; int n; } Deps;
static void dep(Deps *d, int i) { d->d[d->n++] = i; }

/* trie:accum_actions_at, trie:accum_children_of, trie:accum_first_parents_of */
/* the actions at url's first n bytes */
static void at(const Acts *v, const char *alive, int dst, const char *url, size_t n, Deps *d, int f)
{
	for (int i = 0; i < v->n; i++) {
		const char *k = dst ? key_dst(&v->a[i]) : key_src(&v->a[i]);
		if (alive[i] && k && !strncmp(k, url, n) && !k[n] && pass(&v->a[i], f)) dep(d, i);
	}
}
/* in the order of the children's names (oil walks them with pairs, in
   hash order; the conformance oracle fixes that to name order), each
   child's actions in list order */
static void children(const Acts *v, const char *alive, int dst, const char *url, Deps *d)
{
	int from = d->n;
	for (int i = 0; i < v->n; i++) {
		const char *k = dst ? key_dst(&v->a[i]) : key_src(&v->a[i]);
		if (!alive[i] || !k || !child(k, url)) continue;
		int j = d->n++;
		for (; j > from && strcmp(dst ? key_dst(&v->a[d->d[j - 1]]) : key_src(&v->a[d->d[j - 1]]), k) > 0; j--) d->d[j] = d->d[j - 1];
		d->d[j] = i;
	}
}
static void first_parents(const Acts *v, const char *alive, const char *url, Deps *d)
{
	for (size_t n = strlen(url); n-- > 1;) {
		if (url[n] != '/') continue;
		int before = d->n;
		at(v, alive, 1, url, n, d, F_ANY);
		if (d->n > before) return;
	}
}

/* get_deps; d->d has room for every action four times over */
static void deps(const Acts *v, const char *alive, int i, Deps *d)
{
	const OilAction *a = &v->a[i];
	d->n = 0;
	switch (a->type) {
	case OIL_DELETE: children(v, alive, 0, a->src, d); break;
	case OIL_CREATE:
		first_parents(v, alive, a->src, d);
		at(v, alive, 0, a->src, strlen(a->src), d, F_MOVEDEL);
		break;
	case OIL_MOVE:
		first_parents(v, alive, a->dst, d);
		children(v, alive, 1, a->src, d);
		children(v, alive, 0, a->src, d);
		at(v, alive, 0, a->dst, strlen(a->dst), d, F_MOVEDEL);
		break;
	case OIL_COPY:
		first_parents(v, alive, a->dst, d);
		children(v, alive, 1, a->src, d);
		at(v, alive, 0, a->dst, strlen(a->dst), d, F_MOVEDEL);
		break;
	}
}

/* find_leaf: follow dependencies to an action with none; in a loop, the
   first action met twice goes to *loop.  -2: no memory. */
static int leaf(const Acts *v, const char *alive, int i, char *seen, int *loop)
{
	if (seen[i]) { if (*loop < 0) *loop = i; return -1; }
	seen[i] = 1;
	Deps d = { malloc((size_t)v->n * 4 * sizeof(int)), 0 };
	if (!d.d) return -2;
	deps(v, alive, i, &d);
	int r = d.n ? -1 : i;
	for (int k = 0; k < d.n && r == -1; k++) r = leaf(v, alive, d.d[k], seen, loop);
	free(d.d);
	return r;
}

static int is_under(const char *dst, const char *src)
{
	size_t n = strlen(src);
	return !strncmp(dst, src, n) && dst[n] == '/';
}

/* enforce_action_order: v's actions into *out; -1 with *msg on a cycle
   (or no memory). */
static int order(Acts *v, Acts *out, const char **msg)
{
	Acts after = { 0 };
	char *alive = NULL, *seen = NULL;
	int rc = -1;
	for (;;) {
		char *a = realloc(alive, (size_t)v->n + 1), *s = realloc(seen, (size_t)v->n + 1);
		if (a) alive = a;
		if (s) seen = s;
		if (!a || !s) goto out;
		break;
	}
	memset(alive, 1, (size_t)v->n);
	for (int left = v->n; left;) {
		int first = 0, loop = -1;
		while (!alive[first]) first++;
		memset(seen, 0, (size_t)v->n);
		int sel = leaf(v, alive, first, seen, &loop);
		if (sel == -2) goto out;
		if (sel >= 0) {
			OilAction *a = &v->a[sel];
			if ((a->type == OIL_MOVE || a->type == OIL_COPY) && is_under(a->dst, a->src)) {
				static char m[8256];
				snprintf(m, sizeof m, "Cannot move or copy parent into itself: oil://%s -> oil://%s", a->src, a->dst);
				*msg = m;
				goto out;
			}
			if (add_action(out, *a, NULL)) goto out;
			*a = (OilAction){ 0 };
			alive[sel] = 0;
			left--;
			continue;
		}
		if (loop < 0 || v->a[loop].type != OIL_MOVE || !strncmp(v->a[loop].dst, v->a[loop].src, strlen(v->a[loop].src))) {
			*msg = "Detected cycle in desired paths";
			goto out;
		}
		/* a move cycle (a -> b, b -> a): one move goes through a temporary name */
		OilAction *a = &v->a[loop];
		size_t tn = strlen(a->src) + 20;
		char *tmp = malloc(tn);
		if (!tmp) goto out;
		snprintf(tmp, tn, "%s__oil_tmp_%05d", a->src, rand() % 999999);
		OilAction m1 = { OIL_MOVE, a->etype, a->src, tmp, NULL };
		OilAction m2 = { OIL_MOVE, a->etype, strdup(tmp), a->dst, NULL };
		*a = (OilAction){ 0 };
		alive[loop] = 0;
		if (add_action(&after, m2, NULL) || add_action(v, m1, NULL)) goto out;
		char *na = realloc(alive, (size_t)v->n + 1), *ns = realloc(seen, (size_t)v->n + 1);
		if (na) alive = na;
		if (ns) seen = ns;
		if (!na || !ns) goto out;
		alive[v->n - 1] = 1;
	}
	for (int i = 0; i < after.n; i++) {
		if (add_action(out, after.a[i], NULL)) goto out;
		after.a[i] = (OilAction){ 0 };
	}
	rc = 0;
out:
	oil_free(after.a, after.n);
	free(alive); free(seen);
	return rc;
}

int oil_actions(int nbuf, const char *const *dirs, const char *const *text, const size_t *len,
                OilAction **res, OilError **err, int *nerr)
{
	Out o = { 0 };
	Acts v = { 0 }, out = { 0 };
	int rc = -1;
	*res = NULL; *err = NULL; *nerr = 0;
	for (int b = 0; b < nbuf; b++) if (parse(&o, b, dirs[b], text[b], len[b])) goto done;
	if (o.nerr) { *err = o.err; *nerr = o.nerr; o.err = NULL; goto done; }
	/* the creates, in buffer and line order */
	for (int i = 0; i < o.n; i++) {
		Diff *d = &o.d[i];
		if (d->kind != D_NEW || d->id > 0) continue;
		/* nested names: foo/bar/baz makes the directories on the way */
		const char *base = d->dir;               /* the url so far */
		size_t u = strlen(d->dir) - 1;           /* without the trailing '/' */
		for (char *p = d->name, *z; p; p = z ? z + 1 : NULL) {
			z = strchr(p, '/');
			size_t k = z ? (size_t)(z - p) : strlen(p), o, c;
			if (!z && brace(p, k, 0, &o, &c)) {
				/* foo.{js,test.js}: one create per alternative, put in
				   every group (v:gsub("{[^}]+}", alt)) */
				for (const char *a = p + o + 1, *e;; a = e + 1) {
					e = memchr(a, ',', (size_t)(p + c - a));
					if (!e) e = p + c;
					char *url = alt(base, u, p, k, a, (size_t)(e - a));
					if (!url || add_action(&v, (OilAction){ OIL_CREATE, d->etype, url, NULL, d->link ? strdup(d->link) : NULL }, NULL)) { free(url); goto done; }
					if (e == p + c) break;
				}
				break;
			}
			char *url = alt(base, u, p, k, NULL, 0);
			if (!url || add_action(&v, (OilAction){ OIL_CREATE, z ? OIL_DIR : d->etype, url, NULL, !z && d->link ? strdup(d->link) : NULL }, &base)) { free(url); goto done; }
			u += 1 + k;
		}
	}
	/* then by id: moves (and copies) where the entry also went, deletes,
	   copies where it stayed */
	for (int id = 1; id < nE; id++) {
		int creates = 0, del = 0;
		for (int i = 0; i < o.n; i++) if (o.d[i].id == id) { if (o.d[i].kind == D_DELETE) del = 1; else creates++; }
		if (!creates && !del) continue;
		char *src = join(E[id].dir, E[id].name);
		if (!src) goto done;
		if (del && !creates) {
			if (add_action(&v, (OilAction){ OIL_DELETE, E[id].type, src, NULL, NULL }, NULL)) goto done;
			continue;
		}
		int k = 0;
		for (int i = 0; i < o.n; i++) {
			if (o.d[i].id != id || o.d[i].kind != D_NEW) continue;
			k++;
			int type = del && k == creates ? OIL_MOVE : OIL_COPY;
			if (add_action(&v, (OilAction){ type, E[id].type, strdup(src), join(o.d[i].dir, o.d[i].name), NULL }, NULL)) goto done;
		}
		free(src);
	}
	const char *msg = NULL;
	if (order(&v, &out, &msg)) {
		if (msg) { push_err(&o, msg, -1, -1); *err = o.err; *nerr = o.nerr; o.err = NULL; }
		goto done;
	}
	*res = out.a;
	rc = out.n;
	out.a = NULL; out.n = 0;
done:
	for (int i = 0; i < o.n; i++) { free(o.d[i].name); free(o.d[i].link); }
	free(o.d);
	free(o.err);
	oil_free(v.a, v.n);
	oil_free(out.a, out.n);
	return rc;
}

/* --- running the actions: adapters/files.lua's perform_action and fs.lua,
   one after another, stopping at the first error (process_actions); each
   one done is also made in the cache (cache.perform_action) --- */

/* libuv's name and message for an error (uv_err_name, uv_strerror), as
   oil shows them */
const char *oil_errname(int e)
{
	static const struct { int e; const char *s; } t[] = {
		{ EACCES, "EACCES: permission denied" }, { EBUSY, "EBUSY: resource busy or locked" },
		{ EEXIST, "EEXIST: file already exists" }, { EINVAL, "EINVAL: invalid argument" },
		{ EIO, "EIO: i/o error" }, { EISDIR, "EISDIR: illegal operation on a directory" },
		{ ELOOP, "ELOOP: too many symbolic links encountered" }, { EMLINK, "EMLINK: too many links" },
		{ ENAMETOOLONG, "ENAMETOOLONG: name too long" }, { ENOENT, "ENOENT: no such file or directory" },
		{ ENOSPC, "ENOSPC: no space left on device" }, { ENOTDIR, "ENOTDIR: not a directory" },
		{ ENOTEMPTY, "ENOTEMPTY: directory not empty" }, { EPERM, "EPERM: operation not permitted" },
		{ EROFS, "EROFS: read-only file system" }, { EXDEV, "EXDEV: cross-device link not permitted" },
	};
	for (size_t i = 0; i < sizeof t / sizeof *t; i++) if (t[i].e == e) return t[i].s;
	return strerror(e);
}

/* the failed call's error as luv words it: "NAME: message: path", or
   "...: path -> new path" for a call with two */
static char msg[8192];
static int fail(const char *p, const char *q)
{
	snprintf(msg, sizeof msg, "%s: %s%s%s", oil_errname(errno), p, q ? " -> " : "", q ? q : "");
	return -1;
}

static int rm_r(int type, const char *p)
{
	if (type != OIL_DIR) return unlink(p) ? fail(p, NULL) : 0;
	DIR *d = opendir(p);
	if (!d) return fail(p, NULL);
	int rc = 0;
	char q[4096];
	for (struct dirent *de; !rc && (de = readdir(d));) {
		if (!strcmp(de->d_name, ".") || !strcmp(de->d_name, "..")) continue;
		struct stat st;
		snprintf(q, sizeof q, "%s/%s", p, de->d_name);
		rc = lstat(q, &st) ? fail(q, NULL) : rm_r(S_ISDIR(st.st_mode) ? OIL_DIR : OIL_FILE, q);
	}
	closedir(d);
	return rc ? rc : rmdir(p) ? fail(p, NULL) : 0;
}

/* uv_fs_copyfile with excl: a new file with the source's bytes and mode */
#ifdef _WIN32
static int copyfile(const char *src, const char *dst)
{
	wchar_t w[PATH_MAX], v[PATH_MAX];
	return wpath(src, w) || wpath(dst, v) ? fail(src, dst) : !CopyFileW(w, v, TRUE) ? (werr(), fail(src, dst)) : 0;
}
#else
static int copyfile(const char *src, const char *dst)
{
	struct stat st;
	int in = open(src, O_RDONLY), out = -1, rc = -1;
	if (in < 0 || fstat(in, &st) || (out = open(dst, O_WRONLY | O_CREAT | O_EXCL, st.st_mode & 07777)) < 0) goto out;
	char b[65536];
	ssize_t n;
	while ((n = read(in, b, sizeof b)) > 0)
		for (ssize_t w = 0, k; w < n; w += k)
			if ((k = write(out, b + w, (size_t)(n - w))) < 0) goto out;
	rc = n < 0 || fchmod(out, st.st_mode & 07777) ? -1 : 0;
out:
	if (rc) fail(src, dst);
	if (in >= 0) close(in);
	if (out >= 0 && close(out) && !rc) rc = fail(src, dst);
	/* uv__fs_copyfile removes what it made when the copy fails (a
	   directory's read fails only after the new file is there) */
	if (rc && out >= 0) unlink(dst);
	return rc;
}
#endif

static int cp_r(int type, const char *src, const char *dst)
{
	char q[4096], r[4096];
	if (type == OIL_LINK) {
		ssize_t k = readlink(src, q, sizeof q - 1);
		if (k < 0) return fail(src, NULL);
		q[k] = 0;
		return symlink(q, dst) ? fail(q, dst) : 0;
	}
	if (type != OIL_DIR) return copyfile(src, dst);
	struct stat st;
	if (stat(src, &st)) return fail(src, NULL);
	if (mkdir(dst, st.st_mode & 07777)) return fail(dst, NULL);
	DIR *d = opendir(src);
	if (!d) return fail(src, NULL);
	int rc = 0;
	for (struct dirent *de; !rc && (de = readdir(d));) {
		if (!strcmp(de->d_name, ".") || !strcmp(de->d_name, "..")) continue;
		snprintf(q, sizeof q, "%s/%s", src, de->d_name);
		snprintf(r, sizeof r, "%s/%s", dst, de->d_name);
		rc = lstat(q, &st) ? fail(q, NULL) : cp_r(S_ISDIR(st.st_mode) ? OIL_DIR : S_ISLNK(st.st_mode) ? OIL_LINK : OIL_FILE, q, r);
	}
	closedir(d);
	return rc;
}

static int run(const OilAction *a)
{
	switch (a->type) {
	case OIL_CREATE:
		if (a->etype == OIL_DIR) return mkdir(a->src, 0755) && errno != EEXIST ? fail(a->src, NULL) : 0;
		if (a->etype == OIL_LINK && a->link) return symlink(a->link, a->src) ? fail(a->link, a->src) : 0;
		int fd = open(a->src, O_WRONLY | O_CREAT | O_APPEND, 0644);
		return fd < 0 || close(fd) ? fail(a->src, NULL) : 0;
	case OIL_DELETE: return rm_r(a->etype, a->src);
	/* recursive_move: a rename, or else (another device, but any error
	   does it) a copy and a delete */
	case OIL_MOVE: return move(a->src, a->dst) && (cp_r(a->etype, a->src, a->dst) || rm_r(a->etype, a->src)) ? -1 : 0;
	default: return cp_r(a->etype, a->src, a->dst);
	}
}

/* "/a/b/c" as "/a/b/" and "c" in p */
static const char *split(const char *path, char *p, size_t cap)
{
	const char *s = strrchr(path, '/');
	snprintf(p, cap, "%.*s", (int)(s - path + 1), path);
	return s + 1;
}

static int cache_do(const OilAction *a)
{
	char d[4096], s[4096];
	const char *n = split(a->type == OIL_COPY ? a->dst : a->src, d, sizeof d);
	int i = find(d, n, strlen(n));
	if (a->type == OIL_CREATE || a->type == OIL_COPY) return i > 0 || oil_entry(d, n, a->etype, NULL, 0) > 0 ? 0 : -1;
	if (i < 0) return 0;
	if (a->type == OIL_DELETE) { free(E[i].dir); E[i].dir = NULL; return 0; }
	/* a move: the entry goes, metadata cleared */
	n = split(a->dst, s, sizeof s);
	char *dir = strdup(s), *name = strdup(n);
	if (!dir || !name) { free(dir); free(name); return -1; }
	free(E[i].dir); free(E[i].name); free(E[i].link);
	E[i].dir = dir; E[i].name = name; E[i].link = NULL; E[i].linkdir = 0;
	return 0;
}

const char *oil_apply(const OilAction *a, int n, int *done)
{
	for (*done = 0; *done < n; ++*done) {
		if (run(&a[*done])) return msg;
		if (cache_do(&a[*done])) return "out of memory";
	}
	return NULL;
}

/* util.update_moved_buffers: a buffer's path after move a, in place; 1 if
   it moved.  oil compares a directory's path as a bare prefix, so moving
   "a" would rename the buffer of "ab/" too; this takes "a/" only. */
int oil_follow(const OilAction *a, char *path, size_t cap)
{
	size_t n = strlen(a->src);
	if (a->type != OIL_MOVE || strncmp(path, a->src, n) || (path[n] && (a->etype != OIL_DIR || path[n] != '/'))) return 0;
	char t[4096];
	snprintf(t, sizeof t, "%s%s", a->dst, path + n);
	snprintf(path, cap, "%s", t);
	return 1;
}

/* --- the buffer "oil:///abs/dir/" (view.lua), its maps (actions.lua,
   my-nvim's q) and its save (init.lua's BufWriteCmd) --- */

/* an oil buffer's directory, NULL for any other buffer */
static const char *dir_of(const Buf *b) { return b->path && !strncmp(b->path, "oil://", 6) ? b->path + 6 : NULL; }

/* watch_for_changes while shown, the watch taken before the read so no
   change falls between; its first look reads b (tools_watch).  0, or -1
   with no watch: oil's drive list (/ on Windows) has none. */
static int watch(Editor *e, Buf *b)
{
	const char *d = dir_of(b);
	char os[PATH_MAX];
	os_path(d, os, sizeof os);
#ifdef _WIN32
	if (!d[1]) return -1;
#endif
	return core_buf_watch(e, b, os);
}

/* constrain_cursor "editable": never left of the name */
static void constrain(Editor *e)
{
	/* CursorMoved and ModeChanged: in Insert mode only when entering it */
	static int was;
	int typing = e->mode == MODE_INSERT && was == MODE_INSERT;
	was = e->mode;
	if (!dir_of(e->buf) || e->mode == MODE_CMDLINE || typing) return;
	size_t n, q;
	const char *l = (const char *)core_line(e, e->win->line, &n);
	if (oil_head(l, n, &q) >= 0 && e->win->col < q) core_goto(e, e->win->line, q);
}

void tools_moved(Editor *e)
{
	/* oil_dirty: a hidden buffer gives its watch back (a Windows watch is
	   one of 64 handles) and is read when shown again */
	for (Buf *b = e->bufs; b; b = b->next)
		if (dir_of(b) && (b->watch >= 0) != (core_buf_nwindows(e, b) > 0)) b->watch >= 0 ? core_buf_watch(e, b, NULL) : watch(e, b);
	constrain(e);
}

/* render_buffer: the directory from the cache (read again first if
   fetch; fetch 2 leaves a buffer that would not change as it is), the
   cursor on the entry called name if it is there (view.lua's
   last_cursor_entry), else on the line it was on.  A fill drops the undo
   history, as oil's undolevels -1 around it does. */
static int render(Editor *e, Buf *b, const char *name, int fetch)
{
	const char *d = dir_of(b);
	char *s;
	size_t n, line = SIZE_MAX, q;
	if (fetch && oil_list(d)) core_msg(e, "%s: %s", oil_errname(errno), d);
	if (oil_render(d, &s, &n)) { core_msg(e, "out of memory"); return -1; }
	if (fetch == 2 && text_len(b->text) == n && text_has(b->text, 0, s, n)) { free(s); return 0; }
	for (size_t p = 0, l = 0, k; name && line == SIZE_MAX && p < n; p += k + 1, l++) {
		k = strcspn(s + p, "\n");
		long v = oil_head(s + p, k, &q);
		if (v > 0 && !strcmp(E[v].name, name)) line = l;
	}
	core_buf_fill(e, b, s, n, line);
	free(s);
	/* not tools_moved: its watches wait for the key, so a first look
	   (core_buf_watch) never renders inside another */
	if (e->buf == b) constrain(e);
	return 0;
}

/* watch_for_changes (view.lua): a directory changed on disk.  An oil
   buffer on screen (only those are watched) is read again, the cursor on
   the entry and column it was on, which oil leaves to the line; a modified
   one stays until u takes its edits back (Davy, 2026-12-23).  On Linux the watch is every directory's, so a listing that
   is the same is left as it is. */
static void refresh(Editor *e, Buf *b)
{
	char name[PATH_MAX] = "";
	size_t n = 0, q = 0, off = 0;
	const char *l = b == e->buf ? (const char *)core_line(e, e->win->line, &n) : NULL;
	long v = l ? oil_head(l, n, &q) : 0;
	if (v > 0) snprintf(name, sizeof name, "%s", E[v].name), off = e->win->col > q ? e->win->col - q : 0;
	render(e, b, *name ? name : NULL, 2);
	if (v > 0 && (l = (const char *)core_line(e, e->win->line, &n)) && oil_head(l, n, &q) > 0) core_goto(e, e->win->line, q + off);
}

void tools_watch(Editor *e, int fd)
{
	for (Buf *b = e->bufs; b; b = b->next)
		if (b->watch == fd && dir_of(b) && !(b->changed = 2 * core_modified(b))) refresh(e, b);   /* 2: missed, no W11 */
}

/* w:oil_original_buffer, for q: what a window showed before oil */
typedef struct { const Win *w; int nr; } Orig;
static Orig orig[16];
static int norig;

/* this window's newest, if that buffer is still there */
static Buf *orig_of(Editor *e)
{
	for (int k = 1; k <= 16 && k <= norig; k++) {
		const Orig *o = &orig[(norig - k) % 16];
		if (o->w == e->win) return core_buf_find(e, o->nr);
	}
	return NULL;
}

static int show(Editor *e, const char *d, const char *name)
{
	char url[PATH_MAX + 8];
	snprintf(url, sizeof url, "oil://%s", d);
	Buf *b = e->bufs;
	while (b && !(b->path && !strcmp(b->path, url))) b = b->next;
	if (!dir_of(e->buf)) orig[norig++ % 16] = (Orig){ e->win, e->buf->nr };
	if (b ? core_buf_enter(e, b) : core_edit_file(e, "", 0)) return -1;
	b = e->buf;
	/* BufEnter: the alternate file is the buffer before oil */
	Buf *o = orig_of(e);
	if (o) e->win->alt = o;
	if (!b->path) {
		if (!(b->path = b->full = strdup(url))) { core_msg(e, "out of memory"); return -1; }
		b->syn = syntax_open(url, b->text);
		b->concealcursor = "nvic";
	} else if (core_modified(b)) return 0;   /* a changed one stays as it is */
	/* read (:e reads again), unless a new watch's first look just did */
	return render(e, b, name, !(b->watch < 0 && !watch(e, b)));
}

int tools_oil(Editor *e, const char *dir)
{
	char d[PATH_MAX + 1], name[PATH_MAX] = "", full[PATH_MAX];
	const char *cur = dir_of(e->buf), *f = cur ? cur : e->buf->full, *s;
	if (f && !cur) posix_path(f, full, sizeof full), f = full;
	if (dir) posix_path(dir, d, sizeof d - 1);
	else if (cur && !cur[1]) strcpy(d, "/");   /* above / is / (oil's parse_url) */
	else if (f && (s = strrchr(f, '/')) && (s[1] || s > f)) {
		/* get_buffer_parent_url: above an oil buffer's directory, a file's
		   own; the cursor goes to the name it came from */
		size_t k = strlen(f) - (cur && f[1]);   /* "/a/b/": "/a/b" */
		for (s = f + k; s > f && s[-1] != '/'; s--) {}
		snprintf(name, sizeof name, "%.*s", (int)(f + k - s), s);
		snprintf(d, sizeof d - 1, "%.*s", (int)(s - f), f);
	} else if (!getcwd(d, sizeof d - 1)) { core_msg(e, "%s", oil_errname(errno)); return -1; }
	size_t k = strlen(d);
	if (!k || d[k - 1] != '/') d[k] = '/', d[k + 1] = 0;
	return show(e, d, name);
}

/* the actions waiting for an answer in confirmation.lua's float, or a
   changed buffer to drop on C-l (refresh's "Discard changes?") */
static struct { OilAction *a; int n; Buf *discard; } C;
static char **fl;
static int nfl, wfl, top;

/* fs.shorten_path: under the cwd relative, else under ~ as ~/, whichever is shorter */
static void short_path(char *out, size_t cap, const char *p, int dir)
{
	char cwd[PATH_MAX], h[PATH_MAX] = "", t[2 * PATH_MAX];
	const char *r = p, *home = getenv("HOME");
#ifdef _WIN32
	if (!home) home = getenv("USERPROFILE");   /* uv_os_homedir */
#endif
	size_t n = strlen(p), k;
	if (home) posix_path(home, h, sizeof h);
	if (getcwd(cwd, sizeof cwd) && (r = path_rel(cwd, strlen(cwd), p, &n)) == p) n = strlen(p);
	if (!n) r = ".", n = 1;
	if ((k = strlen(h)) && !strncmp(p, h, k) && (p[k] == '/' || !p[k]) && (r == p || strlen(p) - k + 1 < n))
		snprintf(t, sizeof t, "~%s%s", p + k, dir ? "/" : "");
	else snprintf(t, sizeof t, "%.*s%s", (int)n, r, dir ? "/" : "");
	os_path(t, out, cap);
}

/* the open files move a moved go with it, unsaved text and all, and the
   directories listed (util.update_moved_buffers) */
static void follow(Editor *e, const OilAction *a)
{
	char p[PATH_MAX], url[PATH_MAX + 6];
	for (Buf *x = e->bufs; x; x = x->next) {
		const char *d = dir_of(x);
		if (!x->path || (!d && !x->text)) continue;
		posix_path(d ? d : x->full, p, sizeof p);
		if (!oil_follow(a, p, sizeof p)) continue;
		if (!d) os_path(p, url, sizeof url), core_buf_rename(e, x, url);
		else {
			char *u = (snprintf(url, sizeof url, "oil://%s", p), strdup(url));
			if (!u) continue;
			core_buf_watch(e, x, NULL);
			free(x->path);
			x->path = x->full = u;
			watch(e, x);
		}
	}
}

/* the answer: y runs the actions and shows every oil buffer from the
   cache again (rerender_all_oil_buffers), n keeps the edits */
static void answer(Editor *e, int yes)
{
	if (C.discard && yes) render(e, C.discard, NULL, 1);
	if (C.n && yes) {
		const char *err = NULL;
		/* a change not read yet is marked before a move hides whose it is
		   (Reload.lean); on Linux one fd serves every buffer */
		int fd = -1;
		for (Buf *x = e->bufs; x; x = x->next) if (x->watch >= 0 && x->watch != fd) core_watch(e, fd = x->watch);
		for (int i = 0, done; i < C.n && !err; i++) {
			err = oil_apply(&C.a[i], 1, &done);
			if (done) follow(e, &C.a[i]);
		}
		for (Buf *x = e->bufs; x; x = x->next) if (dir_of(x)) render(e, x, NULL, 0);
		if (err) core_msg(e, "%s", err);
	}
	oil_free(C.a, C.n);
	while (nfl) free(fl[--nfl]);
	free(fl);
	fl = NULL; C.a = NULL; C.n = 0; C.discard = NULL;
	core_changed = 1;
}

/* the float's lines (confirmation.lua): the actions as render_action
   words them, made once when it opens; top is the first one shown, as
   j and k scroll oil's float */
static void float_lines(Editor *e)
{
	nfl = top = 0, wfl = 22;
	if (!(fl = calloc((size_t)C.n + 1, sizeof *fl)) || (C.discard && !(fl[nfl++] = strdup("Discard changes?")))) goto oom;
	for (int i = 0; i < C.n; i++) {
		const OilAction *a = &C.a[i];
		char s[PATH_MAX + 2], t[PATH_MAX + 2];
		static const char *const verb[] = { ['c'] = "CREATE", ['d'] = "DELETE", ['m'] = "  MOVE", ['y'] = "  COPY" };
		short_path(s, sizeof s, a->src, a->etype == OIL_DIR);
		if (a->dst) short_path(t, sizeof t, a->dst, a->etype == OIL_DIR);
		const char *to = a->dst ? t : a->link ? a->link : "";
		size_t n = strlen(s) + strlen(to) + 12;
		if (!(fl[nfl] = malloc(n))) goto oom;
		snprintf(fl[nfl++], n, "%s %s%s%s", verb[a->type], s, *to ? " -> " : "", to);
	}
	for (int i = 0; i < nfl; i++) {
		int w = grid_width(fl[i], strlen(fl[i])) + 2;
		if (w > wfl) wfl = w;
	}
	core_changed = 1;
	return;
oom:
	answer(e, 0);
	core_msg(e, "out of memory");
}

/* try_write_changes: the actions of every changed oil buffer at once */
int tools_write(Editor *e, Buf *b)
{
	(void)b;
	int nb = 0, nerr = 0;
	for (Buf *x = e->bufs; x; x = x->next) nb += dir_of(x) && core_modified(x);
	Buf **bs = calloc((size_t)nb + 1, sizeof *bs);
	const char **dirs = calloc((size_t)nb + 1, sizeof *dirs);
	char **text = calloc((size_t)nb + 1, sizeof *text);
	size_t *len = calloc((size_t)nb + 1, sizeof *len);
	OilError *err = NULL;
	int n = -1, i = 0;
	if (bs && dirs && text && len) {
		for (Buf *x = e->bufs; x; x = x->next)
			if (dir_of(x) && core_modified(x)) {
				bs[i] = x; dirs[i] = dir_of(x); len[i] = text_len(x->text);
				if (!(text[i] = malloc(len[i] + 1))) break;
				text_read(x->text, 0, text[i], len[i]);
				i++;
			}
		if (i == nb) n = oil_actions(nb, dirs, (const char *const *)text, len, &C.a, &err, &nerr);
	}
	if (n < 0 && nerr) {
		/* to the first error, in this buffer if it has one; an order
		   that cannot be (buf -1) is in none */
		int k = 0;
		while (k < nerr && (err[k].buf < 0 || bs[err[k].buf] != e->buf)) k++;
		if (k == nerr) k = 0;
		if (err[k].buf >= 0 && !core_buf_enter(e, bs[err[k].buf])) core_goto(e, (size_t)err[k].line, 0);
		core_msg(e, "%s", err[k].msg);
	} else if (n < 0) core_msg(e, "out of memory");
	else if (!n) for (int j = 0; j < nb; j++) render(e, bs[j], NULL, 0);
	else C.n = n, float_lines(e);
	free(err);
	while (i--) free(text[i]);
	free(bs); free(dirs); free(text); free(len);
	return n < 0 ? -1 : 0;
}

/* select: Enter here, C-s in a vertical split, C-h a split, C-t a new
   frame; a line not saved yet saves first (prompt_save_on_select_new_entry) */
static void open_entry(Editor *e, int k)
{
	size_t n, q;
	const char *l = (const char *)core_line(e, e->win->line, &n), *d = dir_of(e->buf);
	long v = oil_head(l, n, &q);
	char *name = v >= 0 ? trim(l + q, n - q) : NULL, *to = name ? strstr(name, " -> ") : NULL;
	if (to) *to = 0;   /* a link's name, without its target */
	if (name) parsedir(name);
	int same = v == 0 || (v > 0 && v < nE && E[v].dir && name && !strcmp(E[v].dir, d) && !strcmp(E[v].name, name));
	if (!same) { free(name); if (v < -1 || n) tools_write(e, e->buf); return; }
	char p[PATH_MAX + 1];
	int isdir = !v || E[v].type == OIL_DIR || E[v].linkdir;
	snprintf(p, sizeof p, "%s%s%s", d, v ? name : "", isdir ? "/" : "");
	free(name);
	if (k == 19 || k == 8 ? core_split(e, k == 19, 0) : k == 20 ? core_tabnew(e, NULL) : 0) return;
	if (!v) tools_oil(e, NULL);
	else if (isdir) show(e, p, NULL);
	else {
		char o[PATH_MAX + 1];
		os_path(p, o, sizeof o);
		core_edit_file(e, o, 0);
	}
}

/* actions.close: back to the buffer before oil, else :bprev and the oil
   buffer deleted */
static void close_oil(Editor *e)
{
	int nr = e->buf->nr;
	Buf *o = orig_of(e);
	if (o) { core_buf_enter(e, o); return; }
	if (!core_buf_next(e, -1) && e->buf->nr == nr) core_edit_file(e, "", 1);
	core_buf_delete(e, nr, 1);
}

int tools_oil_key(Editor *e, int k)
{
	if (C.n || C.discard) {
		int c = k > 0 && k < 128 ? k : 1;   /* strchr finds a NUL too */
		if (strchr("yYoO", c)) answer(e, 1);
		else if (strchr("nNcCq", c) || k == KEY_ESC || k == KEY_CTRL_C) answer(e, 0);
		else if (c == 'j' || c == 'k') top += c == 'j' ? 1 : -1, core_changed = 1;
		return 1;
	}
	char cwd[PATH_MAX];
	if (!dir_of(e->buf) || e->mode != MODE_NORMAL || e->ks.visual) return 0;
	switch (k) {
	case KEY_ENTER: case 19: case 8: case 20: open_entry(e, k); return 1;
	case 'q': case KEY_CTRL_C: close_oil(e); return 1;
	case 12:   /* C-l refresh */
		if (core_modified(e->buf)) C.discard = e->buf, float_lines(e);
		else render(e, e->buf, NULL, 1);
		return 1;
	case '_': return getcwd(cwd, sizeof cwd) ? tools_oil(e, cwd) : 0, 1;
	}
	return 0;
}

/* the float over the windows, its lines then [Y]es and [N]o, centred;
   lines past its height scroll, the title says where */
void oil_draw(Editor *e, Grid *g)
{
	if (!C.n && !C.discard) return;
	int w = wfl < e->cols - 2 ? wfl : e->cols - 2, h = nfl + 4 < e->rows - 1 ? nfl + 4 : e->rows - 1, n = h - 4;
	top = top < nfl - n ? top : nfl - n;
	top = top > 0 ? top : 0;
	Box b = { (e->rows - 1 - h) / 2, (e->cols - w - 2) / 2, h, w + 2 };
	char t[64];
	snprintf(t, sizeof t, "%d-%d of %d, j k", top + 1, top + n, nfl);
	grid_blank(g, b.y, b.x, b.h, b.w);
	box_border(g, b, n < nfl ? t : NULL);
	for (int i = 0; i < n; i++) grid_puts(g, b.y + 1 + i, b.x + 1, b.x + b.w - 1, fl[top + i], strlen(fl[top + i]), ATTR_NONE, FACE_NONE);
	static const char yn[] = "[Y]es    [N]o";
	grid_puts(g, b.y + h - 2, b.x + 1 + (w - (int)sizeof yn + 1) / 2, b.x + b.w - 1, yn, sizeof yn - 1, ATTR_NONE, FACE_NONE);
}
