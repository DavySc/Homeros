/* file.h and the core's save path: bytes survive a load and save unchanged
   (no final newline, CRLF, a BOM, invalid UTF-8, an empty file); an outside
   change since load is never overwritten unasked (Save.tla Check); :w!
   overwrites; the temp file never stays behind; file_crlf strips mixed ends; file_root finds the project, file_cargo a Rust one; file_remove removes; mode and symlinks kept; a new
   file follows the umask; the empty buffer writes nothing. */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "check.h"
#include "core.h"

static char dir[] = "/tmp/homeros-test-XXXXXX", path[256];

static void put(const char *p, const char *s, size_t n)
{
	int fd = open(p, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	CHECK(fd >= 0 && write(fd, s, n) == (ssize_t)n);
	close(fd);
}

static int is(const char *p, const char *s, size_t n)
{
	char b[256];
	int fd = open(p, O_RDONLY);
	if (fd < 0) return n == (size_t)-1;
	ssize_t r = read(fd, b, sizeof b);
	close(fd);
	return r == (ssize_t)n && !memcmp(b, s, n);
}

static int only_one_file(void)
{
	int k = 0;
	DIR *d = opendir(dir);
	for (struct dirent *x; (x = readdir(d));) k += x->d_name[0] != '.' || x->d_name[1] == 'h';
	closedir(d);
	return k == 1;
}

static void roundtrip(const char *s, size_t n)
{
	Editor e;
	put(path, s, n);
	CHECK(!core_open(&e, path));
	CHECK(!core_write(&e, e.buf, 0));
	CHECK(is(path, s, n));
	CHECK(only_one_file());
	core_free(&e);
}

int main(void)
{
	Editor e;
	CHECK(mkdtemp(dir));
	snprintf(path, sizeof path, "%s/f.txt", dir);

	/* stdpath(): the XDG variable, else its default under $HOME (package 11's, agreed by thread 0) */
	char f[256], *x = getenv("XDG_CONFIG_HOME"), *h = getenv("HOME");
	setenv("XDG_CONFIG_HOME", "/c", 1);
	file_stdpath(f, sizeof f, 2, "/s.md");
	CHECK(!strcmp(f, "/c/homeros/s.md"));
	setenv("XDG_CONFIG_HOME", "", 1);
	setenv("HOME", "/h", 1);
	file_stdpath(f, sizeof f, 2, "/s.md");
	CHECK(!strcmp(f, "/h/.config/homeros/s.md"));
	if (x) setenv("XDG_CONFIG_HOME", x, 1); else unsetenv("XDG_CONFIG_HOME");
	if (h) setenv("HOME", h, 1);

	roundtrip("a\nb\n", 4);
	roundtrip("a\nb", 3);                              /* no final newline */
	roundtrip("a\r\nb\r\n", 6);                        /* CRLF */
	roundtrip("\xef\xbb\xbfx\n", 5);                   /* BOM */
	roundtrip("\xff\xfe\x80 \xc3\n", 6);               /* invalid UTF-8 */
	roundtrip("", 0);                                  /* empty stays empty */

	/* an edit to a file without a final newline keeps it without one */
	put(path, "ab", 2);
	CHECK(!core_open(&e, path) && !core_edit(&e, 0, 0, "x", 1) && !core_write(&e, e.buf, 0));
	CHECK(is(path, "xab", 3));
	core_free(&e);

	/* a new file gets lines ending in newlines, as Vim writes them, and the
	   mode open(O_CREAT, 0666) would give */
	unlink(path);
	mode_t mask = umask(022);
	CHECK(!core_open(&e, path) && !e.buf->id.exists);
	CHECK(!core_edit(&e, 0, 0, "hi", 2) && !core_write(&e, e.buf, 0) && is(path, "hi\n", 3));
	struct stat st;
	CHECK(!stat(path, &st) && (st.st_mode & 0777) == 0644);
	umask(mask);
	/* deleting every line leaves the empty buffer, which writes 0 bytes */
	CHECK(!core_delete_lines(&e, 0, 1) && !core_write(&e, e.buf, 0) && is(path, "", 0));
	core_free(&e);

	/* outside change after load: refused, file untouched; then :w! wins */
	put(path, "one\n", 4);
	CHECK(!core_open(&e, path));
	usleep(10000);
	put(path, "outside\n", 8);
	CHECK(!core_edit(&e, 0, 0, "X", 1));
	CHECK(core_write(&e, e.buf, 0) == -1 && is(path, "outside\n", 8) && core_modified(e.buf));
	CHECK(!core_write(&e, e.buf, 1) && is(path, "Xone\n", 5) && !core_modified(e.buf));
	/* an outside program replacing the file by rename is seen too */
	char other[300];
	snprintf(other, sizeof other, "%s/g", dir);
	put(other, "renamed in\n", 11);
	CHECK(!rename(other, path));
	CHECK(!core_edit(&e, 0, 1, "", 0));
	CHECK(core_write(&e, e.buf, 0) == -1 && is(path, "renamed in\n", 11));
	core_free(&e);
	CHECK(only_one_file());

	/* mode kept; a symlink keeps pointing at the file it names */
	chmod(path, 0600);
	CHECK(!core_open(&e, path) && !core_edit(&e, 0, 0, "m", 1) && !core_write(&e, e.buf, 0));
	CHECK(!stat(path, &st) && (st.st_mode & 0777) == 0600);
	core_free(&e);
	char link[300];
	snprintf(link, sizeof link, "%s/link", dir);
	CHECK(!symlink(path, link));
	CHECK(!core_open(&e, link) && !core_edit(&e, 0, 0, "s", 1) && !core_write(&e, e.buf, 0));
	CHECK(!lstat(link, &st) && S_ISLNK(st.st_mode) && is(path, "smrenamed in\n", 13));
	core_free(&e);

	/* file_crlf: every CR before a LF goes, mixed ends or not; a lone CR and
	   a final CR stay */
	char m[] = "a\r\nb\nc\rd\r\n\r";
	CHECK(file_crlf(m, sizeof m - 1) == 9 && !memcmp(m, "a\nb\nc\rd\n\r", 9));

	/* file_root: the nearest directory above with a mark, else the file's
	   own (-1) */
	char d[300], r[PATH_MAX];
	const char *const git[] = { ".git", NULL }, *const none[] = { ".none", NULL };
	snprintf(d, sizeof d, "%s/p/.git/x", dir);
	file_mkdirs(d);
	snprintf(d, sizeof d, "%s/p/a/b/f.c", dir);
	file_mkdirs(d);
	CHECK(file_root(d, git, r) == 0 && !strncmp(r, dir, strlen(dir)) && !strcmp(r + strlen(dir), "/p"));
	CHECK(file_root(d, none, r) == -1 && !strcmp(r + strlen(dir), "/p/a/b"));
	/* file_cargo: the outermost [workspace] above, else the nearest
	   Cargo.toml, else rust-project.json, else the file's folder; the
	   edition read as conform.nvim's; 1 for a flake.nix at that root
	   outside a Nix shell */
	char ed[8], mf[300];
	const char *rel[] = { "/p/Cargo.toml", "/p/a/Cargo.toml", "/p/a/b/Cargo.toml", "/p/a/rust-project.json", "/p/flake.nix" };
	snprintf(d, sizeof d, "%s/p/a/b/f.rs", dir);
	unsetenv("IN_NIX_SHELL");
	CHECK(file_cargo(d, r, ed) == 0 && !strcmp(r + strlen(dir), "/p/a/b") && !strcmp(ed, "2021"));
	snprintf(mf, sizeof mf, "%s%s", dir, rel[3]);
	put(mf, "{}", strlen("{}"));
	CHECK(file_cargo(d, r, ed) == 0 && !strcmp(r + strlen(dir), "/p/a"));
	snprintf(mf, sizeof mf, "%s%s", dir, rel[2]);
	put(mf, "[package]\nedition.workspace = true\n", strlen("[package]\nedition.workspace = true\n"));
	CHECK(file_cargo(d, r, ed) == 0 && !strcmp(r + strlen(dir), "/p/a/b") && !strcmp(ed, "2021"));
	snprintf(mf, sizeof mf, "%s%s", dir, rel[1]);
	put(mf, "[workspace]\n[workspace.package]\nedition = \"2018\"\n", strlen("[workspace]\n[workspace.package]\nedition = \"2018\"\n"));
	snprintf(mf, sizeof mf, "%s%s", dir, rel[0]);
	put(mf, "[package]\nedition = \"2024\"\n", strlen("[package]\nedition = \"2024\"\n"));
	CHECK(file_cargo(d, r, ed) == 0 && !strcmp(r + strlen(dir), "/p/a") && !strcmp(ed, "2018"));
	snprintf(mf, sizeof mf, "%s%s", dir, rel[2]);   /* no edition line: on up, as conform */
	put(mf, "[package]\nname = \"b\"\n", strlen("[package]\nname = \"b\"\n"));
	CHECK(file_cargo(d, r, ed) == 0 && !strcmp(ed, "2018"));
	snprintf(mf, sizeof mf, "%s%s", dir, rel[0]);
	put(mf, "[workspace]\n", strlen("[workspace]\n"));
	snprintf(mf, sizeof mf, "%s%s", dir, rel[4]);
	put(mf, "{}", strlen("{}"));
	CHECK(file_cargo(d, r, ed) == 1 && !strcmp(r + strlen(dir), "/p") && !strcmp(ed, "2018"));
	setenv("IN_NIX_SHELL", "impure", 1);
	CHECK(file_cargo(d, r, ed) == 0);
	unsetenv("IN_NIX_SHELL");
	for (int i = 0; i < 5; i++) snprintf(mf, sizeof mf, "%s%s", dir, rel[i]), unlink(mf);
	snprintf(d, sizeof d, "%s/p/.git", dir);
	rmdir(d);
	snprintf(d, sizeof d, "%s/p/a/b", dir);
	rmdir(d);
	snprintf(d, sizeof d, "%s/p/a", dir);
	rmdir(d);
	snprintf(d, sizeof d, "%s/p", dir);
	rmdir(d);

	/* file_remove: gone after, and a missing file is ENOENT */
	CHECK(!file_remove(link) && lstat(link, &st) && errno == ENOENT);
	CHECK(file_remove(link) == -1 && errno == ENOENT);
	unlink(path);
	rmdir(dir);
	puts("test_file: byte-exact round trips, outside changes refused, :w! overwrites, no temp left");
	return 0;
}
