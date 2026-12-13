/* requirements (design/FEATURES.md): F5.7 */
/* BQN in the editor: a .bqn file's 'shiftwidth' is 2, as BQN's
   ftplugin sets it (>> and Ctrl-T indent by 2); another file keeps 4.
   Its session against a real CBQN (BQN on PATH): F5 runs the file in its
   folder (•Import finds its neighbours) and shows its output and value
   after CBQN's prompt; Enter evaluates in the scope the file left, quotes
   and lines as typed; an error's location is drawn in the file and Enter
   on it opens it; the next Run starts a fresh scope; Ctrl-C ends a long
   evaluation and a Run after it starts CBQN again; a Run while one runs
   stops it. */
#include <stdlib.h>
#include <unistd.h>
#include "grid.h"
#include "repl.h"
#include "session.h"

/* the current buffer's first line */
static const char *first(void)
{
	static char t[256];
	t[text_read(e.buf->text, 0, t, text_line_start(e.buf->text, 1) - 1)] = 0;
	return t;
}

/* the float starts with s */
static int shows(const char *s)
{
	char t[64];
	t[text_read(e.pop->buf->text, 0, t, strlen(s))] = 0;
	return !strcmp(t, s);
}

int main(void)
{
	char dir[] = "/tmp/bqnXXXXXX";
	CHECK(mkdtemp(dir) && !chdir(dir));
	FILE *f = fopen("a.bqn", "w");
	CHECK(f && fputs("F\xe2\x86\x90+\n", f) >= 0 && !fclose(f));
	f = fopen("a.txt", "w");
	CHECK(f && fputs("x\n", f) >= 0 && !fclose(f));
	CHECK(!core_open(&e, "a.bqn"));
	type(">>");
	CHECK(!strcmp(first(), "  F\xe2\x86\x90+"));
	type("A\x14\x1b");
	CHECK(!strcmp(first(), "    F\xe2\x86\x90+"));
	CHECK(!core_edit_file(&e, "a.txt", 0));
	type(">>");
	CHECK(!strcmp(first(), "    x"));

	/* the Run: •Show's line, then the file's value, then the prompt */
	CHECK((f = fopen("lib.bqn", "w")) && fputs("k⇐30\n", f) >= 0 && !fclose(f));
	CHECK((f = fopen("t.bqn", "w")) && fputs("a←1+2\n•Show a\nk←(•Import \"lib.bqn\").k\na×k\n", f) >= 0 && !fclose(f));
	CHECK(!core_edit_file(&e, "t.bqn", 0));
	Buf *src = e.buf;
	CHECK(repl_interactions(&e) == -1 && strstr(e.msg, "F5"));
	CHECK(!repl_key(&e, KEY_CTRL_C));
	keys_input(&e, KEY_F5, 0);
	until("3\n90\n   \n");
	CHECK(!strcmp(shown(), "3\n90\n   \n") && e.buf == src);

	/* Enter: in the file's scope, quotes and line breaks as typed */
	CHECK(!core_win_goto(&e, 'j', 1));
	keys_input(&e, 'A', 0);
	type("a×k\n");
	until("   a×k\n90\n   \n");
	type("≠\"q\"\"x\"\n");
	until("   ≠\"q\"\"x\"\n3\n   \n");
	/* a blank line: Enter takes the prompt's blanks, as an autoindent's;
	   a line typed before CBQN's answer waits for it */
	type("\na\n");
	usleep(300000);   /* both answers in the pipe before the loop reads */
	until("3\n\n   a\n3\n   \n");
	CHECK(e.mode == MODE_INSERT && e.win->line + 1 == core_lines(&e));
	/* every \r before a break goes: CBQN for Windows ends lines in \r\n,
	   and a source line it shows keeps its own \r */
	type("•Out \"a\"∾2⥊@+13\n");
	until("   •Out \"a\"∾2⥊@+13\na\n\"a\r\r\"\n   \n");

	/* an error in the file: its place drawn there, Enter on it opens it */
	CHECK((f = fopen("e.bqn", "w")) && fputs("a←1\nF←{𝕩+\"a\"}\nF \"b\"\n", f) >= 0 && !fclose(f));
	keys_input(&e, 0x1b, 0);
	CHECK(!core_edit_file(&e, "e.bqn", 0));
	Buf *bad = e.buf;
	keys_input(&e, KEY_F5, 0);
	until("  F \"b\"\n  ^\n   \n");
	CHECK(!strncmp(shown(), "Error: 𝕨+𝕩: Unexpected argument types\n/", 40));
	CHECK(!strstr(shown(), "\nat "));   /* the Run's own command is not shown */
	unsigned char fc[16];
	CHECK(bad->faces);
	bad->faces(bad, text_line_start(bad->text, 1), text_line_start(bad->text, 1) + 13, fc);
	for (int i = 0; i < 13; i++) CHECK((fc[i] == FACE_DIAG_UNDER_ERROR) == (i == 9));
	/* the error is drawn in the file Run only */
	src->faces(src, 0, 16, fc);
	for (int i = 0; i < 16; i++) CHECK(fc[i] != FACE_DIAG_UNDER_ERROR);
	CHECK(!core_win_goto(&e, 'j', 1));
	core_goto(&e, 0, 0);
	keys_input(&e, KEY_ENTER, 0);   /* off a location: Vim's Enter */
	CHECK(e.buf != bad && e.win->line == 1);
	keys_input(&e, KEY_ENTER, 0);
	CHECK(e.buf == bad && e.win->line == 1 && e.win->col == 9);

	/* the scope the file left, then a fresh one for the next Run */
	CHECK(!core_win_goto(&e, 'j', 1));
	type("GAa\n");
	until("   a\n1\n   \n");
	/* lines put in at once (a paste) go as one input */
	keys_input(&e, 0x1b, 0);
	Buf *ib = ibuf();
	CHECK(!core_buf_edit(&e, ib, text_len(ib->text) - 1, 0, "a\n10×a", strlen("a\n10×a")));
	type("GA\n");
	until("1\na\n10×a\n10\n   \n");   /* Esc took the prompt's blanks */
	/* the keymap types glyphs here too: \= is × */
	type("a\\=3\n");
	until("   a×3\n3\n   \n");
	/* Tab after a '\' is Insert mode's, as in a file: the lmap ends the
	   '\' (no Lean completion) and Tab gives 'softtabstop' 2 */
	type("≠\"\\\t\"\n");
	until("   ≠\"\\  \"\n3\n   \n");
	keys_input(&e, 0x1b, 0);
	CHECK(!core_win_goto(&e, 'k', 1) && e.buf == bad);
	CHECK(!core_edit_file(&e, "t.bqn", 0));
	keys_input(&e, KEY_F5, 0);
	until("3\n90\n   \n");
	CHECK(!core_win_goto(&e, 'j', 1));
	core_goto(&e, 1, 0);
	keys_input(&e, KEY_ENTER, 0);   /* the last Run's location is gone */
	CHECK(e.buf != bad);
	type("GAF\na\n");   /* a, typed before F's error, waits for it */
	usleep(300000);
	until("   F\n   a\nError: Undefined identifier\nat F\n   ^\n3\n   \n");

	/* Ctrl-C ends a long evaluation; the next Run starts CBQN again */
	type("{𝕩+1}⍟1e12 0\n");
	for (int i = 0; i < 20; i++) loop_once(10);
	CHECK(repl_key(&e, KEY_CTRL_C));
	until("BQN exited with code 143\n\n");
	CHECK(!repl_key(&e, KEY_CTRL_C));
	type("x\n");   /* no process: Enter is Vim's */
	CHECK(!strcmp(shown() + strlen(shown()) - 7, "143\nx\n\n") && !strstr(e.msg, "gone"));
	keys_input(&e, KEY_F5, 0);
	until("3\n90\n   \n");

	/* a Run while one runs stops it: none of its output after */
	type("{𝕩+1}⍟1e12 0\n");
	for (int i = 0; i < 20; i++) loop_once(10);
	keys_input(&e, KEY_F5, 0);
	until("3\n90\n   \n");
	CHECK(!strcmp(shown(), "3\n90\n   \n"));
	/* Enter before the input's start is Vim's: nothing goes */
	keys_input(&e, 0x1b, 0);   /* which takes the prompt's blanks */
	core_goto(&e, 1, 0);
	type("A\n");
	for (int i = 0; i < 30; i++) loop_once(10);
	CHECK(!strcmp(shown(), "3\n90\n\n\n"));
	keys_input(&e, 0x1b, 0);
	type("u");
	/* the Run writes the file first: what was typed in it counts */
	CHECK(!core_win_goto(&e, 'k', 1) && e.buf == src);
	type("Go7×6\x1b");
	keys_input(&e, KEY_F5, 0);
	until("3\n42\n   \n");   /* the value of the last line typed */

	/* K: BQN's help for the glyph under the cursor, any spelling of it; in
	   the session too; none for a letter */
	CHECK((f = fopen("k.bqn", "w")) && fputs("⍉a 𝕏\n", f) >= 0 && !fclose(f));
	CHECK(!core_edit_file(&e, "k.bqn", 0));
	type("K");
	CHECK(e.pop && shows("# Circle Backslash (`⍉`)"));
	type("wwK");
	CHECK(e.pop && shows("# Mathematical Double-struck X (`𝕩`)"));
	type("0lK");
	CHECK(!strcmp(e.msg, "BQN: no help for a"));
	type("AK\x1b");   /* Insert mode's K is typed */
	CHECK(!strcmp(first(), "⍉a 𝕏K"));

	/* SPC i g: the glyph picker, matched by name, inserts before the
	   cursor and types on; none in another file */
	type("0 ig");
	type("reorder\n");
	CHECK(e.mode == MODE_INSERT);
	type("x\x1b");
	CHECK(!strcmp(first(), "⍉x⍉a 𝕏K"));
	type(" igright argument\n\x1b");   /* 𝕩's line, then 𝕏's */
	CHECK(!strcmp(first(), "⍉𝕩x⍉a 𝕏K"));
	CHECK(!core_edit_file(&e, "a.txt", 0));
	type(" ig\x1bu");   /* no map: the keys run as typed, as which-key does */
	CHECK(e.mode == MODE_NORMAL && !strcmp(first(), "    x"));
	CHECK(!core_win_goto(&e, 'j', 1));
	type("G igpi\n\x1b");   /* the session is BQN's too */
	CHECK(strstr(shown(), "π"));
	type("GA≠1\x1bhK");
	CHECK(e.pop && shows("# Not Equal (`≠`)"));
	printf("test_bqn: 'shiftwidth' 2 in BQN; its session runs, evaluates, shows mistakes, breaks; K shows a glyph's help\n");
	return 0;
}
