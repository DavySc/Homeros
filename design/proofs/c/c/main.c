/* The program the theorem is about: it reads a line's bytes and a column,
   and tells what u16.c says of them.  Reading and telling are external
   functions, so each is an event the theorem can speak of.
   In:  n, then n bytes, then a UTF-16 column.
   Out: lsp_u16 of the line, then lsp_u16_byte of the column. */
#include <stddef.h>
#include <stdlib.h>
size_t lsp_u16(const unsigned char *s, size_t n);
size_t lsp_u16_byte(const unsigned char *s, size_t n, size_t c);
long nv_read(void);
void nv_write(long x);

int main(void)
{
	size_t n = nv_read(), c;
	unsigned char *s = malloc(n);
	for (size_t i = 0; i < n; i++) s[i] = nv_read();
	c = nv_read();
	nv_write(lsp_u16(s, n));
	nv_write(lsp_u16_byte(s, n, c));
	return 0;
}
