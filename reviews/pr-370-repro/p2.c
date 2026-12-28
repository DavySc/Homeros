#include <stdlib.h>
static void dump(Editor *e, const char *what)
{
	printf("== %s\n   mode %d vis %d pum %d sel %d [%.200s]\n", what, e->mode, e->ks.visual, e->pum ? e->npum : -1, e->pumsel, e->pum ? shown(e) : "");
	for (size_t i = 0; i < text_lines(e->buf->text); i++) { size_t n; const unsigned char *l = core_line(e, i, &n); printf("   %zu|%.*s|\n", i, (int)n, l); }
	printf("   cursor %zu:%zu\n", e->win->line, e->win->col);
}
static void probe(void)
{
	static const char *const file = "create table orders (id int, total int)\ncreate table lines (id int, qty int)\ngo\ncreate procedure dbo.ship @order int as select 1\ngo\n |";
	Editor *e;
	const char *which = getenv("RV");
	if (!strcmp(which, "brk")) {
		e = at(file, "brk"); feed(e, 25); dump(e, "brk expanded");
		feed(e, 14); feed(e, KEY_ENTER); dump(e, "C-n Enter");
		feed(e, 14); feed(e, KEY_ENTER); dump(e, "C-n Enter");
		feed(e, KEY_ESC); core_free(e);
		e = at(file, "brk"); feed(e, 25); feed(e, 'l'); dump(e, "brk typed l"); feed(e, 14); feed(e, KEY_ENTER); dump(e, "C-n Enter after l");
		feed(e, KEY_ESC); core_free(e);
		e = at(file, "exe"); feed(e, 25); dump(e, "exe expanded");
		feed(e, 14); feed(e, KEY_ENTER); dump(e, "C-n Enter");
		feed(e, 14); feed(e, KEY_ENTER); dump(e, "C-n Enter");
		feed(e, KEY_ESC); core_free(e);
		e = at(file, "dq"); feed(e, 25); dump(e, "dq expanded");
		feed(e, 14); feed(e, KEY_ENTER); dump(e, "C-n Enter");
		feed(e, 14); feed(e, KEY_ENTER); dump(e, "C-n Enter");
		feed(e, KEY_ESC); core_free(e);
	}
	if (!strcmp(which, "cat")) {
		char cmd[512];
		snprintf(cmd, sizeof cmd, "cp /mnt/project-files/snippets/sql.md %s/cfg/homeros/snippets/sql.md", dir);
		CHECK(!system(cmd));
		static const char *const f2 = "create table order_header (order_id int, line_no int, status int, completed_on date)\ncreate table storage_content (id int, qty int)\ngo\ncreate procedure dbo.ship @order int as select 1\ngo\n |";
		static char names[128][64];
		int nn = 0, blanks = 0, with = 0;
		e = at(f2, "");
		const char *d, *b, *w;
		for (int i = 0; nn < 128 && (w = snip_get(e, "", 0, i, &d, &b)); i++) snprintf(names[nn++], 64, "%s", w);
		feed(e, KEY_ESC); core_free(e);
		for (int i = 0; i < nn; i++) {
			e = at(f2, "");
			CHECK(!snip_insert(e, names[i]));
			int steps = 0, mine = 0, minew = 0;
			for (; steps < 40 && (e->ks.visual || (e->mode == MODE_INSERT && e->pum)); steps++) {
				mine++;
				if (e->pum) minew++, feed(e, 14), feed(e, KEY_ENTER);
				else feed(e, KEY_TAB);
			}
			blanks += mine, with += minew;
			printf("%-28s %d steps, %d with names\n", names[i], mine, minew);
			if (getenv("RVSHOW") && strstr(getenv("RVSHOW"), names[i])) dump(e, names[i]);
			feed(e, KEY_ESC); core_free(e);
		}
		printf("catalogue: %d snippets, %d blanks walked, %d opened a list\n", nn, blanks, with);
	}
	if (!strcmp(which, "cur")) {
		e = at(file, "upd"); feed(e, 25); feed(e, KEY_TAB); dump(e, "at col");
		feed(e, KEY_ENTER); dump(e, "Enter"); feed(e, KEY_DOWN); dump(e, "Down"); feed(e, KEY_ENTER); dump(e, "Enter in the copy");
		printf("lines %zu, cursor line %zu\n", text_lines(e->buf->text), e->win->line);
		feed(e, 'x'); dump(e, "x"); feed(e, KEY_ESC); dump(e, "Esc"); core_free(e);
	}
	if (!strcmp(which, "fuzz")) {
		static const int K[] = { KEY_TAB, KEY_TAB, KEY_S_TAB, 14, 14, 16, 25, KEY_ENTER, KEY_ENTER, KEY_BS, KEY_BS, KEY_DEL, KEY_ESC, 5, 'q', 'i', 'o', 't', '.', ',', ' ', '@', '(', KEY_LEFT, KEY_RIGHT, KEY_UP, KEY_DOWN, 0, 23, 'u', 18, 'x', '[', '"', 21 };
		static const char *const sn[] = { "insr", "lst", "mirr", "upd", "ml", "brk", "exe", "dq", "two" };
		int oor = 0;
		unsigned seed = (unsigned)atoi(getenv("RVSEED") ? getenv("RVSEED") : "1");
		int runs = atoi(getenv("RVN") ? getenv("RVN") : "2000");
		srand(seed);
		for (int r = 0; r < runs; r++) {
			e = at(file, "");
			char log[400]; int nl = 0;
			if (rand() % 4 == 0) { for (const char *k = sn[rand() % 9]; *k; k++) feed(e, *k); feed(e, 25); }
			else CHECK(!snip_insert(e, sn[rand() % 9]));
			if (getenv("RVRUN") && atoi(getenv("RVRUN")) == r) dump(e, "start");
			int n = 1 + rand() % 14;
			for (int j = 0; j < n; j++) {
				int k = K[rand() % (int)(sizeof K / sizeof *K)];
				nl += snprintf(log + nl, sizeof log - (size_t)nl, "%d ", k);
				if (getenv("RVLOG")) { FILE *f = fopen("/tmp/rv.last", "w"); fprintf(f, "run %d: %s\n", r, log); fclose(f); }
				feed(e, k);
				if (getenv("RVRUN") && atoi(getenv("RVRUN")) == r) { char w[32]; snprintf(w, sizeof w, "key %d", k); dump(e, w); }
				if (rand() % 6 == 0) loop_once(60);
				CHECK(!e->pum || (e->pumsel >= -1 && e->pumsel < e->npum && e->npum > 0));
				if (!(e->win->line < text_lines(e->buf->text) && e->win->col <= core_line_len(e, e->win->line))) { oor++; if (oor <= 3) printf("cursor out of range: run %d: %s\n", r, log); break; }
			}
			feed(e, KEY_ESC); feed(e, KEY_ESC);
			core_free(e);
		}
		printf("fuzz seed %u: %d runs, %d ended with the cursor out of range\n", seed, runs, oor);
	}
}
