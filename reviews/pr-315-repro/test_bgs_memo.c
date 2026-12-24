/* The line memo (draw.c line_key) keys a line's text and faces, not its
   Buf.bgs: a line whose background alone changed is not drawn again.  Under
   the sanitizers the memo's own check stops the editor.
   Run: cp reviews/pr-315-repro/test_bgs_memo.c tests/test_core_bgsmemo.c && make test TESTS=core_bgsmemo */
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "check.h"
#include "core.h"
#include "keys.h"
#include "grid.h"
#include "text.h"

static int which;
static void plain(const Buf *b, size_t a, size_t z, unsigned char *f) { (void)b; memset(f, FACE_STRING, z - a); }
/* a background on line `which` only */
static void one(const Buf *b, size_t a, size_t z, unsigned char *f)
{
	size_t s = text_line_start(b->text, (size_t)which), t = text_line_start(b->text, (size_t)which + 1);
	for (size_t i = a; i < z; i++) f[i - a] = i >= s && i < t ? FACE_DIFF_ADD_BG : 0;
}

int main(void)
{
	static Editor e;
	static Grid g;
	char path[] = "/tmp/bgsmemoXXXXXX";
	CHECK(mkstemp(path) >= 0);
	FILE *f = fopen(path, "w");
	CHECK(f);
	for (int i = 0; i < 100; i++) fputs("same text\n", f);
	CHECK(!fclose(f));
	CHECK(!core_open(&e, path) && !grid_resize(&g, 24, 80));
	e.buf->faces = plain; e.buf->bgs = one; e.buf->nonumber = 1;
	core_update(&e);
	core_draw(&e, NULL, &g);
	CHECK(g.c[0].bg == FACE_DIFF_ADD_BG && g.c[g.cols].bg != FACE_DIFF_ADD_BG);
	which = 1;                       /* as a page built again: the background moved, the text did not */
	core_update(&e);
	core_draw(&e, NULL, &g);
	CHECK(g.c[0].bg != FACE_DIFF_ADD_BG && g.c[g.cols].bg == FACE_DIFF_ADD_BG);
	unlink(path);
	core_free(&e); puts("ok"); return 0;
}
