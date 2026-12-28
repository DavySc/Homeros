/* Random edits, undo, redo and moves through the tree, for
   tests/follow/UndoFollow.lean.  Usage: undo HISTORIES SEED.  Lines:
   "N text" a new text, "E pos del ins" an edit recorded, "S n" its group
   closed as state n, "H pos ndel ins" a change an undo or redo makes, "J n
   text" where that left it.  "-" stands for nothing. */
#include <stdio.h>
#include <stdlib.h>
#include "check.h"
#include "undo.h"

static void say(const char *s, size_t n) { printf(" %.*s", n ? (int)n : 1, n ? s : "-"); }
static void hook(void *c, const Text *t, size_t pos, size_t ndel, const char *ins, size_t nins)
{
	(void)c, (void)t;
	printf("H %zu %zu", pos, ndel), say(ins, nins), puts("");
}

int main(int argc, char **argv)
{
	CHECK(argc == 3);
	srand((unsigned)atoi(argv[2]));
	for (int h = atoi(argv[1]); h; h--) {
		Text *t = text_new("start", 5);
		Undo *u = undo_new();
		UndoWhere w;
		char b[1024];
		CHECK(t && u);
		undo_hook(u, hook, NULL);
		puts("N start");
		for (int k = 60; k; k--) {
			int op = rand() % 7, r;
			if (op < 3) {
				for (int e = 1 + rand() % 3; e; e--) {
					size_t len = text_len(t), pos = (size_t)rand() % (len + 1), nd = (size_t)rand() % 4, ni = (size_t)rand() % 4;
					char ins[4];
					if (nd > len - pos) nd = len - pos;
					for (size_t i = 0; i < ni; i++) ins[i] = (char)('a' + rand() % 4);
					CHECK(text_read(t, pos, b, nd) == nd && !text_delete(t, pos, nd) && !text_insert(t, pos, ins, ni));
					CHECK(!undo_record(u, pos, b, nd, ins, ni, (UndoCursor){ 0, 0, 0 }, 0));
					printf("E %zu", pos), say(b, nd), say(ins, ni), puts("");
				}
				undo_close(u);
				printf("S %lu\n", undo_seq(u));
				continue;
			}
			if (op > 4) undo_time(u, op == 5 ? rand() % 9 - 4 : (long)(rand() % 20), op == 5 ? UNDO_SEQ : UNDO_ABS);
			do {
				r = op == 3 ? undo_undo(u, t, &w) : op == 4 ? undo_redo(u, t, &w) : undo_step(u, t, &w);
				CHECK(r >= 0);
				size_t n = text_read(t, 0, b, sizeof b);
				if (r) printf("J %lu", undo_seq(u)), say(b, n), puts("");
			} while (r && op > 4);
		}
		undo_free(u), text_free(t);
	}
	return 0;
}
