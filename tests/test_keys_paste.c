/* requirements (design/FEATURES.md): F2.6 */
/* A paste (keys.h KEY_PASTE) goes in as text, whatever it holds and whoever
   takes the keys: one undo step, no key of it run, no indent added; on the
   command line and in a password its first line only; a half-typed command
   dropped; one that lost bytes not put in at all; repeated by . and by a
   macro.  tools/conform.py compares pastes in the text and on the command
   line with Neovim's; what it cannot see is here. */
#include <string.h>
#include <unistd.h>
#include "check.h"
#include "core.h"
#include "keys.h"
#include "../src/keys/k.h"
#include "paste.h"

static Editor e;
static char path[] = "/tmp/homeros-paste-XXXXXX";

static void type(const char *s) { for (; *s; s++) keys_input(&e, *s == 27 ? KEY_ESC : *s == '\n' ? KEY_ENTER : (unsigned char)*s, s[1] != 0); }

static int is(const char *want)
{
	static char b[1024];
	b[text_read(e.buf->text, 0, b, sizeof b - 1)] = 0;
	if (strcmp(b, want)) fprintf(stderr, "text: [%s]\nwant: [%s]\n", b, want);
	return !strcmp(b, want);
}

static int cmd_is(const char *s) { return e.mode == MODE_CMDLINE && e.cmdlen == strlen(s) && e.cmdpos == e.cmdlen && !memcmp(e.cmd, s, e.cmdlen); }

static char secret[300];
static void got(Editor *ed, const char *s) { (void)ed; strcpy(secret, s); }

int main(void)
{
	int fd = mkstemp(path);
	CHECK(fd >= 0 && write(fd, "\tab\n", 4) == 4 && !close(fd) && !core_open(&e, path));

	/* Normal mode: after the cursor, in one step; keys, an Esc and an
	   indent in it are text, and the line above's indent is not added */
	type("0");
	paste(&e, "x\n\tdd\x1bu\n  y");
	CHECK(is("\tx\n\tdd\x1bu\n  yab\n") && e.mode == MODE_NORMAL && e.win->line == 2 && e.win->col == 2);
	type("u");
	CHECK(is("\tab\n"));
	/* Insert mode: one step with what is typed around it */
	type("A(");
	paste(&e, "\n1\n2");
	type(")\x1b");
	CHECK(is("\tab(\n1\n2)\n"));
	type("u0");
	CHECK(is("\tab\n"));

	/* half-typed commands go: an operator, a register, r, a leader key */
	const char *half[] = { "d", "\"a", "r", "2f", "g", " ", "q" };
	for (size_t i = 0; i < sizeof half / sizeof *half; i++) {
		type(half[i]);
		paste(&e, "Z");
		if (strcmp(half[i], " ")) CHECK(is("\tZab\n"));
		else CHECK(is("\taZb\n"));   /* SPC with no map is a motion */
		type("u0");
	}

	const char *arg[] = { "i\x16", "i\x12", "i\x16u" };   /* and in Insert mode CTRL-V's and CTRL-R's */
	for (size_t i = 0; i < sizeof arg / sizeof *arg; i++) {
		type(arg[i]);
		paste(&e, "Z");
		type("a\x1b");
		CHECK(is("Za\tab\n"));
		type("u0");
	}

	/* . and a macro paste the text again */
	paste(&e, "+-");
	type(".");
	CHECK(is("\t+-+-ab\n"));
	type("uu0qq");
	paste(&e, "<\xc3\x80\n\x80>");   /* U+00C0's second byte, and a lone one, are K_SPECIAL in a register */
	type("q2@q");
	CHECK(is("\t<\xc3\x80\n\x80><\xc3\x80\n\x80><\xc3\x80\n\x80>ab\n"));
	type("uuu0");
	CHECK(is("\tab\n"));

	/* the command line: the first line, not run; CTRL-R does not take it;
	   past its room a whole character less */
	type(":s/a/");
	paste(&e, "c/\nggdG");
	CHECK(cmd_is("s/a/c/") && is("\tab\n"));
	type("\x12");
	paste(&e, "g");
	CHECK(cmd_is("s/a/c/g"));
	char big[601];
	for (int i = 0; i < 300; i++) memcpy(big + 2 * i, "\xc3\xa9", 3);
	type("\x1b:xy");
	paste(&e, big);
	CHECK(e.cmdlen == sizeof e.cmd - 2 && e.cmdpos == e.cmdlen && !memcmp(e.cmd + 2, big, e.cmdlen - 2));
	type("\x1b");

	/* a password: the first line, and no copy of it left behind */
	keys_secret(&e, "pw:", got);
	paste(&e, "s3cret\nmore");
	CHECK(!strstr(e.msg, "s3") && pasted.n == 11 && !memchr(pasted.s, 's', 11));
	type("!\n");
	CHECK(!strcmp(secret, "s3cret!") && is("\tab\n"));

	/* a full queue that dropped bytes: nothing goes in, and it says so */
	keys_input(&e, KEY_PASTE_START, 1);
	keys_input(&e, KEY_PASTE + 'a', 1);
	keys_input(&e, KEY_PASTE_END + 2, 0);
	CHECK(is("\tab\n") && strstr(e.msg, "lost text"));
	paste(&e, "ok");
	CHECK(is("\tokab\n"));
	/* one whose start was lost too is not the last one's end */
	keys_input(&e, KEY_PASTE + 'Z', 1);
	keys_input(&e, KEY_PASTE_END + 3, 0);
	CHECK(is("\tokab\n") && strstr(e.msg, "lost text"));

	core_free(&e);
	unlink(path);
	puts("test_keys_paste: ok");
	return 0;
}
