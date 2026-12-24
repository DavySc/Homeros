/* Shared by the tests: a paste as the terminal backend sends it (keys.h
   KEY_PASTE). */
static void paste(struct Editor *e, const char *s)
{
	int n = 0;
	keys_input(e, KEY_PASTE_START, 1);
	for (; s[n]; n++) keys_input(e, KEY_PASTE + (unsigned char)s[n], 1);
	keys_input(e, KEY_PASTE_END + n, 0);
}
