/* src/org's agenda (org_agenda) on fixed files against Org's own answer,
   recorded with tools/org_agenda.el (Org 9.8.7, Emacs 31.1, Davy's
   settings): the week and day agenda (deadline warnings, scheduled and
   Sched.Nx, a range, the log's closed and clocked entries, the time grid, a
   habit's graph, COMMENT and ARCHIVE skipped), the TODO list (categories
   from a drawer, #+FILETAGS and a "nil" one, priorities, a src block) and
   tags matches (tags, LEVEL, PRIORITY, TODO, a drawer number, a time, the
   TODO part, Org's error on an empty piece, its <> on times that means =).
   tools/org_agenda.py compares random files the same way. */
#include <string.h>
#include "check.h"
#include "org.h"
#include "date.h"

static const char F0[] =
	"* TODO Water plants\n"
	"SCHEDULED: <2025-11-13 Thu .+2d>\n"
	":PROPERTIES:\n"
	":STYLE: habit\n"
	":END:\n"
	":LOGBOOK:\n"
	"- State \"DONE\"       from \"TODO\"       [2025-11-11 Tue 08:00]\n"
	"- State \"DONE\"       from \"TODO\"       [2025-11-09 Sun 08:10]\n"
	":END:\n"
	"* Birthday :family:\n"
	"<2025-11-20 Thu +1y>\n"
	"* COMMENT Hidden\n"
	"<2025-11-15 Sat>\n"
	"* Old stuff :ARCHIVE:\n"
	"** Archived meeting\n"
	"<2025-11-15 Sat 09:00>\n"
	"* Pay rent\n"
	"<2025-11-13 Thu>\n"
	"* Pay gas\n"
	"<2025-11-13 Thu>\n";
static const char F1[] =
	"#+CATEGORY: work\n"
	"#+FILETAGS: :job:\n"
	"* TODO [#A] Ship the release             :urgent:\n"
	"DEADLINE: <2025-11-15 Sat 17:00>\n"
	"* NEXT Review PR 9am\n"
	"SCHEDULED: <2025-11-12 Wed>\n"
	"* WAIT Call Bob at 14:30\n"
	"SCHEDULED: <2025-11-15 Sat>\n"
	"* TODO Report\n"
	"DEADLINE: <2025-11-18 Tue -5d>\n"
	"* DONE Old deadline\n"
	"CLOSED: [2025-11-14 Fri 16:20] DEADLINE: <2025-11-14 Fri>\n"
	"* Conference\n"
	"<2025-11-13 Thu 10:00>--<2025-11-16 Sun 12:00>\n"
	"* Lunch with Ann\n"
	"<2025-11-17 Mon 12:30-13:30>\n"
	"* Hours\n"
	":LOGBOOK:\n"
	"CLOCK: [2025-11-14 Fri 09:00]--[2025-11-14 Fri 11:30] =>  2:30\n"
	":END:\n"
	"* Call plumber\n"
	"<2025-11-13 Thu>\n";
static const char F2[] =
	":PROPERTIES:\n"
	":CATEGORY: top\n"
	":END:\n"
	"#+FILETAGS: :ft:\n"
	"* TODO [#C] Low priority\n"
	"* NEXT [#A] High priority :x:\n"
	"** WAIT   Nested, inherits :y:\n"
	":PROPERTIES:\n"
	":CATEGORY: nil\n"
	":END:\n"
	"* DONE Finished\n"
	"* TODO COMMENT Skipped\n"
	"* Parent :ARCHIVE:\n"
	"** TODO Archived child\n"
	"* TODO Body\n"
	"#+begin_src C\n"
	"* TODO not a heading\n"
	"#+end_src\n";
static const char F3[] =
	"* CANCELLED Gone\n"
	"* TODO [#5] Numbered\n"
	":PROPERTIES:\n"
	":CATEGORY: errands\n"
	":END:\n";
static const char F4[] =
	"#+CATEGORY: proj\n"
	"* TODO [#A] Alpha :work:\n"
	"SCHEDULED: <2025-11-14 Fri> DEADLINE: <2025-11-20 Thu>\n"
	":PROPERTIES:\n"
	":Effort: 1:00\n"
	":N: 5\n"
	":END:\n"
	"** NEXT Beta :urgent:\n"
	"DEADLINE: <2025-11-20 Thu>\n"
	"** WAIT Gamma :home:\n"
	":PROPERTIES:\n"
	":N: 12\n"
	":CATEGORY: other\n"
	":END:\n"
	"* DONE [#B] Delta :work:home:\n"
	"* Epsilon\n"
	"SCHEDULED: <2025-11-16 Sun>\n";

