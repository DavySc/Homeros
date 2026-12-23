/* PR 296 review: mistakes in a bombus.toml, what each call answers, and what reaches stderr.
   Run with stderr to a file: it must stay empty. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "check.h"
#include "text.h"
#include "sqlfmt.h"
static void put(const char *file, const char *s) { FILE *f = fopen(file, "w"); CHECK(f && fputs(s, f) >= 0 && !fclose(f)); }
static void show(const char *what, const char *path, const char *q)
{
	Text *t = text_new(q, strlen(q));
	size_t a = 0, z = strlen(q), n, (*u)[2];
	const char *r;
	LspDiag *v = NULL;
	int k = sqlfmt(path, t, &a, &z, &r, &n);
	size_t nu = sqlfmt_units(path, t, &u);
	int nv = sqlfmt_check(path, t, &v);
	printf("%-34s fmt %d [%zu,%zu) -> \"%.*s\"  units %zu  findings %d", what, k, a, z, (int)(n && r[n-1]=='\n' ? n-1 : n), r, nu, nv);
	for (int i = 0; i < nv; i++) { printf("%s sev %d [%zu,%zu) %s", i ? ";" : ":", v[i].sev, v[i].a, v[i].z, v[i].msg); free(v[i].msg); }
	printf("\n");
	free(v);
	text_free(t);
}
int main(void)
{
	char dir[] = "/tmp/rev296eXXXXXX";
	CHECK(mkdtemp(dir) && !chdir(dir) && !mkdir("a", 0700) && !mkdir("a/b", 0700));
	const char *q = "select MyCol from t;\nselect 2\n", *f = "a/b/q.sql";
	show("no bombus.toml", f, q);
	put("a/bombus.toml", "keyword-case = \"upper\"\nlint.caps = \"off\"\n"); show("upper, caps off", f, q);
	put("a/bombus.toml", "lint.caps = \"info\"\nlint.case=\"error\"\n"); show("caps info, case error", f, q);
	put("a/bombus.toml", "keyword-case = \"loud\"\n"); show("bad value", f, q);
	put("a/bombus.toml", "keywrd-case = \"upper\"\n"); show("unknown key", f, q);
	put("a/bombus.toml", "extends = \"nope.toml\"\n"); show("extends a missing file", f, q);
	put("a/bombus.toml", "extends = \"bombus.toml\"\n"); show("extends itself", f, q);
	put("a/bombus.toml", "keyword-case = \"upper\nx\n"); show("unclosed string", f, q);
	put("a/bombus.toml", "indent.style = \"tab\"\nlint.long-limit = 99999999\n"); show("number out of range", f, q);
	{ FILE *o = fopen("a/bombus.toml", "w"); for (int i = 0; i < 70000; i++) fputc('#', o); fclose(o); } show("larger than 64 KiB", f, q);
	unlink("a/bombus.toml"); CHECK(!symlink("gone.toml", "a/bombus.toml")); show("a link to nothing", f, q);
	unlink("a/bombus.toml"); CHECK(!mkdir("a/bombus.toml", 0700)); show("a directory of that name", f, q);
	rmdir("a/bombus.toml");
	put("a/bombus.toml", "editorconfig = true\n"); put("a/.editorconfig", "[*.sql]\nindent_style = tab\n"); show(".editorconfig asked for", f, "if 1=1\nselect 1\n");
	unlink("a/.editorconfig");
	put("a/bombus.toml", "[[overrides]]\nfiles = [\"b/*.sql\"]\nkeyword-case = \"upper\"\n"); show("an override for b/*.sql", f, q); show("  the same, a/q.sql", "a/q.sql", q);
	put("bombus.toml", "keyword-case = \"upper\"\n"); unlink("a/bombus.toml");
	show("path NULL, toml in the cwd", NULL, q);
	show("a file in a folder not there", "x/y/z.sql", q);
	show("an absolute path elsewhere", "/nonexistent/z.sql", q);
	/* cost of the options alone: units of an empty text */
	Text *t = text_new("", 0);
	size_t (*u)[2];
	char deep[600] = "a/b";
	for (int i = 0; i < 30; i++) { strcat(deep, "/dddddddd"); mkdir(deep, 0700); }
	strcat(deep, "/q.sql");
	for (int r = 0; r < 5; r++) for (int w = 0; w < 3; w++) {
		const char *p = w == 0 ? NULL : w == 1 ? f : deep;
		struct timespec s, e;
		clock_gettime(CLOCK_MONOTONIC, &s);
		for (int i = 0; i < 2000; i++) sqlfmt_units(p, t, &u);
		clock_gettime(CLOCK_MONOTONIC, &e);
		printf("%s %.1f us a call\n", w == 0 ? "NULL" : w == 1 ? "2 deep" : "32 deep", ((e.tv_sec - s.tv_sec) * 1e9 + (e.tv_nsec - s.tv_nsec)) / 2000 / 1000);
	}
	text_free(t);
	return 0;
}
