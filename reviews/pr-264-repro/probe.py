# Makes tests/test_rvp.c from tests/test_debug_front.c with the review's probes P1, P2 and P4 put after part 6's K;
# run in a built checkout: python3 reviews/pr-264-repro/probe.py && make -s test TESTS=rvp
s=open('tests/test_debug_front.c').read()
mark='\ttip_asked("B"), tip_answer("B", "2");\n\tCHECK(floats(&e, "B = 2"));\n\tcore_float(&e, NULL, 0, 0, NULL);\n'
assert s.count(mark)==1
probe=mark+r'''
	{	/* review probe P1: K's answer after Switch To Frame brought the cursor back to where K was typed */
		CHECK(!core_win_goto(&e, 'w', core_buf_shown(&e, pane)));
		core_goto(&e, 1, 0);
		CHECK(t_debug_key(&e, KEY_ENTER));   /* inner's frame */
		rows(0, LOCALS, 0, NULL, (AskRow[]){p, n}, 2, 2), rows(0, WATCH, 0, NULL, NULL, 0, 0);
		core_goto(&e, 1, 0);   /* in f.c, on main's line */
		printf("P1 before K: buf %s line %zu col %zu cur %u\n", e.buf->path, e.win->line, e.win->col, cur);
		CHECK(t_debug_key(&e, 'K'));
		tip_asked("B");
		CHECK(!core_win_goto(&e, 'w', core_buf_shown(&e, pane)));
		core_goto(&e, 2, 0);
		CHECK(t_debug_key(&e, KEY_ENTER));   /* main's frame: the cursor comes to main's line */
		printf("P1 after Enter: buf %s line %zu col %zu cur %u\n", e.buf->path, e.win->line, e.win->col, cur);
		tip_answer("B", "value at inner's frame");
		printf("P1 float %s (frame looked at: %u, asked at 0)\n", e.pop ? "SHOWN" : "none", cur);
		if (e.pop) floats(&e, "zzz");
		rows(1, LOCALS, 0, NULL, (AskRow[]){n}, 1, 1), rows(1, WATCH, 0, NULL, NULL, 0, 0);
		core_float(&e, NULL, 0, 0, NULL);
		/* P4: a Visual area longer than fits */
		CHECK(!system("python3 -c \"print('a + ' * 80 + 'b')\" > long.c") && !core_edit_file(&e, "long.c", 0));
		core_goto(&e, 0, 0), keys_feed(&e, 'v', 0), keys_feed(&e, '$', 0);
		CHECK(t_debug_key(&e, 'K'));
		CHECK(command() == SESSION_ASK);
		const char *x = (const char *)((const View *)((const Ask *)more() + 1) + 1);
		printf("P4 asked %zu bytes of a 321-byte selection, ending '%s'\n", strlen(x), x + strlen(x) - 8);
		tip_answer("x", "1");
		keys_feed(&e, KEY_ESC, 0);
		/* P2: K on a keyword, a number, a member behind ) */
		CHECK(!system("printf 'return 42;\\n(*q).len = f(x).len;\\n' > kw.c") && !core_edit_file(&e, "kw.c", 0));
		static const struct { size_t l, c; const char *what; } at[] = {{0, 0, "return"}, {0, 7, "42"}, {1, 5, "len of (*q).len"}, {1, 16, "len of f(x).len"}};
		for (int i = 0; i < 4; i++) {
			core_goto(&e, at[i].l, at[i].c);
			printf("P2 K on %s: taken %d", at[i].what, t_debug_key(&e, 'K'));
			if (command() == SESSION_ASK) printf(", asked '%s'", (const char *)((const View *)((const Ask *)more() + 1) + 1)), tip_answer("x", "1");
			printf("\n");
		}
		return 0;
	}
'''
open('tests/test_rvp.c','w').write(s.replace(mark,probe))
