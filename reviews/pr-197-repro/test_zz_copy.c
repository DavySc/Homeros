/* PR 197 review: Davy's ask end to end at the keys level: press, drag,
   release, y puts the selected text on the system clipboard; a double
   click's word and a triple click's line too; two clicks 600 ms apart are
   two single clicks. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "core.h"
#include "grid.h"
#include "../src/keys/k.h"

static char clip[256];
static int clip_set(const char *s, size_t n) { if (n >= sizeof clip) n = sizeof clip - 1; memcpy(clip, s, n); clip[n] = 0; return 0; }
static long clip_get(char *b, size_t max) { (void)b; (void)max; return -1; }
static Editor e;
static Grid g;
static void k(int key) { if (!grid_resize(&g, e.rows, e.cols)) core_draw(&e, NULL, &g); keys_feed(&e, key, 0); }
#define CHECK(x) do { if (!(x)) { printf("CHECK(%s) failed, line %d; clipboard \"%s\", cursor %zu,%zu\n", #x, __LINE__, clip, e.win->line, e.win->col); return 1; } } while (0)

int main(void)
{
	char path[] = "/tmp/homeros-copy-XXXXXX";
	int fd = mkstemp(path);
	const char *t = "alpha beta gamma\nsecond line here\nthird\n";
	if (write(fd, t, strlen(t)) < 0) return 2;
	close(fd);
	if (core_open(&e, path)) return 2;
	e.clip_set = clip_set; e.clip_get = clip_get;
	int off = 4;   /* the number column */
	/* drag from b of beta to the d of second */
	k(key_mouse(KEY_MOUSE_LEFT, 0, off + 6)); k(key_mouse(KEY_MOUSE_DRAG, 1, off + 5)); k(key_mouse(KEY_MOUSE_RELEASE, 1, off + 5));
	CHECK(e.ks.visual == 'v');
	k('y');
	CHECK(!strcmp(clip, "beta gamma\nsecond"));
	usleep(600000);
	/* a double click: the word */
	k(key_mouse(KEY_MOUSE_LEFT, 1, off + 9)); k(key_mouse(KEY_MOUSE_RELEASE, 1, off + 9));
	k(key_mouse(KEY_MOUSE_LEFT, 1, off + 9)); k(key_mouse(KEY_MOUSE_RELEASE, 1, off + 9));
	k('y');
	CHECK(!strcmp(clip, "line"));
	usleep(600000);
	/* a triple click: the line */
	for (int i = 0; i < 3; i++) { k(key_mouse(KEY_MOUSE_LEFT, 2, off + 1)); k(key_mouse(KEY_MOUSE_RELEASE, 2, off + 1)); }
	k('y');
	CHECK(!strcmp(clip, "third\n"));
	usleep(600000);
	/* two clicks 600 ms apart: no selection */
	clip[0] = 0;
	k(key_mouse(KEY_MOUSE_LEFT, 0, off + 2)); k(key_mouse(KEY_MOUSE_RELEASE, 0, off + 2));
	usleep(600000);
	k(key_mouse(KEY_MOUSE_LEFT, 0, off + 2)); k(key_mouse(KEY_MOUSE_RELEASE, 0, off + 2));
	CHECK(!e.ks.visual && e.win->line == 0 && e.win->col == 2);
	unlink(path);
	puts("test_zz_copy: a drag, a double click and a triple click copy with y; slow clicks are single");
	return 0;
}
