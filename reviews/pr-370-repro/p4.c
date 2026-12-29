static void probe(void)
{
	Editor *e = at("create table orders (id int, total int)\ncreate table lines (id int, qty int)\n |", "insr");
	feed(e, 25);
	printf("list open %d visual %d\n", e->pum ? e->npum : -1, e->ks.visual);
	paste(e, "orders");
	size_t n; const unsigned char *l = core_line(e, 2, &n);
	printf("after paste: mode %d popup %d |%.*s|\n", e->mode, e->pum ? e->npum : -1, (int)n, l);
	feed(e, KEY_TAB);
	l = core_line(e, 2, &n);
	printf("after Tab: visual %d popup %d [%s] |%.*s|\n", e->ks.visual, e->pum ? e->npum : -1, e->pum ? shown(e) : "", (int)n, l);
	feed(e, 14); paste(e, "zz");
	l = core_line(e, 2, &n);
	printf("a name chosen, then paste: popup %d |%.*s|\n", e->pum ? e->npum : -1, (int)n, l);
	feed(e, KEY_ESC); core_free(e);
}
