/* requirements (design/FEATURES.md): F5.7 */
/* BQN's colours against Neovim's (package 12): replays the cases that
   tests/test_syntax_bqn.lua recorded (the hand cases, slices of the BQN
   repository's own files and random text from BQN's tokens, with the
   colour and style BQN's Vim syntax file gives each byte under Catppuccin
   Mocha): none may differ.  usage: test_syntax_bqn [FILE] (default the
   .txt), -v prints each case's first difference; read as Lean the
   same cases must differ, or the replay compares nothing.  Then edits to
   a long text, a " among them opening or closing a string over many lines,
   after which the faces must be those of the same text read afresh. */
#include "colours.h"

static unsigned char fresh[1 << 20];

/* in windows from the end back, as scrolling up reads them: each from
   the kept token start before it, in the state kept there */
static void all_faces(Syntax *s, Text *t, unsigned char *f)
{
	size_t r1, r2, n = text_len(t);
	while (syntax_update(s, t, NULL, &r1, &r2) == 2) ;
	/* each window into a buffer of its own size, so ASan sees a face
	   written past it */
	for (size_t z = n, a; z; z = a) {
		a = z > 1000 ? z - 1000 : 0;
		unsigned char *w = malloc(z - a);
		CHECK(w);
		syntax_faces(s, a, z, w);
		memcpy(f + a, w, z - a);
		free(w);
	}
}

int main(int argc, char **argv)
{
	const char *path = "tests/test_syntax_bqn.txt";
	int verbose = 0;
	for (int i = 1; i < argc; i++) if (!strcmp(argv[i], "-v")) verbose = 1; else path = argv[i];
	size_t ncase = 0, bytes = 0, badcase = 0, bad = replay(path, "x.bqn", verbose, &ncase, &bytes, &badcase);
	size_t z = 0;
	CHECK(replay(path, "x.lean", 0, &z, &z, &z) > 0);
	/* a " at the top makes the whole text one string, and taken away
	   none: every kept token start's state changes */
	static const char *const ins[] = { "\"", "\n", "#", "'", "x", "1e3", "_m_", "\"\"", "{", "\n\"\n", "" };
	size_t n = 0, edits = 0;
	FILE *in = fopen(path, "r");
	CHECK(in);
	while (n < 200000 && fgets(line, sizeof line, in))
		if (line[0] == 'T')
			for (const char *h = line + 2; h[0] && h[1] && n < 200000; h += 2) {
				unsigned b;
				CHECK(sscanf(h, "%2x", &b) == 1);
				text[n++] = (char)b;
			}
	fclose(in);
	text[n++] = '\n';
	Text *t = text_new(text, n);
	Syntax *s = syntax_open("x.bqn", t);
	CHECK(t && s);
	all_faces(s, t, got);
	for (int k = 0; k < 300; k++, edits++) {
		size_t len = text_len(t), pos = rnd((unsigned)len), del = rnd(4);
		if (del > len - 1 - pos) del = len - 1 - pos;
		const char *w = ins[rnd(sizeof ins / sizeof *ins)];
		if (k < 2) pos = 0, del = k, w = k ? "" : "\"";
		syntax_edit(s, t, pos, del, w, strlen(w));
		CHECK(!text_delete(t, pos, del) && !text_insert(t, pos, w, strlen(w)));
		if (k >= 2 && rnd(3)) continue;
		all_faces(s, t, got);
		len = text_len(t);
		CHECK(text_read(t, 0, text, len) == len);
		Text *t2 = text_new(text, len);
		Syntax *s2 = syntax_open("x.bqn", t2);
		all_faces(s2, t2, fresh);
		CHECK(!memcmp(got, fresh, len));
		syntax_free(s2), text_free(t2);
	}
	syntax_free(s), text_free(t);
	printf("test_syntax_bqn: %zu of %zu bytes in %zu of %zu cases differ from Neovim; %zu edits read as afresh\n", bad, bytes, badcase, ncase, edits);
	CHECK(ncase && !bad);
	return 0;
}
