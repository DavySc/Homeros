/* Where a T-SQL script is cut at GO: src/sql/run.c with the lexer it stands on (src/syntax/tsql_lex.h) as one unit; the text (text_read), match_num and realloc are outside it. */
#define _GNU_SOURCE
#include "syntax/tsql_lex.h"
#include "sql/run.c"

/* The program the theorem about the machine code speaks of: it is told a text, a part of it and where the batches go, cuts it, and tells what it got. */
void told(const Text **t, size_t *a, size_t *z, SqlBatches **out);
void got(const SqlBatches *out, long r);

int main(void)
{
	const Text *t; size_t a, z; SqlBatches *out;
	told(&t, &a, &z, &out);
	got(out, sql_split(t, a, z, out));
	return 0;
}
