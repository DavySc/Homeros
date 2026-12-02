#include <stdio.h>
#include "head.h"
static void fl(void) { const char *s = screen(); int k = 0; for (const char *p = s; (p = strstr(p, "│")); k++) { const char *q = strchr(p, '\n'); if (k < 4 || !strstr(p, "DELETE") || strstr(p, "DELETE") > q) printf("   %.*s\n", (int)(q - p > 70 ? 70 : q - p), p); p = q; } printf("   (%d float rows)\n", k); }
int main(void)
{
	char n[64];
	CHECK(mkdtemp(dir) && !chdir(dir));
	mkdir("many", 0700); mkdir("two", 0700);
	for (int i = 0; i < 100; i++) { snprintf(n, sizeof n, "many/f%03d", i); touch(n, "x\n"); }
	touch("many/zkeep", "k\n"); touch("two/t", "t\n"); touch("top", "top\n"); touch("sp ace", "s\n"); touch(" lead", "l\n");
	CHECK(!core_open(&e, "top"));
	e.rows = 24; e.cols = 80;
	/* 1: 101 deletes in a 24-row screen: what does the float show */
	snprintf(n, sizeof n, "%s/many", dir);
	CHECK(!tools_oil(&e, n));
	type("ggjdG:w\r"); P("delete 101 in many/"); fl();
	type("n"); type("u");
	/* 2: copy with yank/paste, move across directories */
	CHECK(!tools_oil(&e, dir)); dump();
	at("top"); type("yyp:w\r"); P("yyp same name"); fl(); type("n"); type("u");
	at("top"); type("yypAcopy\x1b:w\r"); P("copy"); fl(); type("y"); printf("   topcopy: %s", slurp("topcopy"));
	at("top"); type("dd"); snprintf(n, sizeof n, "%s/two", dir); CHECK(!tools_oil(&e, n)); type("p:w\r"); P("move across"); fl(); type("y");
	printf("   top %d two/top: %s", exists("top"), slurp("two/top"));
	/* 3: names with spaces */
	CHECK(!tools_oil(&e, dir)); dump();
	at("sp ace"); type("\r"); P("Enter on 'sp ace'");
	type("-"); P("back"); 
	/* 4: rename onto a file that appeared after the listing */
	touch("late", "late contents\n");
	at("sp ace"); type("cclate\x1b"); 
	type(":w\r"); P("rename onto unseen 'late'"); fl(); type("y"); P("after y"); printf("   late: %s", slurp("late"));
	/* 5: delete a non-empty directory */
	type("\x0c"); at("many/"); type("dd:w\r"); fl(); type("y"); P("deleted many/"); printf("   many %d\n", exists("many"));
	return 0;
}
