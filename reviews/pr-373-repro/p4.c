#include <stdlib.h>
static void dump(Editor *e, const char *what)
{
	printf("== %s\n   mode %d vis %d pum %d sel %d [%.200s]\n", what, e->mode, e->ks.visual, e->pum ? e->npum : -1, e->pumsel, e->pum ? shown(e) : "");
	for (size_t i = 0; i < text_lines(e->buf->text); i++) { size_t n; const unsigned char *l = core_line(e, i, &n); printf("   %zu|%.*s|\n", i, (int)n, l); }
	printf("   cursor %zu:%zu\n", e->win->line, e->win->col);
}
static void step(Editor *e, const char *k) { type(e, k); dump(e, k); }
static char T0[1 << 16], T1[1 << 16], T2[1 << 16];
static void all(Editor *e, char *t) { size_t n = text_read(e->buf->text, 0, t, (1 << 16) - 1); t[n] = 0; }
static void probe(void)
{
	Editor *e;
	const char *which = getenv("RV");
	static const char *const f2 = "create table order_header (order_id int, line_no int, status int, completed_on date)\ncreate table storage_content (id int, qty int)\ngo\n |";
	if (!strcmp(which, "ups")) {
		char cmd[512];
		snprintf(cmd, sizeof cmd, "cp /mnt/project-files/snippets/sql.md %s/cfg/homeros/snippets/sql.md", dir);
		CHECK(!system(cmd));
		e = at(f2, "");
		CHECK(!snip_insert(e, "upsert")); dump(e, "upsert");
		step(e, "<C-n><CR>"); step(e, "or<C-y>,"); step(e, "li<C-y><Tab>"); step(e, "*"); step(e, "<Tab>");
		type(e, "<Esc>"); core_free(e);
		const char *nm = getenv("RVSNIP");
		if (nm) { e = at(f2, ""); CHECK(!snip_insert(e, nm)); dump(e, nm); step(e, "<C-n><CR>"); step(e, getenv("RVKEYS")); type(e, "<Esc>"); core_free(e); }
	}
	if (!strcmp(which, "keys")) {
		/* RVFILE text with |, RVSNIP name, RVKEYS space-separated groups */
		const char *f = getenv("RVFILE") ? getenv("RVFILE") : f2;
		e = at(f, "");
		if (getenv("RVPRE")) type(e, getenv("RVPRE"));
		CHECK(!snip_insert(e, getenv("RVSNIP"))); dump(e, "inserted");
		char k[1024]; snprintf(k, sizeof k, "%s", getenv("RVKEYS"));
		for (char *p = strtok(k, " "); p; p = strtok(NULL, " ")) step(e, p);
		while (e->mode != MODE_NORMAL || e->ks.visual) feed(e, KEY_ESC);
		if (getenv("RVUNDO")) { for (int i = 0; i < atoi(getenv("RVUNDO")); i++) step(e, "u"); }
		core_free(e);
	}
	if (!strcmp(which, "fuzz")) {
		static const char *const K[] = { "<Tab>", "<Tab>", "<Tab>", "<S-Tab>", "<C-n>", "<C-n>", "<C-p>", "<C-y>", "<CR>", "<CR>", "<BS>", "<BS>", "<Del>", "<Esc>", "<C-e>", "q", "i", "o", "s", ".", ",", ",", ",", ",", "*", "*", "*", "<Space>", "@", "(", ")", "<Left>", "<Right>", "<Up>", "<Down>", "<C-w>", "u", "<C-r>", "x", "<C-u>", "<C-Space>", "N" };
		static const char *const sn[] = { "updt", "updt", "star", "iff", "insm", "kv", "trio", "mirr", "two", "lst" };
		static const char *const file = "create table orders (id int, line int, status int, done int, note int, u int)\ncreate table w (a int, b int)\ngo\n |";
		int oor = 0, bad = 0;
		unsigned seed = (unsigned)atoi(getenv("RVSEED") ? getenv("RVSEED") : "1");
		int runs = atoi(getenv("RVN") ? getenv("RVN") : "2000"), one = getenv("RVRUN") ? atoi(getenv("RVRUN")) : -1;
		srand(seed);
		for (int r = 0; r < runs; r++) {
			e = at(file, "");
			type(e, "<Esc>a");   /* an undo step of its own before the snippet */
			all(e, T0);
			char log[600]; int nl = 0;
			const char *s0 = sn[rand() % 10];
			CHECK(!snip_insert(e, s0));
			nl += snprintf(log + nl, sizeof log - (size_t)nl, "%s: ", s0);
			if (one == r) dump(e, "start");
			int n = 1 + rand() % 16, out = 0;
			for (int j = 0; j < n && !out; j++) {
				const char *k = K[rand() % (int)(sizeof K / sizeof *K)];
				nl += snprintf(log + nl, sizeof log - (size_t)nl, "%s ", k);
				if (getenv("RVLOG")) { FILE *f = fopen("/tmp/rv.last", "w"); fprintf(f, "run %d: %s\n", r, log); fclose(f); }
				if (!strcmp(k, "N")) { if (e->mode == MODE_INSERT || e->ks.visual) snip_insert(e, sn[rand() % 10]); }
				else type(e, k);
				if (one == r) dump(e, k);
				if (rand() % 8 == 0) loop_once(60);
				if (e->mode == MODE_NORMAL && !e->ks.visual) j = n;
				CHECK(!e->pum || (e->pumsel >= -1 && e->pumsel < e->npum && e->npum > 0));
				if (!(e->win->line < text_lines(e->buf->text) && e->win->col <= core_line_len(e, e->win->line))) { oor++; out = 1; if (oor <= 5) printf("cursor out of range: run %d: %s\n", r, log); }
			}
			if (!out) {
				while (e->mode != MODE_NORMAL || e->ks.visual) feed(e, KEY_ESC);
				all(e, T1);
				int u = 0;
				for (; u < 300; u++) { all(e, T2); if (!strcmp(T2, T0)) break; feed(e, 'u'); }
				int ok = u < 300;
				if (ok) { for (int i = 0; i < u; i++) feed(e, 18); all(e, T2); ok = !strcmp(T2, T1); }
				if (!ok) { bad++; if (bad <= 5) printf("undo/redo differs (%s): run %d: %s\n", u < 300 ? "redo" : "undo never back", r, log); }
			}
			feed(e, KEY_ESC); feed(e, KEY_ESC);
			core_free(e);
		}
		printf("fuzz seed %u: %d runs, %d cursor out of range, %d undo/redo differ\n", seed, runs, oor, bad);
	}
}
