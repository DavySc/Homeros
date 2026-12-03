/* lisp()'s cache: a Racket buffer freed, a text file opened where it was */
#include <stdio.h>
#include <string.h>
#include "core.h"
static void feed(Editor *e, const char *s) { for (; *s; s++) keys_feed(e, *s == '\n' ? KEY_ENTER : *s == '\033' ? KEY_ESC : *s, 0); }
static void run(const char *path)
{
	static Editor e;
	FILE *f = fopen(path, "w"); fputs("(define (f x)\n", f); fclose(f);
	if (core_open(&e, path)) { puts("open failed"); return; }
	feed(&e, "ofoo-bar\033b");   /* o: 'lisp' indents by 2; b: foo-bar is one word in Racket */
	size_t n; const unsigned char *s = core_line(&e, 1, &n);
	printf("%s: buf %p path %p  line 2 \"%.*s\"  b lands on col %zu\n", path, (void *)e.buf, (void *)e.buf->path, (int)n, (const char *)s, e.win->col);
	core_free(&e);
	memset(&e, 0, sizeof e);
}
int main(void) { run("/tmp/lc/a.rkt"); run("/tmp/lc/b.txt"); run("/tmp/lc/c.rkt"); return 0; }
