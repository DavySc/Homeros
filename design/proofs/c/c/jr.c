/* The sum and the crash journal's reader, both files unchanged, as one unit. */
#define _GNU_SOURCE
#include "str/str.c"
#include "file/journal.c"

/* The program the theorem about the machine code speaks of: an editor that keeps the journal and does as it
   is told.  `told` is the world: it opens the journal, edits the text and saves the file, and says what to
   call next.  `world`, `sys` and `err` are its memory, the system's and errno's: nothing here touches them. */
typedef struct { Journal *j; Text *t; FileId id; size_t pos, ndel, nins; const char *ins; unsigned state; } Told;
int told(Told *);
long world[8], sys;
int err;

int main(void)
{
	Told c;
	int op;
	while ((op = told(&c)))
		if (op == 1) journal_edit(c.j, c.pos, c.ndel, c.ins, c.nins, c.state);
		else if (op == 2) journal_base(c.j, c.t, c.state, &c.id);
		else if (op == 3) journal_saved(c.j);
		else journal_sync(c.j);
	return 0;
}
