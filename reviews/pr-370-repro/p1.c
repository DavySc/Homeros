static void dump(Editor *e, const char *what)
{
	printf("== %s\n   mode %d vis %d pum %d sel %d [%s]\n", what, e->mode, e->ks.visual, e->pum ? e->npum : -1, e->pumsel, e->pum ? shown(e) : "");
	for (size_t i = 0; i < text_lines(e->buf->text); i++) { size_t n; const unsigned char *l = core_line(e, i, &n); printf("   %zu|%.*s|\n", i, (int)n, l); }
	printf("   cursor %zu:%zu\n", e->win->line, e->win->col);
}
static void fs(Editor *e, const char *k) { for (; *k; k++) feed(e, *k == '\t' ? KEY_TAB : *k == '\r' ? KEY_ENTER : *k == '\b' ? KEY_BS : *k == '\033' ? KEY_ESC : *k); }
static void probe(void)
{
	static const char *const file = "create table orders (id int, total int)\ncreate table lines (id int, qty int)\n |";
	Editor *e;
	const char *which = getenv("RV");
	if (!strcmp(which, "reg")) {
		/* yank a word, Backspace in a blank, paste */
		e = at("parcel\n |", "");
		fs(e, "\033kyiwj$a"); fs(e, "insr"); feed(e, 25);
		dump(e, "expanded");
		feed(e, KEY_BS); dump(e, "after BS");
		feed(e, 18); feed(e, '"'); dump(e, "after C-r \"");
		fs(e, "\033"); core_free(e);
		e = at("parcel\n |", "");
		fs(e, "\033kyiwj$a"); fs(e, "insr"); feed(e, 25);
		feed(e, 'x'); feed(e, 18); feed(e, '"'); dump(e, "typed x then C-r \"");
		fs(e, "\033"); core_free(e);
		e = at("create table orders (id int)\nparcel\n |", "");
		fs(e, "\033kyiwj$a"); fs(e, "insr"); feed(e, 25);
		feed(e, 14); feed(e, 25); feed(e, ' '); feed(e, 18); feed(e, '"'); dump(e, "picked name C-y then C-r \"");
		fs(e, "\033"); core_free(e);
	}
	if (!strcmp(which, "top")) {
		static const char *const q[] = { "update top (|", "update top (5) orders set |", "delete top (|", "insert top (|", "insert into orders with (tablock) (|", "insert into (|", "insert into orders (|", "insert into orders (id, |",
			"insert into dbo.orders (|", "merge into (|", "merge into orders (|", "insert into (i|) select 1", "insert into (|) values (1)", "insert orders (|", "insert (|", "delete from (|", "update (|", "insert into openrowset(|", "insert into orders (id) select (|", "insert into orders (id) values (|",
			"insert into orders default values; select (|", "insert into #t (|", "insert into @t (|", "with c as (select 1 x) insert into (|", "insert into orders (id) select id from (|", "update orders set id = (|", "insert into lines (|) select id from orders", "select * from (|", "select * from (orders o join |", "select * from (orders o join lines l on l.id = o.id) where |", "update (select id from |", "insert into (select |", "delete from (select id from |", "insert into (select id from orders) (|", 0 };
		for (int i = 0; q[i]; i++) {
			char b[512];
			snprintf(b, sizeof b, "create table orders (id int, total int)\ncreate table lines (id int, qty int)\n %s", q[i]);
			e = at(b, "");
			feed(e, 0);
			printf("%-50s -> %.150s\n", q[i], e->pum ? shown(e) : "(none)");
			fs(e, "\033"); core_free(e);
		}
	}
	if (!strcmp(which, "walk")) {
		e = at(file, "upd"); feed(e, 25); dump(e, "upd expanded");
		feed(e, KEY_ENTER); dump(e, "Enter, none chosen");
		fs(e, "\033"); core_free(e);
		e = at(file, "upd"); feed(e, 25);
		feed(e, 14); feed(e, KEY_TAB); dump(e, "C-n then Tab");
		feed(e, 14); feed(e, KEY_ENTER); dump(e, "C-n Enter at col");
		feed(e, 14); feed(e, KEY_ENTER); dump(e, "C-n Enter at key: end");
		fs(e, "\033u"); dump(e, "Esc u");
		fs(e, "u"); dump(e, "u");
		fs(e, "u"); dump(e, "u");
		feed(e, 18); dump(e, "C-r"); feed(e, 18); dump(e, "C-r");
		core_free(e);
		e = at(file, "ml"); feed(e, 25); dump(e, "ml expanded");
		feed(e, 14); feed(e, KEY_ENTER); dump(e, "table taken");
		feed(e, 'q'); dump(e, "q"); feed(e, KEY_BS); dump(e, "BS"); feed(e, KEY_BS); dump(e, "BS again");
		fs(e, "\033"); core_free(e);
		e = at(file, "insr"); feed(e, 25);
		fs(e, "ord"); dump(e, "typed ord"); feed(e, 14); feed(e, KEY_ENTER); dump(e, "Enter on typed name");
		fs(e, "id, q"); dump(e, "id, q"); feed(e, 14); feed(e, KEY_ENTER); dump(e, "Enter on second name");
		fs(e, "\033"); core_free(e);
		e = at(file, "insr"); feed(e, 25);
		feed(e, 5); dump(e, "C-e"); feed(e, KEY_BS); dump(e, "BS after C-e"); feed(e, KEY_BS); dump(e, "BS in empty");
		fs(e, "\033"); core_free(e);
		e = at(file, "insr"); feed(e, 25);
		feed(e, KEY_DEL); dump(e, "Del"); feed(e, KEY_TAB); dump(e, "Tab from empty"); feed(e, KEY_BS); dump(e, "BS at 2"); feed(e, KEY_S_TAB); dump(e, "S-Tab to empty 1");
		fs(e, "\033"); core_free(e);
	}
}
