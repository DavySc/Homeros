static void probe(void)
{
	const char *nm = getenv("RVSNIP");
	Editor *e = at(" |", "");
	printf("%s: snip_insert %d\n", nm, snip_insert(e, nm));
	size_t n; const unsigned char *l = core_line(e, 0, &n); printf("|%.*s|\n", (int)n, l);
	feed(e, KEY_ESC); core_free(e);
}
