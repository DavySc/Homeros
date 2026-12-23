/* the two deletes PR 301 changes that no test runs: git's trash info when
   the move fails, ShaDa's kept copy.  Prints what is left; exit 1 on a
   file left behind.  usage: probe dir */
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include "file.h"
#include "shada.h"
int git_trash(const char *path);
/* git.c's, which os.c's watch calls: not on this path */
int git_counts(void *r, const char *path) { (void)r; (void)path; return 0; }
void git_changed(void *r, int fd) { (void)r; (void)fd; }
static int count(const char *d, int show)
{
	DIR *dp = opendir(d);
	int n = 0;
	for (struct dirent *e; dp && (e = readdir(dp));)
		if (e->d_name[0] != '.' || e->d_name[1] != 0) if (strcmp(e->d_name, "..")) { n++; if (show) printf("  %s/%s\n", d, e->d_name); }
	if (dp) closedir(dp);
	return n;
}
int main(int argc, char **argv)
{
	char p[3 * PATH_MAX], q[PATH_MAX];
	int bad = 0;
	if (argc < 2) return 2;
	snprintf(p, sizeof p, "%s/data", argv[1]);
	setenv("XDG_DATA_HOME", p, 1);
	/* a file that is not there: rename fails with ENOENT */
	snprintf(q, sizeof q, "%s/gone.txt", argv[1]);
	int r = git_trash(q);
	snprintf(p, sizeof p, "%s/data/Trash/info", argv[1]);
	int left = count(p, 1);
	printf("git_trash of a missing file: %d, %d left in Trash/info\n", r, left);
	bad += r != -1 || left;
	/* ShaDa: loaded, then written while another writes it (the shim) */
	snprintf(q, sizeof q, "%s/state", argv[1]);
	snprintf(p, sizeof p, "mkdir -p %s && printf '1 /a\\n' > %s/shada", q, q);
	if (system(p)) return 2;
	snprintf(p, sizeof p, "%s/shada", q);
	ShadaLine *v = NULL;
	size_t n = 0;
	FileId id;
	if (shada_load(p, &v, &n, &id) || n != 1) return 2;
	r = shada_save(p, v, n, &id);
	left = count(q, 1) - 1;
	printf("shada_save with a writer in between: %d, %d beside the file\n", r, left);
	bad += r || left;
	return bad != 0;
}