static const struct {
	int nf;
	struct { const char *name, *s; } f[2];
	long now;
	char key;
	const char *match, *want, *at;   /* want NULL: Org errs; at: each line's file and byte, - none */
} cases[] = {
	/* first: a week with no entries at all, before any call has made
	   room for one */
	{ 1, { { "e.org", "* Nothing\n" } }, 29386530, 'a', "",
	  "Week-agenda (W46):\n"
	  "Monday     10 November 2025 W46\n"
	  "Tuesday    11 November 2025\n"
	  "Wednesday  12 November 2025\n"
	  "Thursday   13 November 2025\n"
	  "Friday     14 November 2025\n"
	  "Saturday   15 November 2025\n"
	  "Sunday     16 November 2025\n",
	  "- - - - - - - -" },
	/* one behaviour each, Org's answers (PR 203's review planted them) */
	/* a -5m warning: 5 times 30.4 days */
	{ 1, { { "a.org", "* TODO a\n"
	      "DEADLINE: <2026-04-15 Wed -5m>\n" } }, 29386530, 'a', "",
	  "Week-agenda (W46):\n"
	  "Monday     10 November 2025 W46\n"
	  "Tuesday    11 November 2025\n"
	  "Wednesday  12 November 2025\n"
	  "Thursday   13 November 2025\n"
	  "Friday     14 November 2025\n"
	  "Saturday   15 November 2025\n"
	  "  a:          In 151 d.:  TODO a\n"
	  "Sunday     16 November 2025\n",
	  "- - - - - - - a 19 -" },
	/* an hour repeater shows on the days a repeat falls */
	{ 1, { { "a.org", "* a\n"
	      "<2025-11-10 Mon 10:00 +49h>\n" } }, 29386530, 'a', "",
	  "Week-agenda (W46):\n"
	  "Monday     10 November 2025 W46\n"
	  "  a:          10:00 ┄┄┄┄┄ a\n"
	  "Tuesday    11 November 2025\n"
	  "Wednesday  12 November 2025\n"
	  "  a:          10:00 ┄┄┄┄┄ a\n"
	  "Thursday   13 November 2025\n"
	  "Friday     14 November 2025\n"
	  "  a:          10:00 ┄┄┄┄┄ a\n"
	  "Saturday   15 November 2025\n"
	  "Sunday     16 November 2025\n"
	  "  a:          10:00 ┄┄┄┄┄ a\n",
	  "- - a 4 - - a 4 - - a 4 - - a 4" },
	/* a month repeater on its own day shows (prefer past takes the later date) */
	{ 1, { { "a.org", "* a\n"
	      "<2025-09-15 Mon +1m>\n" } }, 29386530, 'a', "",
	  "Week-agenda (W46):\n"
	  "Monday     10 November 2025 W46\n"
	  "Tuesday    11 November 2025\n"
	  "Wednesday  12 November 2025\n"
	  "Thursday   13 November 2025\n"
	  "Friday     14 November 2025\n"
	  "Saturday   15 November 2025\n"
	  "  a:          a\n"
	  "Sunday     16 November 2025\n",
	  "- - - - - - - a 4 -" },
	/* the habit with its deadline today goes first (+50) */
	{ 1, { { "a.org", "* TODO h2\n"
	      "SCHEDULED: <2025-11-02 Sun .+1d/15d>\n"
	      ":PROPERTIES:\n"
	      ":STYLE: habit\n"
	      ":END:\n"
	      "* TODO h1\n"
	      "SCHEDULED: <2025-11-13 Thu .+1d/3d>\n"
	      ":PROPERTIES:\n"
	      ":STYLE: habit\n"
	      ":END:\n" } }, 29386530, 'a', "",
	  "Week-agenda (W46):\n"
	  "Monday     10 November 2025 W46\n"
	  "Tuesday    11 November 2025\n"
	  "Wednesday  12 November 2025\n"
	  "Thursday   13 November 2025\n"
	  "Friday     14 November 2025\n"
	  "Saturday   15 November 2025\n"
	  "  a:          TODO h1                                                  !       \n"
	  "  a:          TODO h2                                                  !       \n"
	  "Sunday     16 November 2025\n",
	  "- - - - - - - a 101 a 21 -" },
	/* a habit whose deadline repeat is its repeat: Org's error */
	{ 1, { { "a.org", "* TODO h\n"
	      "SCHEDULED: <2025-11-14 Fri .+2d/2d>\n"
	      ":PROPERTIES:\n"
	      ":STYLE: habit\n"
	      ":END:\n" } }, 29386530, 'a', "",
	  NULL, NULL },
	/* [#70] is no priority */
	{ 1, { { "a.org", "* TODO [#70] a\n"
	      "* TODO [#A] b\n"
	      "* TODO c\n" } }, 29386530, 't', "",
	  "Global list of TODO items of type: ALL\n"
	  "Press ‘N r’ (e.g. ‘0 r’) to search again: (0)[ALL] (1)CANCELLED (2)DONE (3)WAIT\n"
	  "                      (4)NEXT (5)TODO\n"
	  "  a:          TODO [#A] b\n"
	  "  a:          TODO [#70] a\n"
	  "  a:          TODO c\n",
	  "- - - a 15 a 0 a 29" },
	/* '::' is no tag group */
	{ 1, { { "a.org", "* TODO a ::\n" } }, 29386530, 't', "",
	  "Global list of TODO items of type: ALL\n"
	  "Press ‘N r’ (e.g. ‘0 r’) to search again: (0)[ALL] (1)CANCELLED (2)DONE (3)WAIT\n"
	  "                      (4)NEXT (5)TODO\n"
	  "  a:          TODO a ::\n",
	  "- - - a 0" },
	/* a time before ']' stays in the text */
	{ 1, { { "a.org", "* a 10:00]\n"
	      "<2025-11-15 Sat>\n" } }, 29386530, 'a', "",
	  "Week-agenda (W46):\n"
	  "Monday     10 November 2025 W46\n"
	  "Tuesday    11 November 2025\n"
	  "Wednesday  12 November 2025\n"
	  "Thursday   13 November 2025\n"
	  "Friday     14 November 2025\n"
	  "Saturday   15 November 2025\n"
	  "               7:30 ┄┄┄┄┄ ← now ───────────────────────────────────────────────\n"
	  "               8:00 ┄┄┄┄┄ ┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄\n"
	  "  a:          10:00 ┄┄┄┄┄ a 10:00]\n"
	  "              10:00 ┄┄┄┄┄ ┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄\n"
	  "              12:00 ┄┄┄┄┄ ┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄\n"
	  "              14:00 ┄┄┄┄┄ ┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄\n"
	  "              16:00 ┄┄┄┄┄ ┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄\n"
	  "              18:00 ┄┄┄┄┄ ┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄\n"
	  "              20:00 ┄┄┄┄┄ ┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄\n"
	  "Sunday     16 November 2025\n",
	  "- - - - - - - - - a 11 - - - - - - -" },
	/* the ISO week of a Monday counts from its Thursday */
	{ 1, { { "a.org", "* a\n"
	      "<2025-12-31 Wed>\n" } }, 29452770, 'a', "",
	  "Week-agenda (W01):\n"
	  "Monday     29 December 2025 W01\n"
	  "Tuesday    30 December 2025\n"
	  "Wednesday  31 December 2025\n"
	  "  a:          a\n"
	  "Thursday    1 January 2026\n"
	  "Friday      2 January 2026\n"
	  "Saturday    3 January 2026\n"
	  "Sunday      4 January 2026\n",
	  "- - - - a 4 - - - -" },
	/* the default priority in a match is B */
	{ 1, { { "a.org", "* TODO a\n"
	      "* TODO [#C] b\n"
	      "* TODO [#B] c\n" } }, 29386530, 'm', "PRIORITY=\"B\"",
	  "Headlines with TAGS match: PRIORITY=\"B\"\n"
	  "Press ‘C-u r’ to search again\n"
	  "  a:          TODO a\n"
	  "  a:          TODO [#B] c\n",
	  "- - a 0 a 23" },
	/* <+1m> in a match is 31 days */
	{ 1, { { "a.org", "* TODO a\n"
	      "SCHEDULED: <2025-12-15 Mon 12:00>\n" } }, 29386530, 'm', "SCHEDULED<\"<+1m>\"",
	  "Headlines with TAGS match: SCHEDULED<\"<+1m>\"\n"
	  "Press ‘C-u r’ to search again\n"
	  "  a:          TODO a\n",
	  "- - a 0" },
	/* ITEM keeps [#65], no priority */
	{ 1, { { "a.org", "* TODO [#65] a :x:\n" } }, 29386530, 'm', "ITEM=\"[#65] a\"",
	  "Headlines with TAGS match: ITEM=\"[#65] a\"\n"
	  "Press ‘C-u r’ to search again\n"
	  "  a:          TODO [#65] a :x:\n",
	  "- - a 0" },
	/* the habit graph's column counts a link's visible part only */
	{ 1, { { "a.org", "* TODO [[https://example.org/aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa]]\n"
	      "SCHEDULED: <2025-11-14 Fri .+1d>\n"
	      ":PROPERTIES:\n"
	      ":STYLE: habit\n"
	      ":END:\n" } }, 29386530, 'a', "",
	  "Week-agenda (W46):\n"
	  "Monday     10 November 2025 W46\n"
	  "Tuesday    11 November 2025\n"
	  "Wednesday  12 November 2025\n"
	  "Thursday   13 November 2025\n"
	  "Friday     14 November 2025\n"
	  "Saturday   15 November 2025\n"
	  "  a:          TODO [[https://example.org/aaaaaaaaaaa                     !       aaaa]]\n"
	  "Sunday     16 November 2025\n",
	  "- - - - - - - a 87 -" },
	/* twenty file tags, all of them */
	{ 1, { { "a.org", "#+FILETAGS: :t0:t1:t2:t3:t4:t5:t6:t7:t8:t9:t10:t11:t12:t13:t14:t15:t16:t17:t18:t19:\n"
	      "* TODO a\n" } }, 29386530, 't', "",
	  "Global list of TODO items of type: ALL\n"
	  "Press ‘N r’ (e.g. ‘0 r’) to search again: (0)[ALL] (1)CANCELLED (2)DONE (3)WAIT\n"
	  "                      (4)NEXT (5)TODO\n"
	  "  a:          TODO a :t0:t1:t2:t3:t4:t5:t6:t7:t8:t9:t10:t11:t12:t13:t14:t15:t16:t17:t18:t19::\n",
	  "- - - a 84" },
	/* a repeating stamp that ends the file, no newline */
	{ 1, { { "a.org", "* WAIT a\n"
	      "<2025-11-08 Sat +3d>" } }, 29386530, 'a', "",
	  "Week-agenda (W46):\n"
	  "Monday     10 November 2025 W46\n"
	  "Tuesday    11 November 2025\n"
	  "  a:          WAIT a\n"
	  "Wednesday  12 November 2025\n"
	  "Thursday   13 November 2025\n"
	  "Friday     14 November 2025\n"
	  "  a:          WAIT a\n"
	  "Saturday   15 November 2025\n"
	  "Sunday     16 November 2025\n",
	  "- - - a 9 - - - a 9 - -" },
	/* a stamp inside code, a link's description or math is no timestamp; inside bold it is, and a repeater with a link glued after it (Org asks one character back from the match's end); a property line's stamp */
	{ 1, { { "a.org", "* a\n"
	      "~<2025-11-11 Tue>~ [[x][<2025-11-12 Wed>]]\n"
	      "$<2025-11-13 Thu>$ =<2025-11-14 Fri>=\n"
	      "*<2025-11-15 Sat>*\n"
	      "<2025-11-10 Mon +3d>[[x]]\n"
	      "* b\n"
	      ":PROPERTIES:\n"
	      ":X: <2025-11-12 Wed>\n"
	      ":END:\n" } }, 29386530, 'a', "",
	  "Week-agenda (W46):\n"
	  "Monday     10 November 2025 W46\n"
	  "  a:          a\n"
	  "Tuesday    11 November 2025\n"
	  "Wednesday  12 November 2025\n"
	  "  a:          b\n"
	  "Thursday   13 November 2025\n"
	  "  a:          a\n"
	  "Friday     14 November 2025\n"
	  "Saturday   15 November 2025\n"
	  "  a:          a\n"
	  "Sunday     16 November 2025\n"
	  "  a:          a\n",
	  "- - a 104 - - a 151 - a 104 - - a 86 - a 104" },
	/* a habit's graph after a link that crosses its column: tags aligned first */
	{ 1, { { "a.org", "* TODO report [[https://example.org/a-long-bare-link-past-the-graph]]  :home:\n"
	      "SCHEDULED: <2025-11-10 Mon ++1w>\n"
	      ":PROPERTIES:\n"
	      ":STYLE: habit\n"
	      ":END:\n"
	      "* TODO z :w:\n"
	      "SCHEDULED: <2025-11-15 Sat>\n" } }, 29386530, 'a', "",
	  "Week-agenda (W46):\n"
	  "Monday     10 November 2025 W46\n"
	  "Tuesday    11 November 2025\n"
	  "Wednesday  12 November 2025\n"
	  "Thursday   13 November 2025\n"
	  "Friday     14 November 2025\n"
	  "Saturday   15 November 2025\n"
	  "  a:          Scheduled:  TODO z :w:\n"
	  "  a:          TODO report [[https://example.org/a-lo                     !        :home:\n"
	  "Sunday     16 November 2025\n",
	  "- - - - - - - a 168 a 89 -" },
	/* FILETAGS split at blanks, then colons; an empty tag kept and shown as not inherited; a headline's empty tags at the ends kept too */
	{ 1, { { "a.org", "#+FILETAGS: a b:c\n"
	      "#+FILETAGS: :d::e:\n"
	      "* TODO h :x::y:\n"
	      "** TODO k :z::\n"
	      "* TODO m\n" } }, 29386530, 't', "",
	  "Global list of TODO items of type: ALL\n"
	  "Press ‘N r’ (e.g. ‘0 r’) to search again: (0)[ALL] (1)CANCELLED (2)DONE (3)WAIT\n"
	  "                      (4)NEXT (5)TODO\n"
	  "  a:          TODO h :a:b:c:d:e::x::y:\n"
	  "  a:          TODO k :a:b:c:d:e:x:y::z::\n"
	  "  a:          TODO m :a:b:c:d:::e:\n",
	  "- - - a 37 a 53 a 68" },
	/* ARCHIVE on an earlier FILETAGS line hides the file */
	{ 2, { { "a.org", "#+FILETAGS: :ARCHIVE:\n"
	      "#+FILETAGS: :b:\n"
	      "* TODO h :x:\n" }, { "b.org", "* TODO k :x:\n" } }, 29386530, 'm', "x",
	  "Headlines with TAGS match: x\n"
	  "Press ‘C-u r’ to search again\n"
	  "  b:          TODO k :x:\n",
	  "- - b 0" },
	/* a lower-case cookie is no priority in the urgency */
	{ 1, { { "a.org", "* TODO [#a] h\n"
	      "SCHEDULED: <2025-11-15 Sat>\n"
	      "* TODO [#C] z\n"
	      "SCHEDULED: <2025-11-15 Sat>\n"
	      "* TODO [#A] q\n"
	      "SCHEDULED: <2025-11-15 Sat>\n" } }, 29386530, 'a', "",
	  "Week-agenda (W46):\n"
	  "Monday     10 November 2025 W46\n"
	  "Tuesday    11 November 2025\n"
	  "Wednesday  12 November 2025\n"
	  "Thursday   13 November 2025\n"
	  "Friday     14 November 2025\n"
	  "Saturday   15 November 2025\n"
	  "  a:          Scheduled:  TODO [#A] q\n"
	  "  a:          Scheduled:  TODO [#a] h\n"
	  "  a:          Scheduled:  TODO [#C] z\n"
	  "Sunday     16 November 2025\n",
	  "- - - - - - - a 109 a 25 a 67 -" },
	/* PRIORITY in a match folds case; a lower-case cookie stays in the heading */
	{ 1, { { "a.org", "* TODO [#a] h\n"
	      "* TODO [#A] z\n"
	      "* [#B] [#A] y\n"
	      "* TODO [#c] k\n" } }, 29386530, 'm', "PRIORITY=\"A\"",
	  "Headlines with TAGS match: PRIORITY=\"A\"\n"
	  "Press ‘C-u r’ to search again\n"
	  "  a:          TODO [#A] z\n",
	  "- - a 14" },
	/* a TODO part piece with no term is false */
	{ 1, { { "a.org", "* TODO a :x:\n"
	      "* b :x:\n" } }, 29386530, 'm', "x/TODO|.",
	  "Headlines with TAGS match: x/TODO|.\n"
	  "Press ‘C-u r’ to search again\n"
	  "  a:          TODO a :x:\n",
	  "- - a 0" },
	/* PRIORITY="a" matches a lower-case cookie, folded */
	{ 1, { { "a.org", "* TODO [#a] h\n"
	      "* TODO [#A] z\n" } }, 29386530, 'm', "PRIORITY=\"a\"",
	  "Headlines with TAGS match: PRIORITY=\"a\"\n"
	  "Press ‘C-u r’ to search again\n"
	  "  a:          TODO [#a] h\n",
	  "- - a 0" },
	/* ITEM is the heading without a lower-case cookie */
	{ 1, { { "a.org", "* TODO [#a] h\n"
	      "* TODO [#A] h\n" } }, 29386530, 'm', "ITEM=\"h\"",
	  "Headlines with TAGS match: ITEM=\"h\"\n"
	  "Press ‘C-u r’ to search again\n"
	  "  a:          TODO [#A] h\n",
	  "- - a 14" },
	/* the header's tags aligned too: one blank before them */
	{ 1, { { "a.org", "* TODO h :y:\n" } }, 29386530, 'm', "y  :y:",
	  "Headlines with TAGS match: y :y:\n"
	  "Press ‘C-u r’ to search again\n"
	  "  a:          TODO h :y:\n",
	  "- - a 0" },
	/* a habit's graph after a short link: its hidden ]] takes no column */
	{ 1, { { "a.org", "* TODO [[https://x.org]] report on the week that went by\n"
	      "SCHEDULED: <2025-11-14 Fri .+1d>\n"
	      ":PROPERTIES:\n"
	      ":STYLE: habit\n"
	      ":END:\n" } }, 29386530, 'a', "",
	  "Week-agenda (W46):\n"
	  "Monday     10 November 2025 W46\n"
	  "Tuesday    11 November 2025\n"
	  "Wednesday  12 November 2025\n"
	  "Thursday   13 November 2025\n"
	  "Friday     14 November 2025\n"
	  "Saturday   15 November 2025\n"
	  "  a:          TODO [[https://x.org]] report on the wee                     !       \n"
	  "Sunday     16 November 2025\n",
	  "- - - - - - - a 68 -" },
	/* a clock note goes before the line's last :...: word, '::' too */
	{ 1, { { "a.org", "* WAIT a at\t::\n"
	      ":LOGBOOK:\n"
	      "CLOCK: [2025-11-14 Fri 08:22]--[2025-11-14 Fri 09:52] =>  1:30\n"
	      "- a note\n"
	      ":END:\n" } }, 29386530, 'a', "",
	  "Week-agenda (W46):\n"
	  "Monday     10 November 2025 W46\n"
	  "Tuesday    11 November 2025\n"
	  "Wednesday  12 November 2025\n"
	  "Thursday   13 November 2025\n"
	  "Friday     14 November 2025\n"
	  "  a:           8:22-9:52  Clocked:   (1:30) WAIT a at - a note ::\n"
	  "Saturday   15 November 2025\n"
	  "Sunday     16 November 2025\n",
	  "- - - - - - a 25 - -" },
	/* a habit's graph column reached just before a link's hidden ]]: move-to-column skips it first */
	{ 1, { { "a.org", "* <2025-11-15 Sat 14:00> [[a][b]]\n"
	      "SCHEDULED: <2025-11-08 Sat 13:15 .+3y>\n"
	      ":PROPERTIES:\n"
	      ":STYLE: habit\n"
	      ":END:\n" } }, 29389471, 'a', "6",
	  "Week-agenda (W47):\n"
	  "Monday     17 November 2025 W47\n"
	  "               8:00 ┄┄┄┄┄ ┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄\n"
	  "               8:31 ┄┄┄┄┄ ← now ───────────────────────────────────────────────\n"
	  "              10:00 ┄┄┄┄┄ ┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄\n"
	  "              12:00 ┄┄┄┄┄ ┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄\n"
	  "              14:00 ┄┄┄┄┄ ┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄\n"
	  "              16:00 ┄┄┄┄┄ ┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄\n"
	  "              18:00 ┄┄┄┄┄ ┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄\n"
	  "              20:00 ┄┄┄┄┄ ┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄\n"
	  "  a:          13:15 ┄┄┄┄┄ <2025-11-15 Sat 14:00> [[a][b]]                     !       \n"
	  "Tuesday    18 November 2025\n"
	  "Wednesday  19 November 2025\n"
	  "Thursday   20 November 2025\n"
	  "Friday     21 November 2025\n"
	  "Saturday   22 November 2025\n"
	  "Sunday     23 November 2025\n",
	  "- - - - - - - - - - a 45 - - - - - -" },
	/* ... and just before a link's hidden [[x][ */
	{ 1, { { "a.org", "* TODO 012345678901234567890123456789 [[https://x.org][a link at fifty]]\n"
	      "SCHEDULED: <2025-11-14 Fri .+1d>\n"
	      ":PROPERTIES:\n"
	      ":STYLE: habit\n"
	      ":END:\n" } }, 29386530, 'a', "",
	  "Week-agenda (W46):\n"
	  "Monday     10 November 2025 W46\n"
	  "Tuesday    11 November 2025\n"
	  "Wednesday  12 November 2025\n"
	  "Thursday   13 November 2025\n"
	  "Friday     14 November 2025\n"
	  "Saturday   15 November 2025\n"
	  "  a:          TODO 012345678901234567890123456789 [[https://x.org][                     !       \n"
	  "Sunday     16 November 2025\n",
	  "- - - - - - - a 84 -" },
	{ 2, { { "home.org", F0 }, { "work.org", F1 } }, 29386530, 'a', "",
	  "Week-agenda (W46):\n"
	  "Monday     10 November 2025 W46\n"
	  "Tuesday    11 November 2025\n"
	  "Wednesday  12 November 2025\n"
	  "  work:        9:00 ┄┄┄┄┄ Scheduled:  NEXT Review PR :job::\n"
	  "Thursday   13 November 2025\n"
	  "  work:       10:00 ┄┄┄┄┄ (1/4):  Conference :job::\n"
	  "  home:       Pay rent\n"
	  "  home:       Pay gas\n"
	  "  work:       Call plumber :job::\n"
	  "Friday     14 November 2025\n"
	  "  work:        9:00-11:30 Clocked:   (2:30) Hours :job::\n"
	  "  work:       16:20 ┄┄┄┄┄ Closed:     DONE Old deadline :job::\n"
	  "  work:       (2/4):  Conference :job::\n"
	  "Saturday   15 November 2025\n"
	  "               7:30 ┄┄┄┄┄ ← now ───────────────────────────────────────────────\n"
	  "               8:00 ┄┄┄┄┄ ┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄\n"
	  "              10:00 ┄┄┄┄┄ ┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄\n"
	  "              12:00 ┄┄┄┄┄ ┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄\n"
	  "              14:00 ┄┄┄┄┄ ┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄\n"
	  "  work:       14:30 ┄┄┄┄┄ Scheduled:  WAIT Call Bob at :job::\n"
	  "              16:00 ┄┄┄┄┄ ┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄\n"
	  "  work:       17:00 ┄┄┄┄┄ Deadline:   TODO [#A] Ship the release :job::urgent:\n"
	  "              18:00 ┄┄┄┄┄ ┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄\n"
	  "              20:00 ┄┄┄┄┄ ┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄\n"
	  "  work:       Sched. 3x:  NEXT Review PR 9am :job::\n"
	  "  work:       (3/4):  Conference :job::\n"
	  "  work:       In   3 d.:  TODO Report :job::\n"
	  "  home:       TODO Water plants                                  * *   !       \n"
	  "Sunday     16 November 2025\n"
	  "  work:       12:00 ┄┄┄┄┄ (4/4):  Conference :job::\n",
	  "- - - - work 150 - work 402 home 377 home 404 work 551 - work 467 work 285 work 402 - - - - - - work 203 - work 95 - - work 150 work 402 work 244 home 31 - work 402" },
	{ 2, { { "home.org", F0 }, { "work.org", F1 } }, 29386530, 'd', "",
	  "Day-agenda (W46):\n"
	  "Saturday   15 November 2025\n"
	  "               7:30 ┄┄┄┄┄ ← now ───────────────────────────────────────────────\n"
	  "               8:00 ┄┄┄┄┄ ┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄\n"
	  "              10:00 ┄┄┄┄┄ ┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄\n"
	  "              12:00 ┄┄┄┄┄ ┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄\n"
	  "              14:00 ┄┄┄┄┄ ┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄\n"
	  "  work:       14:30 ┄┄┄┄┄ Scheduled:  WAIT Call Bob at :job::\n"
	  "              16:00 ┄┄┄┄┄ ┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄\n"
	  "  work:       17:00 ┄┄┄┄┄ Deadline:   TODO [#A] Ship the release :job::urgent:\n"
	  "              18:00 ┄┄┄┄┄ ┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄\n"
	  "              20:00 ┄┄┄┄┄ ┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄\n"
	  "  work:       Sched. 3x:  NEXT Review PR 9am :job::\n"
	  "  work:       (3/4):  Conference :job::\n"
	  "  work:       In   3 d.:  TODO Report :job::\n"
	  "  home:       TODO Water plants                                  * *   !       \n",
	  "- - - - - - - work 203 - work 95 - - work 150 work 402 work 244 home 31" },
	{ 2, { { "a.org", F2 }, { "b.org", F3 } }, 29386530, 't', "",
	  "Global list of TODO items of type: ALL\n"
	  "Press ‘N r’ (e.g. ‘0 r’) to search again: (0)[ALL] (1)CANCELLED (2)DONE (3)WAIT\n"
	  "                      (4)NEXT (5)TODO\n"
	  "  errands:    TODO [#5] Numbered\n"
	  "  top:        NEXT [#A] High priority :ft::x:\n"
	  "  ???:        WAIT Nested, inherits :ft:x::y:\n"
	  "  top:        TODO Body :ft::\n"
	  "  top:        TODO not a heading :ft::\n"
	  "  top:        TODO [#C] Low priority :ft::\n",
	  "- - - b 17 a 76 a 106 a 252 a 278 a 51" },
	{ 2, { { "a.org", F2 }, { "m.org", F4 } }, 29386530, 'm', "+work-urgent",
	  "Headlines with TAGS match: +work-urgent\n"
	  "Press ‘C-u r’ to search again\n"
	  "  proj:       TODO [#A] Alpha :work:\n"
	  "  other:      WAIT Gamma :work::home:\n"
	  "  proj:       DONE [#B] Delta :work:home:\n",
	  "- - m 17 m 185 m 249" },
	{ 2, { { "a.org", F2 }, { "m.org", F4 } }, 29386530, 'm', "LEVEL>1/!",
	  "Headlines with TAGS match: LEVEL>1/!\n"
	  "Press ‘C-u r’ to search again\n"
	  "  a:          WAIT Nested, inherits :ft:x::y:\n"
	  "  proj:       NEXT Beta :work::urgent:\n"
	  "  other:      WAIT Gamma :work::home:\n",
	  "- - a 106 m 136 m 185" },
	{ 2, { { "a.org", F2 }, { "m.org", F4 } }, 29386530, 'm', "PRIORITY=\"A\"|TODO=\"WAIT\"",
	  "Headlines with TAGS match: PRIORITY=\"A\"|TODO=\"WAIT\"\n"
	  "Press ‘C-u r’ to search again\n"
	  "  top:        NEXT [#A] High priority :ft::x:\n"
	  "  proj:       TODO [#A] Alpha :work:\n"
	  "  a:          WAIT Nested, inherits :ft:x::y:\n"
	  "  other:      WAIT Gamma :work::home:\n",
	  "- - a 76 m 17 a 106 m 185" },
	{ 2, { { "a.org", F2 }, { "m.org", F4 } }, 29386530, 'm', "SCHEDULED<\"<today>\"|N>=10",
	  "Headlines with TAGS match: SCHEDULED<\"<today>\"|N>=10\n"
	  "Press ‘C-u r’ to search again\n"
	  "  proj:       TODO [#A] Alpha :work:\n"
	  "  other:      WAIT Gamma :work::home:\n",
	  "- - m 17 m 185" },
	{ 2, { { "a.org", F2 }, { "m.org", F4 } }, 29386530, 'm', "DEADLINE<>\"<2025-11-20>\"",
	  "Headlines with TAGS match: DEADLINE<>\"<2025-11-20>\"\n"
	  "Press ‘C-u r’ to search again\n"
	  "  proj:       TODO [#A] Alpha :work:\n"
	  "  proj:       NEXT Beta :work::urgent:\n",
	  "- - m 17 m 136" },
	{ 2, { { "a.org", F2 }, { "m.org", F4 } }, 29386530, 'm', "a||b",
NULL,
	  "" },
	{ 2, { { "a.org", F2 }, { "m.org", F4 } }, 29386530, 'm', "work/NEXT|TODO",
	  "Headlines with TAGS match: work/NEXT|TODO\n"
	  "Press ‘C-u r’ to search again\n"
	  "  proj:       TODO [#A] Alpha :work:\n"
	  "  proj:       NEXT Beta :work::urgent:\n",
	  "- - m 17 m 136" },
	{ 2, { { "a.org", F2 }, { "m.org", F4 } }, 29386530, 'M', "home|x",
	  "Headlines with TAGS match: home|x\n"
	  "Press ‘C-u r’ to search again\n"
	  "  top:        NEXT [#A] High priority :ft::x:\n"
	  "  a:          WAIT Nested, inherits :ft:x::y:\n"
	  "  other:      WAIT Gamma :work::home:\n",
	  "- - a 76 a 106 m 185" },
};

int main(void)
{
	for (size_t c = 0; c < sizeof cases / sizeof *cases; c++) {
		OrgFile f[2];
		for (int i = 0; i < cases[c].nf; i++) f[i] = (OrgFile){ cases[c].f[i].name, cases[c].f[i].s, strlen(cases[c].f[i].s) };
		size_t len, lines;
		const OrgAt *at;
		const char *t = org_agenda(f, cases[c].nf, cases[c].key, cases[c].match, date_fdiv(cases[c].now, 1440), cases[c].now, &len, &at, &lines);
		if (!cases[c].want) { CHECK(!t); continue; }
		CHECK(t && len == strlen(cases[c].want) && !memcmp(t, cases[c].want, len));
		char b[4096] = "";
		for (size_t i = 0; i < lines; i++) {
			size_t k = strlen(b);
			if (at[i].file < 0) snprintf(b + k, sizeof b - k, "%s-", i ? " " : "");
			else snprintf(b + k, sizeof b - k, "%s%.*s %zu", i ? " " : "", (int)(strchr(f[at[i].file].name, '.') - f[at[i].file].name), f[at[i].file].name, at[i].pos);
		}
		CHECK(!strcmp(b, cases[c].at));
	}
	return 0;
}
