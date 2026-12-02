#define _GNU_SOURCE
#include <stdio.h>
#include "head.h"
static void rowsof(const char *pat) { const char *s = screen(); for (const char *p = s; *p; ) { const char *q = strchr(p, '\n'); if (memmem(p, (size_t)(q - p), pat, strlen(pat))) printf("   %.*s\n", (int)(q - p > 60 ? 60 : q - p), p); p = q + 1; } }
int main(void)
{
	char n[64];
	setvbuf(stdout, NULL, _IONBF, 0);
	CHECK(mkdtemp(dir) && !chdir(dir));
	mkdir("many", 0700);
	for (int i = 0; i < 100; i++) { snprintf(n, sizeof n, "many/f%03d", i); touch(n, "x\n"); }
	touch("top", "top\n");
	CHECK(!core_open(&e, "top"));
	e.rows = 24; e.cols = 80;
	snprintf(n, sizeof n, "%s/many", dir);
	CHECK(!tools_oil(&e, n));
	type("ggjdG:w\r"); rowsof(" of "); rowsof("f000");
	for (int i = 0; i < 200; i++) type("j");
	rowsof(" of ");
	for (int i = 0; i < 300; i++) type("k");
	rowsof(" of ");
	type("n"); P("n"); printf("   f050 %d\n", exists("f050") || exists("many/f050"));
	type(":e!\r"); P(":e! after n"); printf("   lines %zu\n", core_lines(&e));
	CHECK(!tools_oil(&e, "/")); type("-"); P("- at /"); type("gg\r"); P("Enter on ../ at /");
	return 0;
}
