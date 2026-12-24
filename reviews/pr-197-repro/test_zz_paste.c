/* PR 197 review, second pass: what p pastes after a mouse selection, with the
   clipboard as the editor has it ('clipboard' unnamedplus).  Prints; no CHECK. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "core.h"
#include "keys.h"
#include "grid.h"

static char clip[256];
static long clipn = -1;
static int fake_set(const char *s, size_t n) { memcpy(clip, s, n); clipn = (long)n; return 0; }
static long fake_get(char *buf, size_t max) { if (clipn > 0) memcpy(buf, clip, (size_t)clipn < max ? (size_t)clipn : max); return clipn; }
static void keys(Editor *e, const char *s) { for (; *s; s++) keys_feed(e, *s == 27 ? KEY_ESC : (unsigned char)*s, s[1] != 0); }
static void mouse(Editor *e, int what, int row, int col)
{
	static Grid g;
	if (!grid_resize(&g, e->rows, e->cols)) core_draw(e, NULL, &g);
	keys_feed(e, key_mouse(what, row, col + 4), 0);
}
static void show(Editor *e, const char *what)
{
	char b[256];
	size_t n = text_read(e->buf->text, 0, b, sizeof b - 1);
	b[n] = 0;
	if (n && b[n - 1] == '\n') b[n - 1] = 0;
	printf("%-58s text [%s] clipboard [%.*s]\n", what, b, (int)(clipn < 0 ? 0 : clipn), clip);
}

int main(void)
{
	char path[] = "/tmp/zz_pasteXXXXXX";
	close(mkstemp(path));
	for (int release = 0; release < 2; release++) {
		static Editor e;
		FILE *f = fopen(path, "w");
		fputs("alpha beta\n", f);
		fclose(f);
		clipn = -1;
		if (core_open(&e, path)) return 1;
		e.clip_set = fake_set, e.clip_get = fake_get;
		keys(&e, "yiw");                       /* copy "alpha" */
		mouse(&e, KEY_MOUSE_LEFT, 0, 6);       /* select "beta" with the mouse */
		mouse(&e, KEY_MOUSE_DRAG, 0, 9);
		if (release) mouse(&e, KEY_MOUSE_RELEASE, 0, 9);
		keys(&e, "p");                         /* replace it with what was copied */
		show(&e, release ? "yiw, drag over beta, let go, p:" : "yiw, drag over beta, p (no release sent):");
		core_free(&e);
	}
	unlink(path);
	return 0;
}
