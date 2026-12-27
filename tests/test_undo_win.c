/* The undo tree where the system differs (src/undo/build.mk also builds this
   for Windows and runs it under Wine): counts at the ends of long's range, 32
   bits there, in a tree read back from its file. */
#include <limits.h>
#include "check.h"
#include "undo.h"

int main(void)
{
	Str f = { 0 };
	Text *t = text_new("", 0);
	Undo *u = undo_new();
	UndoWhere w;
	CHECK(t && u);
	for (int i = 0; i < 3; i++) {
		CHECK(!text_insert(t, 0, "x", 1) && !undo_record(u, 0, "", 0, "x", 1, (UndoCursor){ 0, 0, 0 }, 0));
		undo_close(u);
	}
	Undo *v = undo_write(u, t, &f) ? NULL : undo_read(t, f.s, f.n);
	CHECK(v);
	int n = 0;
	while (undo_undo(v, t, &w) == 1) n++;
	CHECK(n == 3 && text_len(t) == 0);
	CHECK(undo_time(v, LONG_MAX, UNDO_SEQ) == 1);
	while (undo_step(v, t, &w) > 0) {}
	CHECK(undo_seq(v) == 3 && text_len(t) == 3);
	CHECK(undo_time(v, LONG_MIN, UNDO_SEQ) == 1);
	while (undo_step(v, t, &w) > 0) {}
	CHECK(undo_seq(v) == 0 && text_len(t) == 0);
	str_free(&f);
	undo_free(v);
	undo_free(u);
	text_free(t);
	printf("test_undo_win: counts at long's ends in a tree read back\n");
	return 0;
}
