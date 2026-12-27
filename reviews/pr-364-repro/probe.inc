	/* ---- review probes ---- */
	{
		char gq[300];
		snprintf(gq, sizeof gq, "%s/sub/g.c", dir);
		CHECK(t_debug_key(&e, KEY_CS_F9) && !nbp && !core_edit_file(&e, "sub/g.c", 0));
		core_goto(&e, 4, 0);
		CHECK(t_debug_key(&e, KEY_F9) && t_debug_start(&e, "prog.exe") == 0 && command() == SESSION_OPEN);
		stop(TARGET_MODULE, 0);
		places("sub/g.c", 5, 0x1000);
		ran(ENGINE_RUN, 2, 0x1000);
		typed(&e, "ggOx\x1b");
		event((SessionEvent){.stop = {.kind = TARGET_TRAP, .thread = 7, .addr = 0x1000}}, "", 0);
		frame(gq, 5);
		printf("PROBE A: after a line put above, stop at the breakpoint (program line 5): msg '%s' cursor line %zu; signs of lines 4,5,6 (from 1): %d %d %d\n", e.msg, e.win->line + 1, t_debug_sign(e.buf, 3), t_debug_sign(e.buf, 4), t_debug_sign(e.buf, 5));
		/* Run To Cursor on the breakpoint's own statement */
		core_goto(&e, 9, 0);
		CHECK(t_debug_key(&e, KEY_C_F10) && command() == SESSION_ASK);
		printf("PROBE A2: Run To Cursor on shown line 10 (the program's 9) asks '%s'\n", (const char *)((const Ask *)more() + 1));
		event((SessionEvent){.asked = true, .tag = CURSOR}, "", 0);
		CHECK(t_debug_key(&e, KEY_S_F5) && command() == SESSION_QUIT);
		event((SessionEvent){.gone = true}, "", 0);
		typed(&e, "u");
	}
	{   /* B: fresh file, edited, written, :bd, opened again */
		CHECK(t_debug_key(&e, KEY_CS_F9) && !nbp && !system("seq 20 > q1.c") && !core_edit_file(&e, "q1.c", 0));
		int nr = e.buf->nr;
		CHECK(t_debug_start(&e, "prog.exe") == 0 && command() == SESSION_OPEN);
		stop(TARGET_MODULE, 0);
		ran(ENGINE_RUN, 0, 0);
		typed(&e, "ggOx\x1b:w\r"); printf("PROBE B: :bd %d\n", core_buf_delete(&e, e.buf->nr, 0));
		printf("PROBE B: after :w :bd buffer '%s' msg '%s'\n", e.buf->path ? e.buf->path : "(none)", e.msg);
		CHECK(!core_edit_file(&e, "q1.c", 0));
		char l0[8] = {0}; text_read(e.buf->text, 0, l0, 1);
		core_goto(&e, 5, 0), e.msg[0] = 0;
		CHECK(t_debug_key(&e, KEY_F9));
		printf("PROBE B: nr %d -> %d, undo_seq %lu, first char '%s'; F9 on shown line 6: sign %d msg '%s'\n", nr, e.buf->nr, undo_seq(e.buf->undo), l0, t_debug_sign(e.buf, 5), e.msg);
		if (command() == SESSION_HALT) {
			stop(TARGET_HALT, 0);
			if (command() == SESSION_ASK) printf("PROBE B: the run asks '%s' (the program has the statement on line 5)\n", (const char *)((const Ask *)more() + 1)), event((SessionEvent){.asked = true, .tag = ((const Ask *)more())->tag}, "", 0);
			while (command() != (uint32_t)-1) {}
		}
		CHECK(t_debug_key(&e, KEY_S_F5));
		while (command() != (uint32_t)-1) {}
		event((SessionEvent){.gone = true}, "", 0);
	}
	{   /* C: a file edited and written before the start, :bd and opened again while it runs */
		CHECK(t_debug_key(&e, KEY_CS_F9) && !nbp && !system("seq 20 > q2.c") && !core_edit_file(&e, "q2.c", 0));
		typed(&e, "ggOx\x1b:w\r");
		int nr = e.buf->nr;
		unsigned long s0 = undo_seq(e.buf->undo);
		CHECK(t_debug_start(&e, "prog.exe") == 0 && command() == SESSION_OPEN);
		stop(TARGET_MODULE, 0);
		ran(ENGINE_RUN, 0, 0);
		printf("PROBE C: :bd %d\n", core_buf_delete(&e, e.buf->nr, 0));
		CHECK(!core_edit_file(&e, "q2.c", 0));
		core_goto(&e, 5, 0), e.msg[0] = 0;
		CHECK(t_debug_key(&e, KEY_F9));
		printf("PROBE C: nr %d -> %d, undo_seq %lu -> %lu, text unchanged; F9: sign %d msg '%s'\n", nr, e.buf->nr, s0, undo_seq(e.buf->undo), t_debug_sign(e.buf, 5), e.msg);
		while (command() != (uint32_t)-1) {}
		CHECK(t_debug_key(&e, KEY_S_F5));
		while (command() != (uint32_t)-1) {}
		event((SessionEvent){.gone = true}, "", 0);
	}
	{   /* D: a file of more than 10000 lines changed outside and read again */
		CHECK(t_debug_key(&e, KEY_CS_F9) && !nbp && !system("seq 12000 > big.c") && !core_edit_file(&e, "big.c", 0));
		CHECK(t_debug_start(&e, "prog.exe") == 0 && command() == SESSION_OPEN);
		stop(TARGET_MODULE, 0);
		ran(ENGINE_RUN, 0, 0);
		CHECK(!system("sleep 1.1; (echo new; seq 12000) > big.c.t && mv big.c.t big.c"));
		char l0[8] = {0};
		for (int i = 0; i < 300 && l0[0] != 'n'; i++) { loop_once(20); text_read(e.buf->text, 0, l0, 1); }
		core_goto(&e, 5, 0), e.msg[0] = 0;
		CHECK(t_debug_key(&e, KEY_F9));
		printf("PROBE D: reloaded: first char '%s', lines %zu, undo_seq %lu; F9 on shown line 6: sign %d msg '%s'\n", l0, text_lines(e.buf->text), undo_seq(e.buf->undo), t_debug_sign(e.buf, 5), e.msg);
		if (command() == SESSION_HALT) {
			stop(TARGET_HALT, 0);
			if (command() == SESSION_ASK) printf("PROBE D: the run asks '%s' (the program has the statement on line 5)\n", (const char *)((const Ask *)more() + 1));
		}
		while (command() != (uint32_t)-1) {}
		CHECK(t_debug_key(&e, KEY_S_F5));
		while (command() != (uint32_t)-1) {}
		event((SessionEvent){.gone = true}, "", 0);
	}
	{   /* E: equal undo state, equal text? */
		static char t0[4096], t1[4096];
		static const char *const ops[] = {"ix\x1b", "oy\x1b", "dd", "u", "u", "\x12", "g-", "g+", "Az\x1b", "u"};
		CHECK(!system("seq 20 > q3.c") && !core_edit_file(&e, "q3.c", 0));
		long bad = 0, hits = 0;
		for (unsigned seed = 1; seed <= 200; seed++) {
			srand(seed);
			for (int k = rand() % 6; k--;) typed(&e, ops[rand() % 10]);
			unsigned long s0 = undo_seq(e.buf->undo);
			size_t n0 = text_read(e.buf->text, 0, t0, sizeof t0 - 1);
			for (int k = 0; k < 100; k++) {
				typed(&e, ops[rand() % 10]);
				if (undo_seq(e.buf->undo) != s0) continue;
				size_t n1 = text_read(e.buf->text, 0, t1, sizeof t1 - 1);
				hits++;
				if (n1 != n0 || memcmp(t0, t1, n0)) { if (!bad++) printf("PROBE E: seed %u step %d: undo_seq %lu again, text differs\n", seed, k, s0); break; }
			}
		}
		printf("PROBE E: 200 walks: the start's undo_seq met %ld times, text differed in %ld walks\n", hits, bad);
		typed(&e, ":e!\r");
	}
	{   /* F: a file first opened since the start, not touched: must not wait; and one written in the start's own second, before it */
		CHECK(t_debug_key(&e, KEY_CS_F9) && !nbp && !system("seq 20 > o1.c; sleep 1.2"));
		CHECK(!core_edit_file(&e, "f.c", 0));
		int same = 0;
		struct timespec ts;
		do { clock_gettime(CLOCK_REALTIME, &ts); } while (ts.tv_nsec > 100000000);   /* early in a second */
		CHECK(!system("seq 20 > o2.c"));
		CHECK(t_debug_start(&e, "prog.exe") == 0 && command() == SESSION_OPEN);
		struct stat s2; stat("o2.c", &s2); same = s2.st_mtime == started;
		stop(TARGET_MODULE, 0);
		ran(ENGINE_RUN, 0, 0);
		CHECK(!core_edit_file(&e, "o1.c", 0));
		core_goto(&e, 5, 0), e.msg[0] = 0;
		CHECK(t_debug_key(&e, KEY_F9));
		printf("PROBE F: a file written 1.2 s before the start, opened since: sign %d msg '%s'\n", t_debug_sign(e.buf, 5), e.msg);
		CHECK(!core_edit_file(&e, "o2.c", 0));
		core_goto(&e, 5, 0), e.msg[0] = 0;
		CHECK(t_debug_key(&e, KEY_F9));
		printf("PROBE F2: a file written before the start in its second (same second: %d), opened since: sign %d msg '%s'\n", same, t_debug_sign(e.buf, 5), e.msg);
		while (command() != (uint32_t)-1) {}
		CHECK(t_debug_key(&e, KEY_S_F5));
		while (command() != (uint32_t)-1) {}
		event((SessionEvent){.gone = true}, "", 0);
	}
	{   /* G: the cost of the hash: a 69 MB file open at the start, F9 in it while it runs */
		CHECK(t_debug_key(&e, KEY_CS_F9) && !nbp && !system("seq 9000000 > huge.c") && !core_edit_file(&e, "huge.c", 0));
		struct timespec a, b, c;
		for (int r = 0; r < 5; r++) {
			clock_gettime(CLOCK_MONOTONIC, &a);
			CHECK(t_debug_start(&e, "prog.exe") == 0 && command() == SESSION_OPEN);
			clock_gettime(CLOCK_MONOTONIC, &b);
			stop(TARGET_MODULE, 0);
			while (command() != (uint32_t)-1) {}
			core_goto(&e, 5, 0);
			clock_gettime(CLOCK_MONOTONIC, &b), b = b;
			struct timespec f0, f1;
			clock_gettime(CLOCK_MONOTONIC, &f0);
			CHECK(t_debug_key(&e, KEY_F9));
			clock_gettime(CLOCK_MONOTONIC, &f1);
			clock_gettime(CLOCK_MONOTONIC, &c);
			printf("PROBE G: run %d: F9 in a %zu byte file while it runs: %.1f ms (sign %d)\n", r, text_len(e.buf->text), (double)(f1.tv_sec - f0.tv_sec) * 1e3 + (double)(f1.tv_nsec - f0.tv_nsec) / 1e6, t_debug_sign(e.buf, 5));
			CHECK(t_debug_key(&e, KEY_F9));
			while (command() != (uint32_t)-1) {}
			CHECK(t_debug_key(&e, KEY_S_F5));
			while (command() != (uint32_t)-1) {}
			event((SessionEvent){.gone = true}, "", 0);
		}
		for (int r = 0; r < 5; r++) {
			clock_gettime(CLOCK_MONOTONIC, &a);
			CHECK(t_debug_start(&e, "prog.exe") == 0);
			clock_gettime(CLOCK_MONOTONIC, &b);
			printf("PROBE G: run %d: the start with it open: %.1f ms\n", r, (double)(b.tv_sec - a.tv_sec) * 1e3 + (double)(b.tv_nsec - a.tv_nsec) / 1e6);
			while (command() != (uint32_t)-1) {}
			CHECK(t_debug_key(&e, KEY_S_F5));
			while (command() != (uint32_t)-1) {}
			event((SessionEvent){.gone = true}, "", 0);
		}
		CHECK(!core_edit_file(&e, "f.c", 0) && !system("rm huge.c"));
	}
