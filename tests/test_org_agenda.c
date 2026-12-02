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
