	const char *only = argc > 2 ? argv[2] : "";
	if (strstr(only, "R1")) {
	run("ms/1.sql", "print 'a'\ngo\n\nselect * from nosuch\n");
	if (dump) puts(res);
	pr("R1 Msg first line of batch 2 (want 4)", "Msg 208", 0);
	}
	if (strstr(only, "R4")) {
	run("ms/4.sql", "select 1 as a\ngo\nselect * from nosuch\n");
	core_win_goto(&e, 'w', 1); CHECK(!core_new(&e, 0)); Buf *third = e.buf;
	core_win_goto(&e, 'w', core_buf_shown(&e, Q->nr)); core_win_goto(&e, 'w', core_buf_shown(&e, third->nr));
	/* previous window is now the query's; make the previous window the scratch one instead */
	printf("wins %d\n", nwins());
	{ Win *w = e.wins; while (w && !w->buf->nonumber) w = w->next; core_win_goto(&e, 'w', core_buf_shown(&e, third->nr)); core_win_goto(&e, 'w', core_buf_shown(&e, w->buf->nr)); }
	e.msg[0] = 0; { const char *m = strstr(results(), "Msg 208"); Win *w = e.win; core_goto(&e, text_line_of(w->buf->text, text_len(w->buf->text) - strlen(res) + (size_t)(m - res)), 0); }
	int r = sql_key(&e, KEY_ENTER);
	printf("R4 three windows, previous = scratch: -> %d buf=%s line %zu; scratch window still scratch: %d\n", r, e.buf == Q ? "query" : "OTHER", e.win->line + 1, core_buf_shown(&e, third->nr) != 0);
	}
	if (strstr(only, "R2")) {
	run("ms/2.sql", "select 1 as a\ngo\nselect 2 as b\ngo\nselect 3 as c\ngo\nselect 4 as d\nselect * from nosuch\n");
	typed("ggdGix\x1b");
	pr("R2 query cut to 1 line after run", "Msg 208", 0);
	}
	if (strstr(only, "R7")) {
	run("pg/7.sql", "select 1;\nselect 2;\nselect '\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9', nosuch\n");
	typed("ggdGix\x1b");
	pr("R7 pg query cut after run", "(at character", 0);
	}
	if (strstr(only, "R3")) {
	run("ms/3.sql", "select * from nosuch\n");
	int qn = Q->nr; Win *w = e.wins; while (w && !w->buf->nonumber) w = w->next;
	core_win_goto(&e, 'w', core_buf_shown(&e, qn)); CHECK(!core_edit_file(&e, "ms/0.sql", 0));
	printf("bd -> %d, query buf %s\n", core_buf_delete(&e, qn, 1), core_buf_find(&e, qn) ? "still there" : "gone");
	Q = NULL;
	core_win_goto(&e, 'w', core_buf_shown(&e, w->buf->nr));
	{ const char *m = strstr(results(), "Msg 208"); core_goto(&e, text_line_of(e.buf->text, text_len(e.buf->text) - strlen(res) + (size_t)(m - res)), 0); }
	printf("R3 Enter after :bd of the query -> %d\n", sql_key(&e, KEY_ENTER));
	}
