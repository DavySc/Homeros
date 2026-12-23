/* remove() against unlink() (file_remove on POSIX) on what the three
   callers can meet: result and errno, side by side */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
static void mk(const char *k, const char *p)
{
	if (!strcmp(k, "file")) close(open(p, O_CREAT | O_WRONLY, 0600));
	else if (!strcmp(k, "dir")) mkdir(p, 0700);
	else if (!strcmp(k, "fulldir")) { char q[64]; mkdir(p, 0700); snprintf(q, sizeof q, "%s/x", p); close(open(q, O_CREAT | O_WRONLY, 0600)); }
	else if (!strcmp(k, "link")) { if (symlink("nowhere", p)) {} }
	else if (!strcmp(k, "rofile")) close(open(p, O_CREAT | O_WRONLY, 0400));
}
int main(void)
{
	static const char *const kind[] = { "file", "missing", "dir", "fulldir", "link", "rofile", "toolong", "notdir" };
	int bad = 0;
	if (system("rm -rf t && mkdir t")) return 2;
	close(open("t/plain", O_CREAT | O_WRONLY, 0600));
	for (size_t i = 0; i < sizeof kind / sizeof *kind; i++) {
		int r[2], e[2], left[2];
		for (int w = 0; w < 2; w++) {
			char p[5000];
			if (!strcmp(kind[i], "toolong")) { memset(p, 'a', 4999); p[4999] = 0; }
			else if (!strcmp(kind[i], "notdir")) snprintf(p, sizeof p, "t/plain/x");
			else snprintf(p, sizeof p, "t/%s%d", kind[i], w);
			mk(kind[i], p);
			errno = 0;
			r[w] = w ? unlink(p) : remove(p);
			e[w] = errno;
			struct stat st;
			left[w] = !lstat(p, &st);
		}
		int same = r[0] == r[1] && e[0] == e[1] && left[0] == left[1];
		printf("%-8s remove %2d %-12s left %d | unlink %2d %-12s left %d  %s\n", kind[i], r[0], strerrorname_np(e[0]) ? strerrorname_np(e[0]) : "0", left[0],
		       r[1], strerrorname_np(e[1]) ? strerrorname_np(e[1]) : "0", left[1], same ? "same" : "DIFFERENT");
		bad += !same && strcmp(kind[i], "dir") && strcmp(kind[i], "fulldir");
	}
	return bad != 0;
}
