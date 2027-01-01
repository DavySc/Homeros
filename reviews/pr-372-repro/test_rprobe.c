/* review of PR 372: changes the loop has not read before a move */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "check.h"
#include "core.h"
#include "file.h"
#include "loop.h"
#include "text.h"

static Editor e;
static void put(const char *path, const char *s)
{
	FILE *f = fopen(path, "w");
	CHECK(f && fputs(s, f) >= 0 && !fclose(f));
}
static char *slurp(const char *p)
{
	static char b[200];
	FILE *f = fopen(p, "r");
	size_t n = f ? fread(b, 1, sizeof b - 1, f) : 0;
	b[n] = 0;
	if (f) fclose(f);
	return b;
}
/* how: 0 rewritten in place then mv; 1 replaced by rename (an editor's
   safe save) then mv; 2 rewritten in place then cp + rm (oil across file
   systems); 3 replaced then cp + rm */
static int one(int how, const char *theirs, int edit)
{
	put("a.txt", "mine 1\n");
	CHECK(!core_open(&e, "a.txt"));
	Buf *b = e.buf;
	for (int i = 0; i < 10; i++) loop_once(20);
	if (edit) CHECK(!core_edit(&e, 0, 0, "x", 1));
	if (how & 1) { put("t.tmp", theirs); CHECK(!rename("t.tmp", "a.txt")); }
	else put("a.txt", theirs);
	CHECK(!system(how & 2 ? "cp a.txt b.txt && rm a.txt" : "mv a.txt b.txt") && !core_buf_rename(&e, b, "b.txt"));
	for (int i = 0; i < 50; i++) loop_once(20);
	int read = text_has(b->text, 0, theirs, strlen(theirs));
	int w = core_write(&e, b, 0);
	int lost = !w && strcmp(slurp("b.txt"), theirs);
	printf("how %d edit %d theirs %-12.*s: %s, changed %d, :w %s%s\n", how, edit, (int)strlen(theirs) - 1, theirs,
	       read ? "read" : "NOT read", b->changed, w ? "refused" : "written", lost ? "  <-- THEIR TEXT LOST" : "");
	core_free(&e);
	unlink("b.txt");
	return lost || (!edit && !read);
}

int main(void)
{
	char dir[] = "/tmp/rprobeXXXXXX";
	CHECK(mkdtemp(dir) && !chdir(dir) && !setenv("HOME", dir, 1) && !setenv("XDG_STATE_HOME", dir, 1));
	int bad = 0;
	for (int edit = 0; edit < 2; edit++)
		for (int how = 0; how < 4; how++) {
			bad += one(how, "them 2\n", edit);        /* the same length */
			bad += one(how, "them, longer\n", edit);
		}
	printf("%d bad\n", bad);
	return 0;
}
