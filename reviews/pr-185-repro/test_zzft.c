/* Review of PR 185: what syntax_filetype(path, text) costs per call, as
   draw_status now makes it on every frame. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <malloc.h>
#include "check.h"
#include "syntax.h"
#include "text.h"

static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e6 + t.tv_nsec / 1e3; }
static void one(const char *what, const char *path, const char *s)
{
	Text *t = text_new(s, strlen(s));
	const char *ft = NULL;
	struct mallinfo2 m0 = mallinfo2();
	double t0 = now();
	for (int i = 0; i < 1000; i++) ft = syntax_filetype(path, t);
	double us = (now() - t0) / 1000;
	struct mallinfo2 m1 = mallinfo2();
	printf("%-44s %-8s %8.2f us per call, heap in use %+ld\n", what, ft ? ft : "-", us, (long)(m1.uordblks - m0.uordblks));
	text_free(t);
}
int main(void)
{
	static char coq[1 << 16], lic[1 << 16], plain[1 << 16];
	for (int i = 0; i < 600; i++) strcat(coq, "Lemma foo : forall n, n = n\n");
	for (int i = 0; i < 400; i++) strcat(lic, "// licence text licence text licence text\n");
	strcat(lic, "module m (input a);\nendmodule\n");
	for (int i = 0; i < 600; i++) strcat(plain, "  assign a = b\n");
	one("a.c", "a.c", "int x;\n");
	one(".v, module on line 1", "a.v", "module m (input a);\nendmodule\n");
	one(".v, 400 comment lines then module", "a.v", lic);
	one(".v, 600 lines that decide nothing", "a.v", plain);
	one(".v, 600 Coq-like lines no dot", "a.v", coq);
	return 0;
}
