#ifndef _WIN32   /* win.c is the Windows twin */
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <libgen.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#include "state.h"

void file_stdpath(char *f, size_t n, int which, const char *name)
{
	static const char *const var[] = { "XDG_DATA_HOME", "XDG_STATE_HOME", "XDG_CONFIG_HOME" };
	static const char *const dir[] = { ".local/share", ".local/state", ".config" };
	const char *d = getenv(var[which]), *h = getenv("HOME");
	if (d && *d) snprintf(f, n, "%s/homeros%s", d, name);
	else snprintf(f, n, "%s/%s/homeros%s", h ? h : "", dir[which], name);
}

void file_mkdirs(char *f)
{
	for (char *p = strchr(f + 1, '/'); p; p = strchr(p + 1, '/')) {
		*p = 0;
		mkdir(f, 0700);
		*p = '/';
	}
}

int file_full(const char *path, char *out)
{
	char dir[PATH_MAX], d[PATH_MAX];
	const char *slash = strrchr(path, '/'), *base = slash ? slash + 1 : path;
	size_t dn = slash ? (size_t)(slash - path) + !(slash - path) : 1;
	if (dn >= sizeof dir) { errno = ENAMETOOLONG; return -1; }
	memcpy(dir, slash ? path : ".", dn);
	dir[dn] = 0;
	if (!realpath(dir, d)) return -1;
	int k = snprintf(out, PATH_MAX, "%s/%s", strcmp(d, "/") ? d : "", base);
	if (k < 0 || k >= PATH_MAX) { errno = ENAMETOOLONG; return -1; }
	return 0;
}

int state_open(const char *kind, const char *abs, char *out, size_t outsz, int flags)
{
	if (state_name(kind, abs, out, outsz)) return -1;
	int fd = open(out, flags | O_CLOEXEC, 0600);
	if (fd >= 0 || errno != ENOENT) return fd;
	/* only the first time: mkdir -p, private, since the journal holds unsaved text */
	file_mkdirs(out);
	return open(out, flags | O_CLOEXEC, 0600);
}

void name_copy(char *out, size_t n, const char *name) { snprintf(out, n, "%s", name); }

int state_backup(const char *abs, char *out, size_t outsz)
{
	char name[PATH_MAX + 16];
	int b;
	name_copy(name, sizeof name, abs);
	for (unsigned k = 1; (b = state_open("backup", name, out, outsz, O_WRONLY | O_CREAT | O_EXCL)) < 0 && errno == EEXIST; k++)
		snprintf(name, sizeof name, "%s.%u", abs, k);
	return b;
}

int file_temp(const char *path, char *tmp, size_t n)
{
	/* dirname() and basename() may return static storage or change their
	   argument, so each works on its own copy and its result is used */
	char dir[PATH_MAX], base[PATH_MAX];
	strcpy(dir, path);
	strcpy(base, path);
	const char *d = dirname(dir);
	snprintf(tmp, n, "%s/.%s.homeros-XXXXXX", d, basename(base));
	return mkstemp(tmp);
}

int state_sync_dir(const char *name)
{
	char d[PATH_MAX];
	snprintf(d, sizeof d, "%s", name);
	int fd = open(dirname(d), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
	if (fd < 0) return errno == EACCES ? 0 : -1;
	/* a file system that syncs no directory: a save works there as Neovim's
	   does, without the promise (which ones answer what: DESIGN.md) */
	int r = fsync(fd) && errno != EINVAL && errno != ENOTSUP && errno != ENOSYS ? -1 : 0;
	close(fd);
	return r;
}

int file_real(const char *path, char *out)
{
	/* a new file (or a dangling link): its directory exists */
	if (realpath(path, out)) return 0;
	if (errno != ENOENT) return -1;
	if (!file_full(path, out)) return 0;
	/* its directory is gone: what a crash left of the file is still here */
	return errno == ENOENT && *path == '/' && strlen(path) < PATH_MAX ? strcpy(out, path), 0 : -1;
}

void state_each(const char *kind, void (*fn)(void *ctx, const char *name), void *ctx)
{
	char d[PATH_MAX];
	DIR *o = state_name(kind, "", d, sizeof d) ? NULL : opendir(d);
	for (struct dirent *f; o && (f = readdir(o));) if (*f->d_name != '.') fn(ctx, f->d_name);
	if (o) closedir(o);
}

int state_lock(int fd, const char *name, long long *size, int look)
{
	struct stat a, b;
	/* a lock, not the file's presence, says another editor is live: a
	   crashed one's lock went with its process */
	if (flock(fd, (look ? LOCK_SH : LOCK_EX) | LOCK_NB)) return -1;
	if (look) flock(fd, LOCK_UN);
	/* the holder before us may have removed the name meanwhile */
	if (fstat(fd, &a) || stat(name, &b) || a.st_ino != b.st_ino || a.st_dev != b.st_dev) return 1;
	*size = a.st_size;
	return 0;
}

int file_remove(const char *path) { return unlink(path); }

void state_close(int fd, const char *name)
{
	file_remove(name);
	close(fd);
}
#endif
