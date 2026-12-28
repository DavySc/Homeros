static void dump(Editor *e, const char *what)
{
	printf("== %s\n   mode %d vis %d pum %d sel %d [", what, e->mode, e->ks.visual, e->pum ? e->npum : -1, e->pumsel);
	for (int i = 0; e->pum && i < e->npum && i < 8; i++) printf("%s:%s ", e->pum[i].word, e->pum[i].kind);
	puts("]");
	size_t n; const unsigned char *l = core_line(e, e->win->line, &n); printf("   %zu|%.*s|  cursor col %zu\n", e->win->line, (int)n, l, e->win->col);
}
static void probe(void)
{
	static const char *const file = "create table orders (id int, total int)\ncreate table lines (id int, qty int)\ngo\ncreate view open_orders as select id from orders\ngo\n |";
	Editor *e;
	e = at(file, "brk"); feed(e, 25); dump(e, "brk expanded"); feed(e, KEY_ESC); core_free(e);
	e = at(file, "upd"); feed(e, 25); feed(e, KEY_TAB); dump(e, "upd, Tab to col with the table not filled"); feed(e, 14); feed(e, KEY_ENTER); dump(e, "C-n Enter"); feed(e, KEY_ESC); core_free(e);
	e = at(file, "dqt"); feed(e, 25); dump(e, "dqt expanded"); feed(e, 14); feed(e, KEY_ENTER); dump(e, "C-n Enter"); feed(e, KEY_ESC); core_free(e);
	e = at(file, ""); CHECK(!snip_insert(e, "var")); dump(e, "var expanded"); feed(e, 14); feed(e, 14); feed(e, 14); dump(e, "third"); feed(e, KEY_ENTER); dump(e, "Enter on the view"); feed(e, 14); feed(e, KEY_ENTER); dump(e, "col taken: at par"); feed(e, 14); feed(e, KEY_ENTER); dump(e, "variable taken"); feed(e, KEY_ESC); core_free(e);
}
