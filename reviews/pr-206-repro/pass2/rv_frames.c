/* second pass on PR 206 (head 8fc3c230): an oil buffer shown in one frame
   (a tab page: its own OS window on Wayland and Windows) while the cursor
   is in another.  A file made in its folder must show there. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include "core.h"
#include "keys.h"
#include "loop.h"
#include "text.h"
#include "tools.h"
static Editor e;
static void type(const char *k) { for (; *k; k++) keys_input(&e, (unsigned char)*k, 0), tools_moved(&e); }
static int has(Buf *b, const char *name)
{
	size_t n = text_len(b->text);
	char *s = malloc(n + 1);
	s[text_read(b->text, 0, s, n)] = 0;
	int r = strstr(s, name) != NULL;
	free(s);
	return r;
}
int main(void)
{
	char dir[] = "/tmp/rv_framesXXXXXX";
	if (!mkdtemp(dir) || chdir(dir) || setenv("HOME", dir, 1) || mkdir("w", 0700) || mkdir("other", 0700)) return 1;
	FILE *f = fopen("w/a.txt", "w"); fclose(f);
	f = fopen("other/o.txt", "w"); fputs("x\n", f); fclose(f);
	if (core_open(&e, "w/a.txt")) return 2;
	type(" e");
	Buf *oil = e.buf;
	printf("frame 1 shows %s, watch %s\n", oil->path, oil->watch >= 0 ? "set" : "none");
	/* SPC 5 f: another frame with another file; the first frame stays on screen */
	if (core_tabnew(&e, "other/o.txt")) return 3;
	type("j");   /* any key: main.c calls tools_moved after it */
	printf("cursor in frame 2: the oil buffer's watch is %s\n", oil->watch >= 0 ? "set" : "GIVEN BACK");
	f = fopen("w/new.txt", "w"); fclose(f);
	for (int i = 0; i < 5; i++) loop_once(100);
	type("j");
	printf("a file made in its folder %s in frame 1's buffer\n", has(oil, "new.txt") ? "shows" : "does NOT show");
	return 0;
}
