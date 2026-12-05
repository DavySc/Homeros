#include <stdio.h>
#include <string.h>
static const struct { size_t pos; const char *dirs, *text, *want; } todos[] = {
	{ 64, "rrr",
	  "* TODO p\n"
	  ":PROPERTIES:\n"
	  ":ORDERED: t\n"
	  ":ORDERED: nil\n"
	  ":END:\n"
	  "** TODO a\n"
	  "** TODO b\n",
	  "* TODO p\n"
	  ":PROPERTIES:\n"
	  ":ORDERED: t\n"
	  ":ORDERED: nil\n"
	  ":END:\n"
	  "** TODO a\n"
	  "** NEXT b\n"
	  "--\n"
	  "* TODO p\n"
	  ":PROPERTIES:\n"
	  ":ORDERED: t\n"
	  ":ORDERED: nil\n"
	  ":END:\n"
	  "** TODO a\n"
	  "** WAIT b\n"
	  ":LOGBOOK:\n"
	  "- State \"WAIT\"       from \"NEXT\"       [2026-11-19 Thu 17:30]\n"
	  ":END:\n"
	  "--\n"
	  "* TODO p\n"
	  ":PROPERTIES:\n"
	  ":ORDERED: t\n"
	  ":ORDERED: nil\n"
	  ":END:\n"
	  "** TODO a\n"
	  "** DONE b\n"
	  "CLOSED: [2026-11-19 Thu 17:30]\n"
	  ":LOGBOOK:\n"
	  "- State \"DONE\"       from \"WAIT\"       [2026-11-19 Thu 17:30]\n"
	  "- State \"WAIT\"       from \"NEXT\"       [2026-11-19 Thu 17:30]\n"
	  ":END:\n"
	  "--\n" },
	{ 0, "l",
	  "* a\n"
	  "SCHEDULED: <2026-11-12 Thu +1w>\n",
	  "* a\n"
	  "SCHEDULED: <2026-11-19 Thu +1w>\n"
	  ":PROPERTIES:\n"
	  ":LAST_REPEAT: [2026-11-19 Thu 17:30]\n"
	  ":END:\n"
	  ":LOGBOOK:\n"
	  "- State \"CANCELLED\"  from              [2026-11-19 Thu 17:30]\n"
	  ":END:\n"
	  "--\n" },
	{ 0, "rrrr",
	  "* TODO p\n"
	  "** NEXT c\n",
	  "* NEXT p\n"
	  "** NEXT c\n"
	  "--\n"
	  "* WAIT p\n"
	  ":LOGBOOK:\n"
	  "- State \"WAIT\"       from \"NEXT\"       [2026-11-19 Thu 17:30]\n"
	  ":END:\n"
	  "** NEXT c\n"
	  "--\n"
	  "* WAIT p\n"
	  ":LOGBOOK:\n"
	  "- State \"WAIT\"       from \"NEXT\"       [2026-11-19 Thu 17:30]\n"
	  ":END:\n"
	  "** NEXT c\n"
	  "--\n"
	  "* WAIT p\n"
	  ":LOGBOOK:\n"
	  "- State \"WAIT\"       from \"NEXT\"       [2026-11-19 Thu 17:30]\n"
	  ":END:\n"
	  "** NEXT c\n"
	  "--\n" },
	{ 0, "l",
	  "* DONE a\n"
	  "CLOSED: [2026-11-18 Wed 10:00] DEADLINE: <2026-11-20 Fri>\n",
	  "* WAIT a\n"
	  "DEADLINE: <2026-11-20 Fri>\n"
	  ":LOGBOOK:\n"
	  "- State \"WAIT\"       from \"DONE\"       [2026-11-19 Thu 17:30]\n"
	  ":END:\n"
	  "--\n" },
	{ 0, "lll",
	  "* COMMENT x\n"
	  "  :PROPERTIES:\n"
	  "  :ID: 1\n"
	  "  :END:\n",
	  "* CANCELLED COMMENT x\n"
	  "CLOSED: [2026-11-19 Thu 17:30]\n"
	  "  :PROPERTIES:\n"
	  "  :ID: 1\n"
	  "  :END:\n"
	  "  :LOGBOOK:\n"
	  "  - State \"CANCELLED\"  from              [2026-11-19 Thu 17:30]\n"
	  "  :END:\n"
	  "--\n"
	  "* DONE COMMENT x\n"
	  "CLOSED: [2026-11-19 Thu 17:30]\n"
	  "  :PROPERTIES:\n"
	  "  :ID: 1\n"
	  "  :END:\n"
	  "  :LOGBOOK:\n"
	  "  - State \"DONE\"       from \"CANCELLED\"  [2026-11-19 Thu 17:30]\n"
	  "  - State \"CANCELLED\"  from              [2026-11-19 Thu 17:30]\n"
	  "  :END:\n"
	  "--\n"
	  "* WAIT COMMENT x\n"
	  "  :PROPERTIES:\n"
	  "  :ID: 1\n"
	  "  :END:\n"
	  "  :LOGBOOK:\n"
	  "  - State \"WAIT\"       from \"DONE\"       [2026-11-19 Thu 17:30]\n"
	  "  - State \"DONE\"       from \"CANCELLED\"  [2026-11-19 Thu 17:30]\n"
	  "  - State \"CANCELLED\"  from              [2026-11-19 Thu 17:30]\n"
	  "  :END:\n"
	  "--\n" },
	{ 58, "r",
	  "* TODO p\n"
	  ":PROPERTIES:\n"
	  ":ORDEREDX: t\n"
	  ":END:\n"
	  "** TODO a\n"
	  "** WAIT b\n",
	  "* TODO p\n"
	  ":PROPERTIES:\n"
	  ":ORDEREDX: t\n"
	  ":END:\n"
	  "** TODO a\n"
	  "** DONE b\n"
	  "CLOSED: [2026-11-19 Thu 17:30]\n"
	  ":LOGBOOK:\n"
	  "- State \"DONE\"       from \"WAIT\"       [2026-11-19 Thu 17:30]\n"
	  ":END:\n"
	  "--\n" },
	{ 0, "r",
	  "* WAIT a\n"
	  "SCHEDULED: <2026-11-19 Thu 18:00-19:15 .+1h>\n",
	  "* TODO a\n"
	  "SCHEDULED: <2026-11-19 Thu 18:30-19:45 .+1h>\n"
	  ":PROPERTIES:\n"
	  ":LAST_REPEAT: [2026-11-19 Thu 17:30]\n"
	  ":END:\n"
	  ":LOGBOOK:\n"
	  "- State \"DONE\"       from \"WAIT\"       [2026-11-19 Thu 17:30]\n"
	  ":END:\n"
	  "--\n" },
	{ 0, "rr",
	  "* NEXT a\n"
	  "         :PROPERTIES:\n"
	  "         :ID: 1\n"
	  "         :END:\n",
	  "* WAIT a\n"
	  "         :PROPERTIES:\n"
	  "         :ID: 1\n"
	  "         :END:\n"
	  "         :LOGBOOK:\n"
	  "         - State \"WAIT\"       from \"NEXT\"       [2026-11-19 Thu 17:30]\n"
	  "         :END:\n"
	  "--\n"
	  "* DONE a\n"
	  "CLOSED: [2026-11-19 Thu 17:30]\n"
	  "         :PROPERTIES:\n"
	  "         :ID: 1\n"
	  "         :END:\n"
	  "         :LOGBOOK:\n"
	  "         - State \"DONE\"       from \"WAIT\"       [2026-11-19 Thu 17:30]\n"
	  "         - State \"WAIT\"       from \"NEXT\"       [2026-11-19 Thu 17:30]\n"
	  "         :END:\n"
	  "--\n" },
	{ 0, "rrrr",
	  "* TODO [#A] COMMENT x\n",
	  "* NEXT [#A] COMMENT x\n"
	  "--\n"
	  "* WAIT [#A] COMMENT x\n"
	  ":LOGBOOK:\n"
	  "- State \"WAIT\"       from \"NEXT\"       [2026-11-19 Thu 17:30]\n"
	  ":END:\n"
	  "--\n"
	  "* DONE [#A] COMMENT x\n"
	  "CLOSED: [2026-11-19 Thu 17:30]\n"
	  ":LOGBOOK:\n"
	  "- State \"DONE\"       from \"WAIT\"       [2026-11-19 Thu 17:30]\n"
	  "- State \"WAIT\"       from \"NEXT\"       [2026-11-19 Thu 17:30]\n"
	  ":END:\n"
	  "--\n"
	  "* CANCELLED [#A] COMMENT x\n"
	  "CLOSED: [2026-11-19 Thu 17:30]\n"
	  ":LOGBOOK:\n"
	  "- State \"CANCELLED\"  from \"DONE\"       [2026-11-19 Thu 17:30]\n"
	  "- State \"DONE\"       from \"WAIT\"       [2026-11-19 Thu 17:30]\n"
	  "- State \"WAIT\"       from \"NEXT\"       [2026-11-19 Thu 17:30]\n"
	  ":END:\n"
	  "--\n" },
	{ 0, "r",
	  "* WAIT a\n"
	  "| <2026-11-12 Thu +1d> |\n",
	  "* TODO a\n"
	  ":PROPERTIES:\n"
	  ":LAST_REPEAT: [2026-11-19 Thu 17:30]\n"
	  ":END:\n"
	  ":LOGBOOK:\n"
	  "- State \"DONE\"       from \"WAIT\"       [2026-11-19 Thu 17:30]\n"
	  ":END:\n"
	  "| <2026-11-13 Fri +1d> |\n"
	  "--\n" },
	{ 0, "r",
	  "* WAIT a\n"
	  "scheduled: <2026-11-12 Thu +1d>\n",
	  "* TODO a\n"
	  ":PROPERTIES:\n"
	  ":LAST_REPEAT: [2026-11-19 Thu 17:30]\n"
	  ":END:\n"
	  ":LOGBOOK:\n"
	  "- State \"DONE\"       from \"WAIT\"       [2026-11-19 Thu 17:30]\n"
	  ":END:\n"
	  "scheduled: <2026-11-13 Fri +1d>\n"
	  "--\n" },
	{ 0, "rrr",
	  "* TODO a\n"
	  " \tSCHEDULED: <2026-11-12 Thu +1w>\n",
	  "* NEXT a\n"
	  " \tSCHEDULED: <2026-11-12 Thu +1w>\n"
	  "--\n"
	  "* WAIT a\n"
	  " \tSCHEDULED: <2026-11-12 Thu +1w>\n"
	  "        :LOGBOOK:\n"
	  "        - State \"WAIT\"       from \"NEXT\"       [2026-11-19 Thu 17:30]\n"
	  "        :END:\n"
	  "--\n"
	  "* TODO a\n"
	  " \tSCHEDULED: <2026-11-19 Thu +1w>\n"
	  "        :PROPERTIES:\n"
	  "        :LAST_REPEAT: [2026-11-19 Thu 17:30]\n"
	  "        :END:\n"
	  "        :LOGBOOK:\n"
	  "        - State \"DONE\"       from \"WAIT\"       [2026-11-19 Thu 17:30]\n"
	  "        - State \"WAIT\"       from \"NEXT\"       [2026-11-19 Thu 17:30]\n"
	  "        :END:\n"
	  "--\n" },
	{ 0, "r",
	  "* NEXT a\n"
	  " \t:PROPERTIES:\n"
	  " \t:ID: 1\n"
	  " \t:END:\n",
	  "* WAIT a\n"
	  " \t:PROPERTIES:\n"
	  " \t:ID: 1\n"
	  " \t:END:\n"
	  "        :LOGBOOK:\n"
	  "        - State \"WAIT\"       from \"NEXT\"       [2026-11-19 Thu 17:30]\n"
	  "        :END:\n"
	  "--\n" },
	{ 0, "rrr",
	  "* TODO a\n"
	  "SCHEDULED: <2026-02-30 Mon +1m>\n",
	  "* NEXT a\n"
	  "SCHEDULED: <2026-02-30 Mon +1m>\n"
	  "--\n"
	  "* WAIT a\n"
	  "SCHEDULED: <2026-02-30 Mon +1m>\n"
	  ":LOGBOOK:\n"
	  "- State \"WAIT\"       from \"NEXT\"       [2026-11-19 Thu 17:30]\n"
	  ":END:\n"
	  "--\n"
	  "* TODO a\n"
	  "SCHEDULED: <2026-03-30 Mon +1m>\n"
	  ":PROPERTIES:\n"
	  ":LAST_REPEAT: [2026-11-19 Thu 17:30]\n"
	  ":END:\n"
	  ":LOGBOOK:\n"
	  "- State \"DONE\"       from \"WAIT\"       [2026-11-19 Thu 17:30]\n"
	  "- State \"WAIT\"       from \"NEXT\"       [2026-11-19 Thu 17:30]\n"
	  ":END:\n"
	  "--\n" },
	{ 0, "r",   /* overdue past Org's tenth shift: "Continue?" answered yes */
	  "* WAIT water the plants\n"
	  "SCHEDULED: <2026-11-01 Sun ++1d>\n",
	  "* TODO water the plants\n"
	  "SCHEDULED: <2026-11-20 Fri ++1d>\n"
	  ":PROPERTIES:\n"
	  ":LAST_REPEAT: [2026-11-19 Thu 17:30]\n"
	  ":END:\n"
	  ":LOGBOOK:\n"
	  "- State \"DONE\"       from \"WAIT\"       [2026-11-19 Thu 17:30]\n"
	  ":END:\n"
	  "--\n" },
	{ 0, "r",   /* a stray :LOGBOOK: line opens the new drawer: its parent drawer's column */
	  "* NEXT a\n"
	  "  :LOGBOOK:\n",
	  "* WAIT a\n"
	  "  :LOGBOOK:\n"
	  "  :LOGBOOK:\n"
	  "  - State \"WAIT\"       from \"NEXT\"       [2026-11-19 Thu 17:30]\n"
	  "  :END:\n"
	  "--\n" },
	{ 0, "r",   /* a new LOGBOOK inside a drawer is a paragraph's line: the line above's column */
	  "* NEXT a\n"
	  ":NOTES:\n"
	  "  :LOGBOOK:\n"
	  ":END:\n",
	  "* WAIT a\n"
	  ":NOTES:\n"
	  "  :LOGBOOK:\n"
	  "  :LOGBOOK:\n"
	  "  - State \"WAIT\"       from \"NEXT\"       [2026-11-19 Thu 17:30]\n"
	  ":END:\n"
	  ":END:\n"
	  "--\n" },
	{ 0, "r",   /* and its :END: closes the outer drawer: that drawer's column */
	  "* NEXT a\n"
	  "    :NOTES:\n"
	  ":LOGBOOK:\n"
	  "    :END:\n",
	  "* WAIT a\n"
	  "    :NOTES:\n"
	  ":LOGBOOK:\n"
	  ":LOGBOOK:\n"
	  "- State \"WAIT\"       from \"NEXT\"       [2026-11-19 Thu 17:30]\n"
	  "    :END:\n"
	  "    :END:\n"
	  "--\n" },
	{ 0, "r",   /* LAST_REPEAT, not a property it starts */
	  "* WAIT a\n"
	  "SCHEDULED: <2026-11-12 Thu +1d>\n"
	  ":PROPERTIES:\n"
	  ":LAST_REPEAT:x: 1\n"
	  ":END:\n",
	  "* TODO a\n"
	  "SCHEDULED: <2026-11-13 Fri +1d>\n"
	  ":PROPERTIES:\n"
	  ":LAST_REPEAT:x: 1\n"
	  ":LAST_REPEAT: [2026-11-19 Thu 17:30]\n"
	  ":END:\n"
	  ":LOGBOOK:\n"
	  "- State \"DONE\"       from \"WAIT\"       [2026-11-19 Thu 17:30]\n"
	  ":END:\n"
	  "--\n" },
	{ 0, "l",   /* xCLOSED: is no CLOSED: */
	  "* DONE a\n"
	  "SCHEDULED: <2026-11-12 Thu> xCLOSED: [2026-11-10 Tue 09:00]\n",
	  "* WAIT a\n"
	  "SCHEDULED: <2026-11-12 Thu> xCLOSED: [2026-11-10 Tue 09:00]\n"
	  ":LOGBOOK:\n"
	  "- State \"WAIT\"       from \"DONE\"       [2026-11-19 Thu 17:30]\n"
	  ":END:\n"
	  "--\n" },
	{ 0, "r",   /* the line above's column, not its paragraph's */
	  "* NEXT a\n"
	  "  :NOTES:\n"
	  "    x\n"
	  "  :LOGBOOK:\n"
	  "  :END:\n",
	  "* WAIT a\n"
	  "  :NOTES:\n"
	  "    x\n"
	  "  :LOGBOOK:\n"
	  "  :LOGBOOK:\n"
	  "  - State \"WAIT\"       from \"NEXT\"       [2026-11-19 Thu 17:30]\n"
	  "  :END:\n"
	  "  :END:\n"
	  "--\n" },
	{ 0, "r",   /* Org cannot read the stamp back ("Not at a timestamp"): it stops there */
	  "* WAIT a\n"
	  "SCHEDULED: <2026-11-12 Thu 10:00 +1d abcdefghijkl>\n",
	  "* TODO a\n"
	  "SCHEDULED: <2026-11-12 Thu 10:00 +1d abcdefghijkl>\n"
	  ":PROPERTIES:\n"
	  ":LAST_REPEAT: [2026-11-19 Thu 17:30]\n"
	  ":END:\n"
	  "--\n" },
	/* a property drawer's new :END: at the drawer's column (PR 98 review, note 1) */
	{ 0, "r",
	  "** NEXT \n"
	  "    :PROPERTIES:\n"
	  "   :LOGBOOK:",
	  "** WAIT \n"
	  "    :PROPERTIES:\n"
	  "   :LOGBOOK:\n"
	  "   :LOGBOOK:\n"
	  "   - State \"WAIT\"       from \"NEXT\"       [2026-11-19 Thu 17:30]\n"
	  "    :END:--\n" },
	/* the sibling before is one with the same parent (note 3) */
	{ 0, "rr",
	  "* TODO a\n"
	  ":NOTES:\n"
	  "  - item\n"
	  "    :logbook:",
	  "* NEXT a\n"
	  ":NOTES:\n"
	  "  - item\n"
	  "    :logbook:--\n"
	  "* WAIT a\n"
	  ":NOTES:\n"
	  "  - item\n"
	  "    :logbook:\n"
	  "  :LOGBOOK:\n"
	  "  - State \"WAIT\"       from \"NEXT\"       [2026-11-19 Thu 17:30]\n"
	  ":END:--\n" },
	/* an unclosed repeating stamp on a planning line is no stamp: no repeat (note 2) */
	{ 0, "rrr",
	  "* TODO a\n"
	  "SCHEDULED: <2026-11-12 Thu +1d\n",
	  "* NEXT a\n"
	  "SCHEDULED: <2026-11-12 Thu +1d\n"
	  "--\n"
	  "* WAIT a\n"
	  "SCHEDULED: <2026-11-12 Thu +1d\n"
	  ":LOGBOOK:\n"
	  "- State \"WAIT\"       from \"NEXT\"       [2026-11-19 Thu 17:30]\n"
	  ":END:\n"
	  "--\n"
	  "* DONE a\n"
	  "CLOSED: [2026-11-19 Thu 17:30] SCHEDULED: <2026-11-12 Thu +1d\n"
	  ":LOGBOOK:\n"
	  "- State \"DONE\"       from \"WAIT\"       [2026-11-19 Thu 17:30]\n"
	  "- State \"WAIT\"       from \"NEXT\"       [2026-11-19 Thu 17:30]\n"
	  ":END:\n"
	  "--\n" },
	/* the structure commands (org_struct): promote and demote only the
	   heading and error at level 1, move a subtree past blank lines, cycle
	   the priority through none, the heading motions, insert a heading
	   after the subtree, before the first heading, a TODO heading updating
	   a recursive COOKIE_DATA parent ("todo" counts under case-fold, not in
	   org-todo), a cookie in verbatim stays, a checkbox COOKIE_DATA stops
	   it, toggle a line into a heading and back; the cursor after bare stars, a
	   limit where COOKIE_DATA is set, the sibling's keyword, the blanks at
	   the end after planning, a child that cannot move, a keyword at the line's
	   end gets a space, a last line without its newline moves, a heading
	   before the first after a blank line, same-level motion stops at the
	   parent's level */
	{ 4, "><<<",
	  "* TODO [#A] head :tag:\n"
	  "** child\n",
	  "** TODO [#A] head :tag:\n"
	  "** child\n"
	  "-- 5\n"
	  "* TODO [#A] head :tag:\n"
	  "** child\n"
	  "-- 4\n"
	  "* TODO [#A] head :tag:\n"
	  "** child\n"
	  "-- error\n"
	  "* TODO [#A] head :tag:\n"
	  "** child\n"
	  "-- error\n" },
	{ 13, "KJJJ",
	  "* a\n"
	  "body\n"
	  "\n"
	  "* b\n"
	  "** b1\n"
	  "\n"
	  "* c\n",
	  "* b\n"
	  "** b1\n"
	  "\n"
	  "* a\n"
	  "body\n"
	  "\n"
	  "* c\n"
	  "-- 3\n"
	  "* a\n"
	  "body\n"
	  "\n"
	  "* b\n"
	  "** b1\n"
	  "\n"
	  "* c\n"
	  "-- 13\n"
	  "* a\n"
	  "body\n"
	  "\n"
	  "* c\n"
	  "* b\n"
	  "** b1\n"
	  "\n"
	  "-- 17\n"
	  "* a\n"
	  "body\n"
	  "\n"
	  "* c\n"
	  "* b\n"
	  "** b1\n"
	  "\n"
	  "-- error\n" },
	{ 3, "PPPPpp",
	  "* TODO x\n",
	  "* TODO [#B] x\n"
	  "-- 3\n"
	  "* TODO [#A] x\n"
	  "-- 3\n"
	  "* TODO x\n"
	  "-- 3\n"
	  "* TODO [#B] x\n"
	  "-- 3\n"
	  "* TODO [#C] x\n"
	  "-- 3\n"
	  "* TODO x\n"
	  "-- 3\n" },
	{ 13, "u]}{[{u",
	  "* a\n"
	  "** a1\n"
	  "*** a2\n"
	  "** a3\n"
	  "* b\n",
	  "* a\n"
	  "** a1\n"
	  "*** a2\n"
	  "** a3\n"
	  "* b\n"
	  "-- 4\n"
	  "* a\n"
	  "** a1\n"
	  "*** a2\n"
	  "** a3\n"
	  "* b\n"
	  "-- 17\n"
	  "* a\n"
	  "** a1\n"
	  "*** a2\n"
	  "** a3\n"
	  "* b\n"
	  "-- 23\n"
	  "* a\n"
	  "** a1\n"
	  "*** a2\n"
	  "** a3\n"
	  "* b\n"
	  "-- 17\n"
	  "* a\n"
	  "** a1\n"
	  "*** a2\n"
	  "** a3\n"
	  "* b\n"
	  "-- 4\n"
	  "* a\n"
	  "** a1\n"
	  "*** a2\n"
	  "** a3\n"
	  "* b\n"
	  "-- 0\n"
	  "* a\n"
	  "** a1\n"
	  "*** a2\n"
	  "** a3\n"
	  "* b\n"
	  "-- error\n" },
	{ 2, "ht",
	  "* a\n"
	  "\n"
	  "* b\n"
	  "body\n",
	  "* a\n"
	  "\n"
	  "* \n"
	  "\n"
	  "* b\n"
	  "body\n"
	  "-- 7\n"
	  "* a\n"
	  "\n"
	  "* \n"
	  "\n"
	  "* TODO \n"
	  "\n"
	  "* b\n"
	  "body\n"
	  "-- 16\n" },
	{ 1, "h",
	  "text\n"
	  "\n"
	  "* b\n",
	  "text\n"
	  "\n"
	  "* \n"
	  "\n"
	  "\n"
	  "* b\n"
	  "-- 8\n" },
	{ 82, "trl",
	  "* p [/] [%]\n"
	  ":PROPERTIES:\n"
	  ":COOKIE_DATA: todo recursive\n"
	  ":END:\n"
	  "** todo a\n"
	  "*** DONE b\n"
	  "** x\n",
	  "* p [1/3] [33%]\n"
	  ":PROPERTIES:\n"
	  ":COOKIE_DATA: todo recursive\n"
	  ":END:\n"
	  "** todo a\n"
	  "*** DONE b\n"
	  "** x\n"
	  "** TODO \n"
	  "-- 98\n"
	  "* p [1/2] [50%]\n"
	  ":PROPERTIES:\n"
	  ":COOKIE_DATA: todo recursive\n"
	  ":END:\n"
	  "** todo a\n"
	  "*** DONE b\n"
	  "** x\n"
	  "** NEXT \n"
	  "--\n"
	  "* p [1/2] [50%]\n"
	  ":PROPERTIES:\n"
	  ":COOKIE_DATA: todo recursive\n"
	  ":END:\n"
	  "** todo a\n"
	  "*** DONE b\n"
	  "** x\n"
	  "** TODO \n"
	  "--\n" },
	{ 17, "t",
	  "* p [/] ~[/]~\n"
	  "** x\n",
	  "* p [0/1] ~[/]~\n"
	  "** x\n"
	  "** TODO \n"
	  "-- 29\n" },
	{ 50, "r",
	  "* p [/]\n"
	  ":PROPERTIES:\n"
	  ":COOKIE_DATA: checkbox\n"
	  ":END:\n"
	  "** TODO a\n",
	  "* p [/]\n"
	  ":PROPERTIES:\n"
	  ":COOKIE_DATA: checkbox\n"
	  ":END:\n"
	  "** NEXT a\n"
	  "--\n" },
	{ 0, "**",
	  "text line\n"
	  "* h\n",
	  "* text line\n"
	  "* h\n"
	  "-- 0\n"
	  "text line\n"
	  "* h\n"
	  "-- 0\n" },
	{ 7, "<>",
	  "* a\n"
	  "** \n",
	  "* a\n"
	  "* \n"
	  "-- 6\n"
	  "* a\n"
	  "** \n"
	  "-- 7\n" },
	{ 70, "t",
	  "* top [/]\n"
	  "** p [/]\n"
	  ":PROPERTIES:\n"
	  ":COOKIE_DATA: todo recursive\n"
	  ":END:\n"
	  "*** x\n",
	  "* top [/]\n"
	  "** p [0/1]\n"
	  ":PROPERTIES:\n"
	  ":COOKIE_DATA: todo recursive\n"
	  ":END:\n"
	  "*** x\n"
	  "*** TODO \n"
	  "-- 84\n" },
	{ 0, "t",
	  "* NEXT a\n",
	  "* NEXT a\n"
	  "* NEXT \n"
	  "-- 16\n" },
	{ 34, "P",
	  "* h\n"
	  "SCHEDULED: <2026-11-20 Fri>\n"
	  "\n"
	  "  ",
	  "* h\n"
	  "SCHEDULED: <2026-11-20 Fri>\n"
	  "\n"
	  "  -- error\n" },
	{ 6, "KJ",
	  "* a\n"
	  "** b\n"
	  "* c\n",
	  "* a\n"
	  "** b\n"
	  "* c\n"
	  "-- error\n"
	  "* a\n"
	  "** b\n"
	  "* c\n"
	  "-- error\n" },
	{ 11, "<>",
	  "* a\n"
	  "** TODO\n",
	  "* a\n"
	  "* TODO \n"
	  "-- 10\n"
	  "* a\n"
	  "** TODO \n"
	  "-- 11\n" },
	{ 0, "J",
	  "* a\n"
	  "* b",
	  "* b\n"
	  "* a\n"
	  "-- 4\n" },
	{ 2, "h",
	  "\n"
	  "text\n"
	  "* b\n",
	  "\n"
	  "text\n"
	  "* \n"
	  "\n"
	  "* b\n"
	  "-- 8\n" },
	{ 6, "][",
	  "* a\n"
	  "** a1\n"
	  "* b\n"
	  "** b1\n",
	  "* a\n"
	  "** a1\n"
	  "* b\n"
	  "** b1\n"
	  "-- 4\n"
	  "* a\n"
	  "** a1\n"
	  "* b\n"
	  "** b1\n"
	  "-- 4\n" },
	/* lists (org-insert-item, org-list-write-struct): split an item at the
	   cursor, a new item before at the bullet, renumber after it, a counter,
	   a TODO item's box and its cookies, a descriptive list's " :: ", blank
	   lines as between the items, a longer bullet shifts the body, blank
	   lines after the list go, M stops in a table and * on an item, from a
	   body line, a tab's indentation becomes spaces, a list ended by two
	   blank lines, an item in a src block is no item, a box with the
	   bullet's blanks made one, a sublist, the first item's bullet for all,
	   T before the first item, an item in a drawer */
	{ 4, "M",
	  "* h\n"
	  "- a b\n"
	  "- c\n",
	  "* h\n"
	  "- \n"
	  "- a b\n"
	  "- c\n"
	  "-- 6\n" },
	{ 0, "M",
	  "- a\n"
	  "- b\n",
	  "- \n"
	  "- a\n"
	  "- b\n"
	  "-- 2\n" },
	{ 4, "M",
	  "1. a\n"
	  "2. b\n",
	  "1. a\n"
	  "2. \n"
	  "3. b\n"
	  "-- 8\n" },
	{ 4, "M",
	  "1. a\n"
	  "2. [@5] b\n"
	  "3. c\n",
	  "1. a\n"
	  "2. \n"
	  "5. [@5] b\n"
	  "6. c\n"
	  "-- 8\n" },
	{ 7, "T",
	  "* h [/]\n"
	  "- [X] a\n"
	  "- [ ] b [/]\n"
	  "  - [X] c\n",
	  "* h [/]\n"
	  "- [X] a\n"
	  "- [ ] b [/]\n"
	  "  - [X] c\n"
	  "* TODO \n"
	  "-- 45\n" },
	{ 8, "M",
	  "- t :: d\n"
	  "- u :: e\n",
	  "- t :: d\n"
	  "-  :: \n"
	  "- u :: e\n"
	  "-- 11\n" },
	{ 3, "M",
	  "- a\n"
	  "\n"
	  "- b\n",
	  "- a\n"
	  "\n"
	  "- \n"
	  "\n"
	  "- b\n"
	  "-- 7\n" },
	{ 4, "M",
	  "8. a\n"
	  "9. b\n"
	  "   body\n"
	  "   - sub\n",
	  "1. a\n"
	  "2. \n"
	  "3. b\n"
	  "   body\n"
	  "   - sub\n"
	  "-- 8\n" },
	{ 5, "M",
	  "- a\n"
	  "\n"
	  "\n",
	  "- a\n"
	  "\n"
	  "- \n"
	  "-- 7\n" },
	{ 3, "M",
	  "| x | y |\n",
	  "| x | y |\n"
	  "-- error\n" },
	{ 6, "*",
	  "* h\n"
	  "- a\n",
	  "* h\n"
	  "- a\n"
	  "-- error\n" },
	{ 11, "M",
	  "- a\n"
	  "  text more\n",
	  "- a\n"
	  "  text\n"
	  "- more\n"
	  "-- 13\n" },
	{ 4, "M",
	  "\t- a\n",
	  "\t- a\n"
	  "        - \n"
	  "-- 15\n" },
	{ 5, "M",
	  "- a\n"
	  "\n"
	  "\n"
	  "b\n",
	  "- a\n"
	  "\n"
	  "- \n"
	  "b\n"
	  "-- 7\n" },
	{ 21, "M",
	  "* h\n"
	  "#+begin_src c\n"
	  "- a\n"
	  "#+end_src\n",
	  "* h\n"
	  "#+begin_src c\n"
	  "- a\n"
	  "#+end_src\n"
	  "* \n"
	  "-- 34\n" },
	{ 2, "x",
	  "-   [ ] a\n",
	  "- [X] a\n"
	  "-- 2\n" },
	{ 9, "M",
	  "- a\n"
	  "  - b\n"
	  "  - c\n"
	  "- d\n",
	  "- a\n"
	  "  - b\n"
	  "  - \n"
	  "  - c\n"
	  "- d\n"
	  "-- 14\n" },
	{ 3, "M",
	  "+ a\n"
	  "- b\n",
	  "+ a\n"
	  "+ \n"
	  "+ b\n"
	  "-- 6\n" },
	{ 0, "T",
	  "1) a\n"
	  "2) b\n",
	  "1) [ ] \n"
	  "2) a\n"
	  "3) b\n"
	  "-- 7\n" },
	{ 25, "M",
	  "- [ ] a\n"
	  ":LOGBOOK:\n"
	  "- [ ] x\n"
	  ":END:\n",
	  "- [ ] a\n"
	  ":LOGBOOK:\n"
	  "- [ ] x\n"
	  "- \n"
	  ":END:\n"
	  "-- 28\n" },
	/* a cursor right after the bullet adds the item before, * on an item
	   in a src block makes a heading, the cursor on a line made a heading
	   goes to its start, a cookie that stays is written again (the cursor
	   in it moves), a bullet one shorter moves a tab-indented body (the tab
	   becomes spaces), a sublist's items end where the next starts, a
	   parent's box from its children, ORDERED blocks a box, a block in the
	   body keeps its indentation */
	{ 2, "M",
	  "- a\n",
	  "- \n"
	  "- a\n"
	  "-- 2\n" },
	{ 18, "*",
	  "* h\n"
	  "#+begin_src c\n"
	  "- a\n"
	  "#+end_src\n",
	  "* h\n"
	  "#+begin_src c\n"
	  "** - a\n"
	  "#+end_src\n"
	  "-- 18\n" },
	{ 6, "*",
	  "* h\n"
	  "  text\n",
	  "* h\n"
	  "** text\n"
	  "-- 4\n" },
	{ 20, "x",
	  "* h [0/0]\n"
	  "- [ ] a [0/0]\n",
	  "* h [1/1]\n"
	  "- [X] a [0/0]\n"
	  "-- 23\n" },
	{ 0, "M",
	  "10. a\n"
	  "\t\tx\n",
	  "1. \n"
	  "2. a\n"
	  "\t       x\n"
	  "-- 3\n" },
	{ 29, "M",
	  "2) a\n"
	  "  - [x] b [/]\n"
	  "  -  d :: e\n"
	  "1. one\n",
	  "1) a\n"
	  "   - [x] b [/]\n"
	  "   - d ::\n"
	  "   - e\n"
	  "2) one\n"
	  "-- 35\n" },
	{ 26, "x",
	  "* h\n"
	  "- [ ] a\n"
	  "  - [X] b\n"
	  "  - [ ] c\n",
	  "* h\n"
	  "- [X] a\n"
	  "  - [X] b\n"
	  "  - [X] c\n"
	  "-- 26\n" },
	{ 45, "x",
	  "* h\n"
	  ":PROPERTIES:\n"
	  ":ORDERED: t\n"
	  ":END:\n"
	  "- [ ] a\n"
	  "- [ ] b\n",
	  "* h\n"
	  ":PROPERTIES:\n"
	  ":ORDERED: t\n"
	  ":END:\n"
	  "- [ ] a\n"
	  "- [ ] b\n"
	  "-- error\n" },
	{ 0, "M",
	  "- a\n"
	  "  b\n"
	  "#+begin_quote\n"
	  "q\n"
	  "#+end_quote\n"
	  "- c\n",
	  "- \n"
	  "- a\n"
	  "  b\n"
	  "#+begin_quote\n"
	  "q\n"
	  "#+end_quote\n"
	  "- c\n"
	  "-- 2\n" },
	/* an end in a sublist is as indented as its parent's text, the text
	   after a sublist moves with it, a body stays right of its bullet,
	   a parent's box from mixed children, a checked box unchecks */
	{ 24, "M",
	  "1. a\n"
	  "   - b\n"
	  "   text\n"
	  "2. c\n",
	  "1. a\n"
	  "   - b\n"
	  "   text\n"
	  "2. c\n"
	  "3. \n"
	  "-- 28\n" },
	{ 0, "M",
	  "10. a\n"
	  "    - s\n"
	  "    tail\n",
	  "1. \n"
	  "2. a\n"
	  "   - s\n"
	  "   tail\n"
	  "-- 3\n" },
	{ 0, "M",
	  "10. a\n"
	  " x\n",
	  "1. \n"
	  "2. a\n"
	  " x\n"
	  "-- 3\n" },
	{ 26, "x",
	  "* h\n"
	  "- [X] a\n"
	  "  - [X] b\n"
	  "  - [X] c\n",
	  "* h\n"
	  "- [-] a\n"
	  "  - [X] b\n"
	  "  - [ ] c\n"
	  "-- 26\n" },
	/* a box's parents follow it deepest first (fix-box) */
	{ 24, "x",
	  "- [ ] h\n"
	  "  - [ ] d\n"
	  "    - [ ] b\n",
	  "- [X] h\n"
	  "  - [X] d\n"
	  "    - [X] b\n"
	  "-- 24\n" },
	/* an item between two indentations goes under the first less indented */
	{ 17, "M",
	  "- a\n"
	  "    - b\n"
	  "  - c\n",
	  "- a\n"
	  "  - b\n"
	  "- c\n"
	  "  - \n"
	  "-- 18\n" },
	/* a box with no blank after it is not one: the ref is X (org-at-item-checkbox-p) */
	{ 0, "x",
	  "- [X]\n",
	  "- [X]\n"
	  "-- 0\n" },
	/* COOKIE_DATA todo: the box count leaves the cookie alone */
	{ 46, "x",
	  "* h [/]\n"
	  ":PROPERTIES:\n"
	  ":COOKIE_DATA: todo\n"
	  ":END:\n"
	  "- [X] a\n",
	  "* h [/]\n"
	  ":PROPERTIES:\n"
	  ":COOKIE_DATA: todo\n"
	  ":END:\n"
	  "- [ ] a\n"
	  "-- 46\n" },
	/* in-item: one blank pair inside the item's text does not end it */
	{ 13, "T",
	  "- a\n"
	  "  b\n"
	  "\n"
	  "\n"
	  "  c\n",
	  "- a\n"
	  "  b\n"
	  "\n"
	  "\n"
	  "  c\n"
	  "* TODO \n"
	  "-- 21\n" },
	/* outline-up-heading before the first heading: an error */
	{ 0, "u",
	  "a\n"
	  "* b\n",
	  "a\n"
	  "* b\n"
	  "-- error\n" },
	/* COOKIE_DATA recursivex is not recursive: a whole word */
	{ 52, "t",
	  "* a [/]\n"
	  ":PROPERTIES:\n"
	  ":COOKIE_DATA: recursivex\n"
	  ":END:\n"
	  "** TODO b\n"
	  "*** DONE c\n",
	  "* a [0/2]\n"
	  ":PROPERTIES:\n"
	  ":COOKIE_DATA: recursivex\n"
	  ":END:\n"
	  "** TODO b\n"
	  "*** DONE c\n"
	  "** TODO \n"
	  "-- 83\n" },
	/* a drawer inside an item is skipped going down: its 1. is no item */
	{ 0, "T",
	  "1. a\n"
	  "   :D:\n"
	  "1. x\n"
	  "   :END:\n"
	  "2. b\n",
	  "1. [ ] \n"
	  "2. a\n"
	  "   :D:\n"
	  "1. x\n"
	  "   :END:\n"
	  "3. b\n"
	  "-- 7\n" },
	/* recursive cookie on an item: its whole subtree */
	{ 0, "x",
	  "* h\n"
	  ":PROPERTIES:\n"
	  ":COOKIE_DATA: recursive\n"
	  ":END:\n"
	  "- [ ] a [/]\n"
	  "  - [ ] b\n"
	  "    - [X] c\n"
	  "    - [X] d\n",
	  "* h\n"
	  ":PROPERTIES:\n"
	  ":COOKIE_DATA: recursive\n"
	  ":END:\n"
	  "- [X] a [3/3]\n"
	  "  - [X] b\n"
	  "    - [X] c\n"
	  "    - [X] d\n"
	  "-- 0\n" },
	/* ORDERED: only a box below an unchecked one is blocked */
	{ 35, "x",
	  "* h\n"
	  ":PROPERTIES:\n"
	  ":ORDERED: t\n"
	  ":END:\n"
	  "- [ ] a\n"
	  "- [ ] b\n"
	  "- [X] c\n",
	  "* h\n"
	  ":PROPERTIES:\n"
	  ":ORDERED: t\n"
	  ":END:\n"
	  "- [X] a\n"
	  "- [ ] b\n"
	  "- [ ] c\n"
	  "-- 35\n" },
	/* clock lines are meta-data: the first list after them */
	{ 0, "x",
	  "* h\n"
	  "  clock: [2026-11-19 Thu 10:00]--[2026-11-19 Thu 11:00] =>  1:00\n"
	  "\n"
	  ":D:\n"
	  "- [ ] in\n"
	  ":END:\n"
	  "- [ ] a\n",
	  "* h\n"
	  "  clock: [2026-11-19 Thu 10:00]--[2026-11-19 Thu 11:00] =>  1:00\n"
	  "\n"
	  ":D:\n"
	  "- [ ] in\n"
	  ":END:\n"
	  "- [X] a\n"
	  "-- 0\n" },
	/* [#66] is no priority (0 to 64): a new [#B]; [#64] - 1 leaves the range */
	{ 0, "P",
	  "* [#66] d\n"
	  "* TODO x [#64] [#A]\n",
	  "* [#B] [#66] d\n"
	  "* TODO x [#64] [#A]\n"
	  "-- 0\n" },
	/* the same, down */
	{ 10, "p",
	  "* [#66] d\n"
	  "* TODO x [#64] [#A]\n",
	  "* [#66] d\n"
	  "* TODO x [#A] [#A]\n"
	  "-- 10\n" },
	/* a counter's next carries, and grows a digit */
	{ 10, "M",
	  "1. [@99] a\n",
	  "99. [@99] a\n"
	  "100. \n"
	  "-- 17\n" },
	/* a counter's next is a bignum, not a wrapped 64-bit number */
	{ 28, "M",
	  "1. [@18446744073709551615] a\n",
	  "18446744073709551615. [@18446744073709551615] a\n"
	  "18446744073709551616. \n"
	  "-- 70\n" },
	/* an error leaves the cursor (org.h), and the next step starts there */
	{ 33, "hx",
	  "* a\n"
	  "SCHEDULED: <2026-11-20 Fri>\n"
	  "\n"
	  " ",
	  "* a\n"
	  "SCHEDULED: <2026-11-20 Fri>\n"
	  "\n"
	  " -- error\n"
	  "* a\n"
	  "SCHEDULED: <2026-11-20 Fri>\n"
	  "\n"
	  " -- error\n" },
	/* spaces then a tab: tab stops (current-indentation), no text moved (PR 200 review) */
	{ 0, "M",
	  "-  a\n"
	  "      \tb\n"
	  "- c\n",
	  "- \n"
	  "- a\n"
	  "       b\n"
	  "- c\n"
	  "-- 2\n" },
	/* a new item at the item's tab-stop column */
	{ 0, "M",
	  " \t-  a\n"
	  " \t   b\n"
	  " \t- c\n",
	  "        - \n"
	  " \t- a\n"
	  " \t  b\n"
	  " \t- c\n"
	  "-- 10\n" },
	/* a child under its parent's text, in tab-stop columns */
	{ 0, "T",
	  "\t- tab item\n"
	  "\t  body\n"
	  "  \t- mixed\n"
	  " \t - m2\n",
	  "        - [ ] \n"
	  "\t- tab item\n"
	  "\t  body\n"
	  "  \t- mixed\n"
	  "          - m2\n"
	  "-- 14\n" },
	/* after an empty item: its blank goes with the cut, the cursor after the new bullet */
	{ 3, "M",
	  "- \n",
	  "-\n"
	  "- \n"
	  "-- 4\n" },
	/* a new item at the end of one with children: Org's struct is stale, its text right */
	{ 7, "T",
	  "- a\n"
	  "- b\n"
	  "  - c\n"
	  "  - d\n"
	  "- e\n",
	  "- a\n"
	  "- b\n"
	  "- [ ] \n"
	  "  - c\n"
	  "  - d\n"
	  "- e\n"
	  "-- 14\n" },
	/* boxes counted at the flat width (org-element), a tab as 8 (PR 200 second pass) */
	{ 0, "x",
	  " * [/]\n"
	  "\t-\n"
	  " \t* [ ]",
	  " * [0/0]\n"
	  "\t-\n"
	  " \t* [ ]-- 0\n" },
	/* an item read going up at its tab-stop column (current-indentation) */
	{ 3, "M",
	  "\t-\n"
	  " \t+ d ::",
	  "\t- \n"
	  "        - \n"
	  " \t- d ::-- 14\n" },
	/* a line read going down at its tab-stop column */
	{ 0, "T",
	  " \t-\n"
	  " \t]",
	  "        - [ ] \n"
	  " \t- \n"
	  " \t]-- 14\n" },
	/* the top item's column ends the list going down */
	{ 0, "x",
	  " \t-\n"
	  "\t  -\n"
	  "\t y",
	  " \t-\n"
	  "\t  -\n"
	  "\t  y-- 0\n" },
	/* a tab-indented body line grows to its column: indent-line-to by columns */
	{ 24, "M",
	  "      1. [ ] a\n"
	  " \t- [ ] b\n"
	  " \t  more\n",
	  "      1. [ ] a\n"
	  "         - [ ] b\n"
	  "         - \n"
	  " \t   more\n"
	  "-- 43\n" },
	/* the least indented body line after a sublist, by columns */
	{ 13, "x",
	  "\t- [ ] a\n"
	  "\t  - [ ] b\n"
	  " \t c\n",
	  "\t- [X] a\n"
	  "\t  - [X] b\n"
	  " \t  c\n"
	  "-- 13\n" },
	/* org-in-item-p's walk up by columns */
	{ 4, "T",
	  " \t-\n"
	  " \t [",
	  " \t- \n"
	  "        - [ ] \n"
	  " \t [-- 19\n" },
	/* the old bullet stays raw when the cursor is before the item's text */
	{ 0, "M",
	  " -  d ::",
	  " -  :: \n"
	  " - d ::-- 3\n" },
	/* a bullet of three bytes keeps its old form */
	{ 4, "M",
	  "1. \n",
	  "1.\n"
	  "2. \n"
	  "-- 6\n" },
	/* a counter's leading zeros: (1+ (string-to-number "007")) */
	{ 11, "M",
	  "1. [@007] a\n"
	  "2. [ ] b\n",
	  "007. [@007] a\n"
	  "8. \n"
	  "9. [ ] b\n"
	  "-- 17\n" },
	/* a drawer's lines count not for the least indentation */
	{ 13, "x",
	  "\t- [ ] a\n"
	  "\t  - [ ] b\n"
	  "\t  :D:\n"
	  " \t c\n"
	  "\t  :END:\n",
	  "\t- [X] a\n"
	  "\t  - [X] b\n"
	  "\t  :D:\n"
	  " \t c\n"
	  "\t  :END:\n"
	  "-- 13\n" },
	/* org-in-item-p's reference column at an #+END_ line */
	{ 21, "M",
	  "\t- a\n"
	  "\t #+BEGIN_SRC\n"
	  " \t#+END_SRC\n",
	  "\t- a\n"
	  "\t #+BEGIN_SRC\n"
	  " \t#+END_SRC\n"
	  "* \n"
	  "-- 33\n" },
	/* an :END: at the text's start is no drawer around the item (the search for its end once ran away) */
	{ 20, "T",
	  ":END:\n"
	  "#+BEGIN_QUOTE\n"
	  "1. a",
	  ":END:\n"
	  "#+BEGIN_QUOTE\n"
	  "1. [ ] \n"
	  "2. a-- 27\n" },
	/* 21 digits are still counted on, to 22 */
	{ 29, "M",
	  "1. [@999999999999999999999] a\n"
	  "- b\n",
	  "999999999999999999999. [@999999999999999999999] a\n"
	  "1000000000000000000000. \n"
	  "1000000000000000000001. b\n"
	  "-- 74\n" },
	/* a bullet over 21 digits: Org counts on in bignums (1., 2., 3.), Homeros refuses the list
	   rather than cut the bullet (org_todo.el lists it) */
	{ 0, "M",
	  "1234567890123456789012345. \n"
	  "- \n",
	  "1234567890123456789012345. \n"
	  "- \n"
	  "-- error\n" },
	/* and a counter over 21 digits */
	{ 4, "M",
	  "1. [@1234567890123456789012] a\n",
	  "1. [@1234567890123456789012] a\n"
	  "-- error\n" },
	/* Org deletes "more" (a line as indented as the top item ends the list, but in-item finds
	   the item): Homeros keeps the user's text (org_todo.el, !lost) */
	{ 12, "M",
	  "\t- a\n"
	  "  - c\n"
	  "     \tmore\n",
	  "\t- a\n"
	  "        - c\n"
	  "        - \n"
	  "     \tmore\n"
	  "-- 27\n" },
	/* the same with T */
	{ 22, "T",
	  "\t- a\n"
	  "  - c\n"
	  "     \tmore\n",
	  "\t- a\n"
	  "        - c\n"
	  "        - [ ] \n"
	  "     \tmore\n"
	  "-- 31\n" },
	/* a box the cut leaves at the line's end goes */
	{ 9, "M",
	  "- a\n"
	  "+ [X]c\n",
	  "- a\n"
	  "-\n"
	  "- c\n"
	  "-- 8\n" },
	/* Org's stale structure leaves b unchecked under a checked parent; Homeros reads the
	   list again, as Org does at the next key (org_todo.el, !stale) */
	{ 7, "T",
	  "- [ ] a\n"
	  "  - [ ] b\n"
	  "    - [X] c\n",
	  "- [ ] a\n"
	  "- [X] \n"
	  "  - [X] b\n"
	  "    - [X] c\n"
	  "-- 14\n" },
};
int main(void) { for (size_t i = 0; i < sizeof todos / sizeof *todos; i++) { char n[64]; FILE *f;
 sprintf(n, "tt/t%03zu.org", i); f = fopen(n, "wb"); fwrite(todos[i].text, 1, strlen(todos[i].text), f); fclose(f);
 sprintf(n, "tt/t%03zu.org.cmd", i); f = fopen(n, "wb"); fprintf(f, "%zu %s\n", todos[i].pos, todos[i].dirs); fclose(f);
 sprintf(n, "tt/t%03zu.want", i); f = fopen(n, "wb"); fwrite(todos[i].want, 1, strlen(todos[i].want), f); fclose(f); } return 0; }