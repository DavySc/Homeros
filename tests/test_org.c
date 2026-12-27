/* requirements (design/FEATURES.md): F6.1 */
/* The org parser (src/org) on fixed texts, against Org's own answer
   recorded with tools/org_dump.el (Org 9.8.7, Emacs 31.1): the reduced cases
   that disqualified orgize and tree-sitter-org (design/reviews/r2/org/
   reductions), the start of design/org/synthetic-agenda.org, and the cases
   tools/org_conform.py once found differing, and Emacs's [[:word:]] and
   [[:alnum:]] above ASCII in drawer names, footnote labels and tags, and
   the timestamps of planning and clock lines, and org-todo's steps (tools/org_todo.el).  Each text also passes the
   fuzzer's checks (outline model, invariants, subtree reparse). */
#define _GNU_SOURCE
#define ORG_DRV_LIB
#include <time.h>
#include "check.h"
#include "org_drv.c"
#include "../src/org/priv.h"
#define LLVMFuzzerTestOneInput fuzz_org_unused
#include "fuzz_org.c"

static const struct { const char *name, *text, *want; } cases[] = {
	{ "a.org",
	  "* TODO x\n"
	  "SCHEDULED: <2026-11-22 Sun .+1d>\n"
	  ":PROPERTIES:\n"
	  ":EFFORT: 0:12\n"
	  ":END:\n",
	  "headline 0 0 9 75 75\n"
	  "+ 1 TODO - - \"x\" \n"
	  "section 9 9 9 75 75\n"
	  "planning 9 9 - - 42\n"
	  "@ scheduled active - 2026 11 22 - - 2026 11 22 - - restart 1 day - - - - - 20 41\n"
	  "property-drawer 42 42 55 69 75\n"
	  "node-property 55 55 - - 69\n" },
	{ "aff.org",
	  "#+NAME: a\n"
	  "\n"
	  "#+CAPTION[s]: c\n"
	  "# comment\n"
	  "#+RESULTS:\n"
	  ": 1\n",
	  "section 0 0 0 52 52\n"
	  "keyword 0 0 - - 11\n"
	  "keyword 11 11 - - 27\n"
	  "comment 27 27 - - 37\n"
	  "fixed-width 37 48 - - 52\n" },
	{ "b.org",
	  "* TODO x\n"
	  "SCHEDULED: <2026-11-22 Sun +1d>\n"
	  ":PROPERTIES:\n"
	  ":EFFORT: 0:12\n"
	  ":END:\n",
	  "headline 0 0 9 74 74\n"
	  "+ 1 TODO - - \"x\" \n"
	  "section 9 9 9 74 74\n"
	  "planning 9 9 - - 41\n"
	  "@ scheduled active - 2026 11 22 - - 2026 11 22 - - cumulate 1 day - - - - - 20 40\n"
	  "property-drawer 41 41 54 68 74\n"
	  "node-property 54 54 - - 68\n" },
	{ "blocks.org",
	  "#+begin_src c -n 3 :results output\n"
	  "x\n"
	  "#+end_src\n"
	  "#+BEGIN_QUOTE\n"
	  "\n"
	  "#+END_QUOTE\n"
	  "#+begin_verse\n"
	  "#+end_verse\n"
	  "#+begin_foo bar\n"
	  "* not\n"
	  "#+end_foo\n",
	  "section 0 0 0 116 116\n"
	  "src-block 0 0 - - 47\n"
	  "quote-block 47 47 61 62 74\n"
	  "paragraph 61 61 61 62 62\n"
	  "verse-block 74 74 88 88 100\n"
	  "paragraph 100 100 100 116 116\n"
	  "headline 116 116 122 132 132\n"
	  "+ 1 - - - \"not\" \n"
	  "section 122 122 122 132 132\n"
	  "paragraph 122 122 122 132 132\n" },
	{ "c.org",
	  "* TODO x\n"
	  "SCHEDULED: <2026-11-22 Sun>\n"
	  ":PROPERTIES:\n"
	  ":EFFORT: 0:12\n"
	  ":END:\n",
	  "headline 0 0 9 70 70\n"
	  "+ 1 TODO - - \"x\" \n"
	  "section 9 9 9 70 70\n"
	  "planning 9 9 - - 37\n"
	  "@ scheduled active - 2026 11 22 - - 2026 11 22 - - - - - - - - - - 20 36\n"
	  "property-drawer 37 37 50 64 70\n"
	  "node-property 50 50 - - 64\n" },
	{ "call.org",
	  "#+CALL: x[a\n"
	  "* h\n"
	  "]  (b)\n"
	  "after\n",
	  "section 0 0 0 12 12\n"
	  "babel-call 0 0 - - 23\n"
	  "headline 12 12 16 29 29\n"
	  "+ 1 - - - \"h\" \n"
	  "section 16 16 16 29 29\n"
	  "paragraph 16 16 16 29 29\n" },
	{ "call2.org",
	  "#+CALL: \n"
	  "   a b\n"
	  "\n"
	  "c\n",
	  "section 0 0 0 19 19\n"
	  "babel-call 0 0 - - 17\n"
	  "paragraph 17 17 17 19 19\n" },
	{ "d.org",
	  "* TODO x\n"
	  "SCHEDULED: <2026-11-22 Mon .+1d>\n"
	  ":PROPERTIES:\n"
	  ":EFFORT: 0:12\n"
	  ":END:\n",
	  "headline 0 0 9 75 75\n"
	  "+ 1 TODO - - \"x\" \n"
	  "section 9 9 9 75 75\n"
	  "planning 9 9 - - 42\n"
	  "@ scheduled active - 2026 11 22 - - 2026 11 22 - - restart 1 day - - - - - 20 41\n"
	  "property-drawer 42 42 55 69 75\n"
	  "node-property 55 55 - - 69\n" },
	{ "drawer.org",
	  "* h\n"
	  ":LOGBOOK:\n"
	  "CLOCK: [2026-11-01 Sun 09:00]--[2026-11-01 Sun 10:30] =>  1:30\n"
	  "- State \"DONE\" from \"TODO\" [2026-11-02 Mon 10:31]\n"
	  ":END:\n"
	  "\n"
	  ":x:\n"
	  ":END:\n",
	  "headline 0 0 4 144 144\n"
	  "+ 1 - - - \"h\" \n"
	  "section 4 4 4 144 144\n"
	  "drawer 4 4 14 127 134\n"
	  "clock 14 14 - - 77\n"
	  "@ clock inactive-range daterange 2026 11 1 9 0 2026 11 1 10 30 - - - - - - - - 21 68\n"
	  "= 1:30\n"
	  "plain-list 77 77 77 127 127\n"
	  "item 77 77 79 127 127\n"
	  "paragraph 79 79 79 127 127\n"
	  "drawer 134 134 - - 144\n" },
	{ "dynblank.org",
	  "#+BEGIN: clocktable :scope file\n"
	  "\n"
	  "  \\begin{equation}\n"
	  " x\n"
	  "#+END:\n",
	  "section 0 0 0 62 62\n"
	  "dynamic-block 0 0 32 55 62\n"
	  "paragraph 32 32 32 33 33\n"
	  "paragraph 33 33 33 55 55\n" },
	{ "e.org",
	  "* TODO x\n"
	  "SCHEDULED: <2026-11-22 Sun ++1w>\n"
	  ":PROPERTIES:\n"
	  ":EFFORT: 0:12\n"
	  ":END:\n",
	  "headline 0 0 9 75 75\n"
	  "+ 1 TODO - - \"x\" \n"
	  "section 9 9 9 75 75\n"
	  "planning 9 9 - - 42\n"
	  "@ scheduled active - 2026 11 22 - - 2026 11 22 - - catch-up 1 week - - - - - 20 41\n"
	  "property-drawer 42 42 55 69 75\n"
	  "node-property 55 55 - - 69\n" },
	{ "empty.org",
	  "",
	  "" },
	{ "f.org",
	  "* TODO x\n"
	  "SCHEDULED: <2026-11-22 Sun .+1d/3d>\n"
	  ":PROPERTIES:\n"
	  ":STYLE: habit\n"
	  ":END:\n",
	  "headline 0 0 9 78 78\n"
	  "+ 1 TODO - - \"x\" \n"
	  "section 9 9 9 78 78\n"
	  "planning 9 9 - - 45\n"
	  "@ scheduled active - 2026 11 22 - - 2026 11 22 - - restart 1 day 3 day - - - 20 44\n"
	  "property-drawer 45 45 58 72 78\n"
	  "node-property 58 58 - - 72\n" },
	{ "foot.org",
	  "[fn:1] a\n"
	  "\n"
	  "\n"
	  "b\n"
	  "[fn:2]\n"
	  "\n"
	  " c\n"
	  "#+NAME: x\n"
	  "[fn:3] d\n",
	  "section 0 0 0 43 43\n"
	  "footnote-definition 0 0 7 9 11\n"
	  "paragraph 7 7 7 9 9\n"
	  "paragraph 11 11 11 13 13\n"
	  "footnote-definition 13 13 21 24 24\n"
	  "paragraph 21 21 21 24 24\n"
	  "footnote-definition 24 34 41 43 43\n"
	  "paragraph 41 41 41 43 43\n" },
	{ "g.org",
	  "* TODO x\n"
	  "SCHEDULED: <2026-11-22 Sun 09:00 +1w -2d>\n"
	  ":PROPERTIES:\n"
	  ":EFFORT: 0:12\n"
	  ":END:\n",
	  "headline 0 0 9 84 84\n"
	  "+ 1 TODO - - \"x\" \n"
	  "section 9 9 9 84 84\n"
	  "planning 9 9 - - 51\n"
	  "@ scheduled active - 2026 11 22 9 0 2026 11 22 9 0 cumulate 1 week - - all 2 day 20 50\n"
	  "property-drawer 51 51 64 78 84\n"
	  "node-property 64 64 - - 78\n" },
	{ "items.org",
	  "- [ ] a\n"
	  "- [X] b :: c\n"
	  "  1. [@3] d\n"
	  "  2) e :: f\n"
	  "\n"
	  "\n"
	  "- g\n"
	  "\t* h\n",
	  "section 0 0 0 56 56\n"
	  "plain-list 0 0 0 45 47\n"
	  "item 0 0 6 8 8\n"
	  "paragraph 6 6 6 8 8\n"
	  "item 8 8 19 45 45\n"
	  "paragraph 19 19 19 21 21\n"
	  "plain-list 21 21 21 45 45\n"
	  "item 21 21 31 33 33\n"
	  "paragraph 31 31 31 33 33\n"
	  "item 33 33 38 45 45\n"
	  "paragraph 38 38 38 45 45\n"
	  "plain-list 47 47 47 56 56\n"
	  "item 47 47 49 56 56\n"
	  "paragraph 49 49 49 51 51\n"
	  "plain-list 51 51 51 56 56\n"
	  "item 51 51 54 56 56\n"
	  "paragraph 54 54 54 56 56\n" },
	{ "latex.org",
	  "\\begin{align*}\n"
	  "x\n"
	  "\\end{align*}\n"
	  "para\n"
	  "\\begin{x}\\end{x}\n",
	  "section 0 0 0 52 52\n"
	  "latex-environment 0 0 - - 30\n"
	  "paragraph 30 30 30 35 35\n"
	  "latex-environment 35 35 - - 52\n" },
	{ "listdyn.org",
	  "- a\n"
	  "  #+BEGIN:\n"
	  "  b\n"
	  "  #+END\n"
	  "- c\n",
	  "section 0 0 0 31 31\n"
	  "plain-list 0 0 0 31 31\n"
	  "item 0 0 2 27 27\n"
	  "paragraph 2 2 2 4 4\n"
	  "keyword 4 4 - - 15\n"
	  "paragraph 15 15 15 27 27\n"
	  "item 27 27 29 31 31\n"
	  "paragraph 29 29 29 31 31\n" },
	{ "outline.org",
	  "* a\n"
	  "\n"
	  "** b\n"
	  "*** c\n"
	  "* d",
	  "headline 0 0 5 16 16\n"
	  "+ 1 - - - \"a\" \n"
	  "headline 5 5 10 16 16\n"
	  "+ 2 - - - \"b\" \n"
	  "headline 10 10 - - 16\n"
	  "+ 3 - - - \"c\" \n"
	  "headline 16 16 - - 19\n"
	  "+ 1 - - - \"d\" \n" },
	{ "para.org",
	  "a\n"
	  "#+BEGIN_SRC\n"
	  "b\n"
	  "----- \n"
	  "-----x\n"
	  "%%(diary)\n",
	  "section 0 0 0 40 40\n"
	  "paragraph 0 0 0 16 16\n"
	  "horizontal-rule 16 16 - - 23\n"
	  "paragraph 23 23 23 30 30\n"
	  "diary-sexp 30 30 - - 40\n" },
	{ "prio.org",
	  "* TODO [#a] x\n"
	  "* foo [#B] bar :t:\n"
	  "** NEXT [#12] COMMENT y :a:b:\n"
	  "*** [#65] z\n",
	  "headline 0 0 - - 14\n"
	  "+ 1 TODO 97 - \"x\" \n"
	  "headline 14 14 33 75 75\n"
	  "+ 1 - 66 - \"bar\" t\n"
	  "headline 33 33 63 75 75\n"
	  "+ 2 NEXT 12 c \"y\" a:b\n"
	  "headline 63 63 - - 75\n"
	  "+ 3 - - - \"[#65] z\" \n" },
	{ "synth.org",
	  "#+title: Synthetic agenda file\n"
	  "\n"
	  "** NEXT Item 0\n"
	  "SCHEDULED: <2026-11-18 Mon .+1d> DEADLINE: <2026-12-19 Tue>\n"
	  ":PROPERTIES:\n"
	  ":EFFORT: 0:12\n"
	  ":END:\n"
	  ":LOGBOOK:\n"
	  "CLOCK: [2026-11-14 Mon 09:00]--[2026-11-03 Mon 10:30] =>  1:30\n"
	  "- State \"DONE\"       from \"TODO\"       [2026-11-02 Mon 10:31]\n"
	  ":END:\n"
	  "See [[file:notes.org::*Item 0][item]] and https://example.com/0 and <2026-11-19 Wed 10:00>.\n"
	  "- one\n"
	  "- [ ] two\n"
	  "  1. nested\n"
	  "* Item 1\n"
	  ":LOGBOOK:\n"
	  "CLOCK: [2026-11-28 Mon 09:00]--[2026-11-05 Mon 10:30] =>  1:30\n"
	  "- State \"DONE\"       from \"TODO\"       [2026-11-02 Mon 10:31]\n"
	  ":END:\n"
	  "See [[file:notes.org::*Item 1][item]] and https://example.com/1 and <2026-11-10 Wed 10:00>.\n"
	  "**** NEXT Item 2\n"
	  "#+begin_src C\n"
	  "x = 1\n"
	  "#+end_src\n"
	  "** DONE Item 3\n"
	  "SCHEDULED: <2026-11-06 Mon> DEADLINE: <2026-12-08 Tue>\n"
	  ":PROPERTIES:\n"
	  ":EFFORT: 0:41\n"
	  ":END:\n"
	  "- one\n"
	  "- [ ] two\n"
	  "  1. nested\n"
	  "** NEXT [#B] Item 4 :home:lean:\n"
	  "SCHEDULED: <2026-11-22 Mon .+1d> DEADLINE: <2026-12-18 Tue>\n"
	  "** TODO Item 5\n"
	  "SCHEDULED: <2026-11-22 Mon .+1d> DEADLINE: <2026-12-24 Tue>\n"
	  "See [[file:notes.org::*Item 5][item]] and https://example.com/5 and <2026-11-13 Wed 10:00>.\n"
	  "** TODO Item 6\n"
	  ":LOGBOOK:\n"
	  "CLOCK: [2026-11-10 Mon 09:00]--[2026-11-05 Mon 10:30] =>  1:30\n"
	  "- State \"DONE\"       from \"TODO\"       [2026-11-02 Mon 10:31]\n"
	  ":END:\n"
	  "* DONE Item 7\n"
	  "* NEXT [#A] Item 8\n"
	  ":PROPERTIES:\n"
	  ":EFFORT: 0:21\n"
	  ":END:\n"
	  ":LOGBOOK:\n"
	  "CLOCK: [2026-11-01 Mon 09:00]--[2026-11-05 Mon 10:30] =>  1:30\n"
	  "- State \"DONE\"       from \"TODO\"       [2026-11-02 Mon 10:31]\n"
	  ":END:\n"
	  "**** Item 9\n"
	  "** TODO [#A] Item 10 :work:\n"
	  "SCHEDULED: <2026-11-04 Mon> DEADLINE: <2026-12-02 Tue>\n"
	  ":PROPERTIES:\n"
	  ":EFFORT: 0:44\n"
	  ":END:\n"
	  ":LOGBOOK:\n"
	  "CLOCK: [2026-11-12 Mon 09:00]--[2026-11-20 Mon 10:30] =>  1:30\n",
	  "section 0 0 0 32 32\n"
	  "keyword 0 0 - - 32\n"
	  "headline 32 32 47 401 401\n"
	  "+ 2 NEXT - - \"Item 0\" \n"
	  "section 47 47 47 401 401\n"
	  "planning 47 47 - - 107\n"
	  "@ deadline active - 2026 12 19 - - 2026 12 19 - - - - - - - - - - 90 106\n"
	  "@ scheduled active - 2026 11 18 - - 2026 11 18 - - restart 1 day - - - - - 58 80\n"
	  "property-drawer 107 107 120 134 140\n"
	  "node-property 120 120 - - 134\n"
	  "drawer 140 140 150 275 281\n"
	  "clock 150 150 - - 213\n"
	  "@ clock inactive-range daterange 2026 11 14 9 0 2026 11 3 10 30 - - - - - - - - 157 204\n"
	  "= 1:30\n"
	  "plain-list 213 213 213 275 275\n"
	  "item 213 213 215 275 275\n"
	  "paragraph 215 215 215 275 275\n"
	  "paragraph 281 281 281 373 373\n"
	  "plain-list 373 373 373 401 401\n"
	  "item 373 373 375 379 379\n"
	  "paragraph 375 375 375 379 379\n"
	  "item 379 379 385 401 401\n"
	  "paragraph 385 385 385 389 389\n"
	  "plain-list 389 389 389 401 401\n"
	  "item 389 389 394 401 401\n"
	  "paragraph 394 394 394 401 401\n"
	  "headline 401 401 410 1236 1236\n"
	  "+ 1 - - - \"Item 1\" \n"
	  "section 410 410 410 643 643\n"
	  "drawer 410 410 420 545 551\n"
	  "clock 420 420 - - 483\n"
	  "@ clock inactive-range daterange 2026 11 28 9 0 2026 11 5 10 30 - - - - - - - - 427 474\n"
	  "= 1:30\n"
	  "plain-list 483 483 483 545 545\n"
	  "item 483 483 485 545 545\n"
	  "paragraph 485 485 485 545 545\n"
	  "paragraph 551 551 551 643 643\n"
	  "headline 643 643 660 690 690\n"
	  "+ 4 NEXT - - \"Item 2\" \n"
	  "section 660 660 660 690 690\n"
	  "src-block 660 660 - - 690\n"
	  "headline 690 690 705 821 821\n"
	  "+ 2 DONE - - \"Item 3\" \n"
	  "section 705 705 705 821 821\n"
	  "planning 705 705 - - 760\n"
	  "@ deadline active - 2026 12 8 - - 2026 12 8 - - - - - - - - - - 743 759\n"
	  "@ scheduled active - 2026 11 6 - - 2026 11 6 - - - - - - - - - - 716 733\n"
	  "property-drawer 760 760 773 787 793\n"
	  "node-property 773 773 - - 787\n"
	  "plain-list 793 793 793 821 821\n"
	  "item 793 793 795 799 799\n"
	  "paragraph 795 795 795 799 799\n"
	  "item 799 799 805 821 821\n"
	  "paragraph 805 805 805 809 809\n"
	  "plain-list 809 809 809 821 821\n"
	  "item 809 809 814 821 821\n"
	  "paragraph 814 814 814 821 821\n"
	  "headline 821 821 853 913 913\n"
	  "+ 2 NEXT 66 - \"Item 4\" home:lean\n"
	  "section 853 853 853 913 913\n"
	  "planning 853 853 - - 913\n"
	  "@ deadline active - 2026 12 18 - - 2026 12 18 - - - - - - - - - - 896 912\n"
	  "@ scheduled active - 2026 11 22 - - 2026 11 22 - - restart 1 day - - - - - 864 886\n"
	  "headline 913 913 928 1080 1080\n"
	  "+ 2 TODO - - \"Item 5\" \n"
	  "section 928 928 928 1080 1080\n"
	  "planning 928 928 - - 988\n"
	  "@ deadline active - 2026 12 24 - - 2026 12 24 - - - - - - - - - - 971 987\n"
	  "@ scheduled active - 2026 11 22 - - 2026 11 22 - - restart 1 day - - - - - 939 961\n"
	  "paragraph 988 988 988 1080 1080\n"
	  "headline 1080 1080 1095 1236 1236\n"
	  "+ 2 TODO - - \"Item 6\" \n"
	  "section 1095 1095 1095 1236 1236\n"
	  "drawer 1095 1095 1105 1230 1236\n"
	  "clock 1105 1105 - - 1168\n"
	  "@ clock inactive-range daterange 2026 11 10 9 0 2026 11 5 10 30 - - - - - - - - 1112 1159\n"
	  "= 1:30\n"
	  "plain-list 1168 1168 1168 1230 1230\n"
	  "item 1168 1168 1170 1230 1230\n"
	  "paragraph 1170 1170 1170 1230 1230\n"
	  "headline 1236 1236 - - 1250\n"
	  "+ 1 DONE - - \"Item 7\" \n"
	  "headline 1250 1250 1269 1644 1644\n"
	  "+ 1 NEXT 65 - \"Item 8\" \n"
	  "section 1269 1269 1269 1443 1443\n"
	  "property-drawer 1269 1269 1282 1296 1302\n"
	  "node-property 1282 1282 - - 1296\n"
	  "drawer 1302 1302 1312 1437 1443\n"
	  "clock 1312 1312 - - 1375\n"
	  "@ clock inactive-range daterange 2026 11 1 9 0 2026 11 5 10 30 - - - - - - - - 1319 1366\n"
	  "= 1:30\n"
	  "plain-list 1375 1375 1375 1437 1437\n"
	  "item 1375 1375 1377 1437 1437\n"
	  "paragraph 1377 1377 1377 1437 1437\n"
	  "headline 1443 1443 - - 1455\n"
	  "+ 4 - - - \"Item 9\" \n"
	  "headline 1455 1455 1483 1644 1644\n"
	  "+ 2 TODO 65 - \"Item 10\" work\n"
	  "section 1483 1483 1483 1644 1644\n"
	  "planning 1483 1483 - - 1538\n"
	  "@ deadline active - 2026 12 2 - - 2026 12 2 - - - - - - - - - - 1521 1537\n"
	  "@ scheduled active - 2026 11 4 - - 2026 11 4 - - - - - - - - - - 1494 1511\n"
	  "property-drawer 1538 1538 1551 1565 1571\n"
	  "node-property 1551 1551 - - 1565\n"
	  "paragraph 1571 1571 1571 1581 1581\n"
	  "clock 1581 1581 - - 1644\n"
	  "@ clock inactive-range daterange 2026 11 12 9 0 2026 11 20 10 30 - - - - - - - - 1588 1635\n"
	  "= 1:30\n" },
	{ "t1.org",
	  "#+NAME: data\n"
	  "| a | b |\n"
	  "| 1 | 2 |\n",
	  "section 0 0 0 33 33\n"
	  "table 0 13 13 33 33\n"
	  "table-row 13 13 14 22 23\n"
	  "table-row 23 23 24 32 33\n" },
	{ "t2.org",
	  "| a | b |\n"
	  "| 1 | 2 |\n",
	  "section 0 0 0 20 20\n"
	  "table 0 0 0 20 20\n"
	  "table-row 0 0 1 9 10\n"
	  "table-row 10 10 11 19 20\n" },
	{ "t3.org",
	  "#+CAPTION: cap\n"
	  "| a | b |\n",
	  "section 0 0 0 25 25\n"
	  "table 0 15 15 25 25\n"
	  "table-row 15 15 16 24 25\n" },
	{ "t4.org",
	  "#+TBLNAME: x\n"
	  "| a |\n",
	  "section 0 0 0 19 19\n"
	  "table 0 13 13 19 19\n"
	  "table-row 13 13 14 18 19\n" },
	{ "t5.org",
	  "#+NAME: s\n"
	  "#+begin_src sh\n"
	  "echo\n"
	  "#+end_src\n",
	  "section 0 0 0 40 40\n"
	  "src-block 0 10 - - 40\n" },
	{ "t6.org",
	  "#+ATTR_HTML: :width 3\n"
	  "| a |\n",
	  "section 0 0 0 28 28\n"
	  "table 0 22 22 28 28\n"
	  "table-row 22 22 23 27 28\n" },
	{ "table.org",
	  "#+NAME: t\n"
	  "| a | b |\n"
	  "|---+---|\n"
	  "|  1 |\n"
	  "#+TBLFM: $2=$1\n"
	  "\n"
	  "+--+--+\n"
	  "| x|  |\n"
	  "+--+--+\n",
	  "section 0 0 0 77 77\n"
	  "table 0 10 10 37 53\n"
	  "table-row 10 10 11 19 20\n"
	  "table-row 20 20 - - 30\n"
	  "table-row 30 30 31 36 37\n"
	  "table 53 53 - - 77\n" },
	{ "tags.org",
	  "* :a:\n"
	  "* x :a::b:\n"
	  "* y :@x_1:%:\n"
	  "*  \t\n"
	  "* COMMENT\n"
	  "* TODO\n",
	  "headline 0 0 - - 6\n"
	  "+ 1 - - - \"\" a\n"
	  "headline 6 6 - - 17\n"
	  "+ 1 - - - \"x\" a::b\n"
	  "headline 17 17 - - 30\n"
	  "+ 1 - - - \"y\" @x_1:%\n"
	  "headline 30 30 - - 35\n"
	  "+ 1 - - - \"\" \n"
	  "headline 35 35 - - 45\n"
	  "+ 1 - - c \"\" \n"
	  "headline 45 45 - - 52\n"
	  "+ 1 TODO - - \"\" \n" },
	{ "top.org",
	  "\n"
	  "\n"
	  "# c\n"
	  ":PROPERTIES:\n"
	  ":ID: x\n"
	  ":END:\n"
	  "* h\n"
	  "  SCHEDULED: <2026-11-22 Sun>\n"
	  "\n"
	  ":PROPERTIES:\n"
	  ":A: b\n"
	  ":END:\n",
	  "section 2 2 2 32 32\n"
	  "comment 2 2 - - 6\n"
	  "property-drawer 6 6 19 26 32\n"
	  "node-property 19 19 - - 26\n"
	  "headline 32 32 36 92 92\n"
	  "+ 1 - - - \"h\" \n"
	  "section 36 36 36 92 92\n"
	  "planning 36 36 - - 67\n"
	  "@ scheduled active - 2026 11 22 - - 2026 11 22 - - - - - - - - - - 49 65\n"
	  "property-drawer 67 67 80 86 92\n"
	  "node-property 80 80 - - 86\n" },
	{ "ts-clock.org",
	  "CLOCK: [2026-11-01 Sun 09:00 +1D --3W]\n"
	  "clock: [2026-11-01 Sun 9:00-10:00]--[2026-11-02 Mon 8:00] =>  23:00\n"
	  "CLOCK: => 1:00\n",
	  "section 0 0 0 122 122\n"
	  "clock 0 0 - - 39\n"
	  "@ clock inactive - 2026 11 1 9 0 2026 11 1 9 0 cumulate 1 year - - first 3 year 7 38\n"
	  "= running\n"
	  "clock 39 39 - - 107\n"
	  "@ clock inactive-range daterange 2026 11 1 9 0 2026 11 2 8 0 - - - - - - - - 46 97\n"
	  "= 23:00\n"
	  "clock 107 107 - - 122\n"
	  "= 1:00\n" },
	{ "ts-odd.org",
	  "* a\n"
	  "SCHEDULED: <2026-11-22 Sun +1D -2D]--[2026-11-23 9:00] xCLOSED:[2026-11-01 Mon. 123:45] DEADLINE:<2026-11-22 DEADLINE: x>\n"
	  "CLOCK: [2026-11-01 Sun 09:00 +1D --3W] =>  x y\n"
	  "CLOCK: <%%(a]b) 9:00>   => 0:10\f\n"
	  "CLOCK: [2026-11-01 Sun 9:00-10:00] =>   2:00  \n",
	  "headline 0 0 4 253 253\n"
	  "+ 1 - - - \"a\" \n"
	  "section 4 4 4 253 253\n"
	  "planning 4 4 - - 126\n"
	  "@ closed inactive - 2026 11 1 - - 2026 11 1 - - - - - - - - - - 67 92\n"
	  "@ scheduled active-range daterange 2026 11 22 - - 2026 11 23 9 0 - - - - - - - - 15 59\n"
	  "paragraph 126 126 126 253 253\n" },
	{ "ts-planning.org",
	  "* TODO a\n"
	  "SCHEDULED: <2026-11-22 Sun .+1d/3d> DEADLINE: <2026-11-22 Sun 9:00-10:30 -2d>\n"
	  ":LOGBOOK:\n"
	  "CLOCK: [2026-11-01 Sun 09:00]--[2026-11-01 Sun 10:30] =>  1:30\n"
	  "CLOCK: [2026-11-01 Sun 11:00]\n"
	  ":END:\n"
	  "* b\n"
	  "CLOSED: [2026-11-02 Mon 08:00] SCHEDULED: <%%(diary-float t 4 2) 9:00-10:00>\n",
	  "headline 0 0 9 196 196\n"
	  "+ 1 TODO - - \"a\" \n"
	  "section 9 9 9 196 196\n"
	  "planning 9 9 - - 87\n"
	  "@ deadline active-range timerange 2026 11 22 9 0 2026 11 22 10 30 - - - - - all 2 day 55 86\n"
	  "@ scheduled active - 2026 11 22 - - 2026 11 22 - - restart 1 day 3 day - - - 20 45\n"
	  "drawer 87 87 97 190 196\n"
	  "clock 97 97 - - 160\n"
	  "@ clock inactive-range daterange 2026 11 1 9 0 2026 11 1 10 30 - - - - - - - - 104 151\n"
	  "= 1:30\n"
	  "clock 160 160 - - 190\n"
	  "@ clock inactive - 2026 11 1 11 0 2026 11 1 11 0 - - - - - - - - 167 189\n"
	  "= running\n"
	  "headline 196 196 200 277 277\n"
	  "+ 1 - - - \"b\" \n"
	  "section 200 200 200 277 277\n"
	  "planning 200 200 - - 277\n"
	  "@ closed inactive - 2026 11 2 8 0 2026 11 2 8 0 - - - - - - - - 208 231\n"
	  "@ scheduled diary timerange - - - 9 0 - - - 10 0 - - - - - - - - 242 276\n" },
	{ "uni-drawer.org",
	  ":x·:\n"
	  "a\n"
	  ":END:\n"
	  ":x→:\n"
	  "b\n"
	  ":END:\n",
	  "section 0 0 0 29 29\n"
	  "drawer 0 0 6 8 14\n"
	  "paragraph 6 6 6 8 8\n"
	  "paragraph 14 14 14 29 29\n" },
	{ "uni-fn.org",
	  "[fn:x·] a\n"
	  "\n"
	  "[fn:xº] b\n",
	  "section 0 0 0 23 23\n"
	  "footnote-definition 0 0 9 23 23\n"
	  "paragraph 9 9 9 11 12\n"
	  "paragraph 12 12 12 23 23\n" },
	{ "uni-tags.org",
	  "* a :x²:\n"
	  "* b :xº:\n"
	  "* c :é·:\n",
	  "headline 0 0 - - 10\n"
	  "+ 1 - - - \"a :x²:\" \n"
	  "headline 10 10 - - 20\n"
	  "+ 1 - - - \"b\" xº\n"
	  "headline 20 20 - - 31\n"
	  "+ 1 - - - \"c :é·:\" \n" },
	{ "ws.org",
	  "  \n"
	  "\n"
	  "  ",
	  "section 4 4 4 6 6\n"
	  "paragraph 4 4 4 6 6\n" },
};

/* org-todo's steps (tools/org_todo.el, kittymax's settings, at its clock):
   the last ORDERED value counts, a repeat from no keyword returns to none
   and moves a week, an undone child blocks, CLOSED goes when undone, a
   COMMENT headline's notes indent as its drawer */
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
	/* an hour repeater without a time: Org stops ("Cannot repeat in 1 hour(s) because no hour has been set") */
	{ 2, "r",
	  "* WAIT a\n"
	  "SCHEDULED: <2026-11-20 Fri +1h>\n",
	  "* TODO a\n"
	  "SCHEDULED: <2026-11-20 Fri +1h>\n"
	  ":PROPERTIES:\n"
	  ":LAST_REPEAT: [2026-11-19 Thu 17:30]\n"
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
	/* the new item has no box or counter, whatever its text reads as: a
	   rewritten one loses what looks like a box, and numbers on from the
	   item before (PR 200's third review) */
	{ 5, "M", "1. a [ ] b\n", "1. a\n2. b\n-- 8\n" },
	/* x reads no box after a counter of a letter, as org-at-item-checkbox-p (PR 200's fourth review) */
	{ 3, "x", "- [@a] [X] b\n", "- [@a] [X] b\n-- 3\n" },
	{ 3, "x", "- [@start:5] [X] b\n", "- [@start:5] [ ] b\n-- 3\n" },   /* a number counter: the box is read */
	{ 5, "M", "1. a [@5] c\n2. d\n", "1. a\n2. [@5] c\n3. d\n-- 13\n" },
	{ 8, "M", "- a\n+ b [X] c\n", "- a\n- b\n- c\n-- 10\n" },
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
	/* the limits exactly (PR 200's third review): a bullet of 21 digits is Org's, of 22
	   refused; bullets and counters of 40 digits stay inside their buffers */
	{ 25, "M", "123456789012345678901. a\n- b\n", "1. a\n2. \n3. b\n-- 8\n" },
	{ 26, "M", "1234567890123456789012. a\n- b\n", "1234567890123456789012. a\n- b\n-- error\n" },
	{ 44, "M", "1234567890123456789012345678901234567890. a\n- b\n", "1234567890123456789012345678901234567890. a\n- b\n-- error\n" },
	{ 48, "M", "1. [@9999999999999999999999999999999999999999] a\n2. b\n", "1. [@9999999999999999999999999999999999999999] a\n2. b\n-- error\n" },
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

/* the timed checks compare two CPU times taken on one runner, so its
   speed cancels (PR 127: a bound in milliseconds let a plant through on
   a fast runner and failed 1 run in 4 beside a build) */
static double cpu_ms(void)
{
	struct timespec t;
	clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &t);
	return t.tv_sec * 1e3 + t.tv_nsec / 1e6;
}
/* each side's least of 5 tries: a busy machine only adds time, so the
   least is the steady time, and a slow try on one side cannot let a
   plant through (PR 143's review: plant 103 escaped 1 run in 235 when
   any one of 3 tries under the bound passed; least of 3 let one clean
   run of 30 reach 31.5 on the bound 40 below) */
static double least(double a, double b) { return a < b ? a : b; }
/* a fresh OrgFx of s: line 1 coloured in pieces of p bytes, then shown,
   with c spans; the time of all of it */
static double colour_line(const char *s, size_t m, size_t p, size_t c)
{
	static unsigned char f[65536];
	static Conceal k[64];
	double t0 = cpu_ms();
	Text *t = text_new(s, m);
	OrgFx *x = t ? orgfx_new(t) : NULL;
	CHECK(x && orgfx_update(x, NULL));
	for (size_t a = 0; a < m; a += p) orgfx_faces(x, a, a + p < m ? a + p : m, f + a);
	CHECK(orgfx_conceal(x, 1, k, 64) == c);
	double ms = cpu_ms() - t0;
	orgfx_free(x);
	text_free(t);
	return ms;
}
/* a fresh OrgFx of s, parsed: 50 lines of w bytes from l0 shown, with c
   spans each (none on line 0 when c0), then coloured into f; their time */
static double frame(const char *s, size_t m, size_t l0, size_t w, size_t c, int c0, unsigned char *f)
{
	static Conceal k[64];
	Text *t = text_new(s, m);
	OrgFx *x = t ? orgfx_new(t) : NULL;
	CHECK(x && orgfx_update(x, NULL));
	double t0 = cpu_ms();
	for (size_t l = l0; l < l0 + 50; l++) CHECK(orgfx_conceal(x, l, k, 64) == (l || !c0 ? c : 0));
	orgfx_faces(x, l0 * w, (l0 + 50) * w, f);
	double ms = cpu_ms() - t0;
	orgfx_free(x);
	text_free(t);
	return ms;
}
/* orgfx_latex and orgfx_latex_header: tools/org_show.el's "!tex" and "!hdr"
   lines, as Org gave them (the overlays org-latex-preview leaves,
   org-export's :latex-header) */
static const struct { const char *text, *want; } texes[] = {
	{ "a \\begin{x} b\n", "" },   /* \begin only at a line's start: Org's regexp */
	{ "a \\begin{x}\\foo\n", "" },   /* nor the fragment it ends at */
	{ "\\begin{} a\n", "" },   /* a name of one or more of [A-Za-z0-9*] */
	{ "\\begin{a*} b\n", "!tex 0 10 0\n" },
	{ "\\begin{a1} b\n", "!tex 0 10 0\n" },
	{ "#+LATEX_HEADER: \\x\r\n", "!hdr \\x\n" },
	{ "\\begin{x}\n\\end{x}\n\r\n \r\na\n", "!tex 0 17 1\n" },   /* the \r too before it */
	{ "\\begin{x}\\foo\n", "!tex 9 13 0\n" },
	{ "\\(a\nb $c\\)\n", "!tex 0 10 0\n" },   /* line 1 starts inside a fragment: the search goes on from its end */
	{ "\\begin{x}\na\n\\end{x}\n\nb $y$ \n", "!tex 0 19 1\n!tex 23 26 0\n" },   /* the newlines after it dropped */
	/* the environment's overlay deletes its captions' fragments' (org-place-formula-image) */
	{ "#+caption: $a$ $1\n#+caption: $b$\n\\begin{x}\n\\end{x}\n", "!tex 0 50 1\n" },
	{ "#+caption: $1\n#+caption: $a$\n\\begin{x}\n\\end{x}\n", "!tex 0 46 1\n" },
	{
	  "#+LATEX_HEADER: \\usepackage{x}  \n"
	  "#+latex_header:\n"
	  "See $x$ and \\(a\\) or $$b$$ and \\[c\n"
	  "\\] then ~$q$~.\n"
	  "#+name: e\n"
	  "\\begin{equation}\n"
	  "x\n"
	  "\\end{equation}\n"
	  "\n"
	  "* H $y$\n",
	  "!tex 53 56 0\n"
	  "!tex 61 66 0\n"
	  "!tex 70 75 1\n"
	  "!tex 80 86 1\n"
	  "!tex 99 142 1\n"
	  "!tex 148 151 0\n"
	  "!hdr \\usepackage{x}\n"
	  "!hdr \n" },
	{
	  "#+caption: \\(x\\) $y$\n"
	  "\\begin{equation}\n"
	  "x $z$\n"
	  "\\end{equation}\n",
	  "!tex 0 58 1\n" },
	{
	  "$$x^2$$\\begin{x} \\(a\\)\n",   /* the search goes on from 7: \\begin{x} is no match of its own */
	  "!tex 0 7 1\n"
	  "!tex 17 22 0\n" },
	{
	  "#+latex_header:<https://x y>\n"
	  "#+LATEX_HEADER: \\usepackage{a}\n"
	  "#+latex_header: b \n",
	  "!hdr \\usepackage{a}\n"
	  "!hdr b\n" },
	{
	  "a $x\n"
	  "y$ b \\(c\n"
	  "\\) $$d\n"
	  "$$\n",
	  "!tex 2 7 0\n"
	  "!tex 10 16 0\n"
	  "!tex 17 23 1\n" },
	{
	  "=$v$= ~$q$~ [[l][$x$]] *$b$* $1, $a $ b$\n",
	  "!tex 17 20 0\n"
	  "!tex 24 27 0\n" },
};
static void check_texes(void)
{
	for (size_t i = 0; i < sizeof texes / sizeof *texes; i++) {
		char *got = NULL, *w;
		size_t len = 0;
		FILE *o = open_memstream(&got, &len);
		CHECK(o && show(o, texes[i].text, strlen(texes[i].text)) == 0);
		fclose(o);
		w = (w = strstr(got, "\n!")) ? w + 1 : "";   /* after the lines shown */
		if (strcmp(w, texes[i].want)) fprintf(stderr, "tex %zu:\n%s--- Org says:\n%s", i, w, texes[i].want);
		CHECK(!strcmp(w, texes[i].want));
		free(got);
	}
	/* the character after an entity stays, of two bytes too: Org shows
	   "\\alpha" (0 6) and "\\beta{}" (9 16) as one each */
	char *got = NULL;
	size_t len = 0;
	FILE *o = open_memstream(&got, &len);
	CHECK(o && show(o, "\\alpha\u00d7 \\beta{}\u00d7\n", 19) == 0);
	fclose(o);
	CHECK(!strcmp(got, "\u03b1\u00d7 \u03b2\u00d7\n\n"));
	free(got);
}

int main(void)
{
	check_texes();
	for (size_t i = 0; i < sizeof cases / sizeof *cases; i++) {
		char *got = NULL;
		size_t len = 0, n = strlen(cases[i].text);
		FILE *o = open_memstream(&got, &len);
		CHECK(o && dump(o, cases[i].text, n) == 0);
		fclose(o);
		if (strcmp(got, cases[i].want)) fprintf(stderr, "%s:\n%s--- Org says:\n%s", cases[i].name, got, cases[i].want);
		CHECK(!strcmp(got, cases[i].want));
		free(got);
		check_org(cases[i].text, n);
	}
	/* org_open where Emacs's org-open-at-point goes (tools/org_open.el, run
	   on this text): a heading, a footnote and back, a custom id, a radio
	   link, a target inside a subscript, the tags, a link inside verbatim;
	   in a comment, what thing-at-point takes for a URL or an address, a
	   range of dates; in a definition's caption, inside verbatim, the menu;
	   an element named by its last NAME line */
	static const char note[] = "* Lattice :order:\nSee [[*Lattice]] and [fn:1] and [[#cid]] and [[nope]].\n"
		"<<<meet>>> is a meet; *the [[meet]]* x_{[[tgt]]}\n** B\n:PROPERTIES:\n:CUSTOM_ID: cid\n:END:\n"
		"<<tgt>> https://x.org/a [[file:b.org::*X]] =[[tgt]]=\n[fn:1] The definition.\n"
		"# ssh://h/x me@x.org. http://a(b <2026-11-27>---<2026-11-28>\n# <URL:www.x>\n#+CAPTION: x =vvv= y\n[fn:2] d\n"
		"#+NAME: n1\n#+NAME: n2\n| [[n1]] [[n2]] |\n";
	static const struct { size_t at; int kind; size_t to; const char *s; } opens[] = {
		{ 26, ORG_OPEN_GOTO, 0, "" }, { 40, ORG_OPEN_GOTO, 221, "" }, { 53, ORG_OPEN_GOTO, 122, "" },
		{ 66, ORG_OPEN_ERROR, 0, "No match for fuzzy expression: nope" }, { 103, ORG_OPEN_ERROR, 0, "No match for fuzzy expression: meet" },
		{ 116, ORG_OPEN_GOTO, 162, "" }, { 179, ORG_OPEN_LINK, 0, "https //x.org/a" }, { 189, ORG_OPEN_FILE, 0, "b.org::*X" },
		{ 209, ORG_OPEN_OFFER, 0, "" }, { 216, ORG_OPEN_GOTO, 39, "" }, { 12, ORG_OPEN_TAGS, 0, "" }, { 3, ORG_OPEN_OFFER, 0, "" },
		{ 90, ORG_OPEN_GOTO, 73, "" }, { 242, ORG_OPEN_ERROR, 0, "No valid link in \"ssh://h/x\"" },
		{ 252, ORG_OPEN_ERROR, 0, "Garbage after link in \"mailto:me@x.org.\" (\".\")" },
		{ 269, ORG_OPEN_ERROR, 0, "Garbage after link in \"http://a(b\" (\"(b\")" }, { 284, ORG_OPEN_AGENDA, 0, "" },
		{ 302, ORG_OPEN_LINK, 0, "https //www.x" }, { 325, ORG_OPEN_ERROR, 0, "Cannot find reference of footnote \"2\"" },
		{ 327, ORG_OPEN_MENU, 0, "" }, { 369, ORG_OPEN_ERROR, 0, "No match for fuzzy expression: n1" }, { 376, ORG_OPEN_GOTO, 354, "" },
	};
	for (size_t i = 0; i < sizeof opens / sizeof *opens; i++) {
		OrgOpen r;
		CHECK(!org_open(note, sizeof note - 1, opens[i].at, &r) && r.kind == opens[i].kind);
		CHECK(r.kind == ORG_OPEN_GOTO ? r.pos == opens[i].to : r.kind > ORG_OPEN_ERROR || !strcmp(r.s, opens[i].s));
	}
	{   /* a target too long for OrgOpen.s is an error, never cut (a cut one opens another) */
		char l[640] = "https://x.org/";
		OrgOpen r;
		memset(l + 14, 'a', 600);
		CHECK(!org_open(l, 614, 0, &r) && r.kind == ORG_OPEN_ERROR && !strcmp(r.s, "Link too long to open"));
		CHECK(!org_open(l, 500, 0, &r) && r.kind == ORG_OPEN_LINK && strlen(r.s) == 500);
	}
	{   /* a message too long is cut before a character, not inside it */
		char l[560] = "[[";
		OrgOpen r;
		memset(l + 2, 'a', 479), strcpy(l + 481, "\xc3\xa9\xc3\xa9]]");
		CHECK(!org_open(l, strlen(l), 0, &r) && r.kind == ORG_OPEN_ERROR && strlen(r.s) == 510);
	}
	{   /* texts alone, each in a block of its size so ASan sees a read past it; Emacs's answers */
		static const struct { const char *t; size_t at; int kind; size_t to; const char *s; } one[] = {
			{ "# x", 3, ORG_OPEN_ERROR, 0, "No link found" },
			{ "\n\n\n* a\nb\n", 1, ORG_OPEN_ERROR, 0, "No link found" },   /* before the first element */
			{ "* a\nSCHEDULED: <2026-11-22 Sun>\n ", 33, ORG_OPEN_ERROR, 0, "No link found" },   /* the section */
			{ "#+A: [[https://x.org/a][one\n#+B: x\n#+C: two]] y\n", 36, ORG_OPEN_LINK, 0, "https //x.org/a" },   /* lines back */
			{ "#+A: [[https://x.org/a][one\n#+B: x\n#+C: two]] y\n", 5, ORG_OPEN_LINK, 0, "https //x.org/a" },   /* lines on */
			{ "#+A: [[https://x.org/a][one\n#+begin_src c\nint x;\n#+end_src\n#+C: two]] y\n", 60, ORG_OPEN_ERROR, 0, "No link found" },   /* paragraphs fold case */
			{ "#+A: [[https://x.org/a][one\n#+begin_e\n#+C: two]] y\n", 38, ORG_OPEN_LINK, 0, "https //x.org/a" },
			{ "* h\n[[#x]]\n* t\n:CUSTOM_ID: x\n", 5, ORG_OPEN_ERROR, 0, "No match for custom ID: x" },   /* only in a property drawer */
			{ "# x <ab@example.com> y\n", 20, ORG_OPEN_ERROR, 0, "No valid link in \"mailto:<ab@example.com>\"" },   /* an address's > is its own */
			{ "* x\nCLOSED: [2026-11-27 Fri 10:00]\n* COMMENT Hidden\n*[[tgt]] b*\n<URL:[[a\nb]]]\n#+A: [[https://x.org/a][one\n#B: x\n#+C: two]] y", 113, ORG_OPEN_LINK, 0, "https //x.org/a" },   /* a last line with no newline, counted back to the cursor (PR 178 review) */
			{ "* TODO Task\n* \n:PROPERTIES:\n      xCLOSED:  <%%(diary-float t 4 2) x 10:00-11:00> DEADLINE:<%%()]>\n\n:CUSTOM_ID: other\n* [[a][[fn:1]]] [#A]\n:END:\n- [[A b]]\n#+A: [[ttps://x.org/a][one\n#+B: x\n   CLOSED:  <%%()> scheduled:\t[2026-08-04 -2d  Sun]\n   CLOCK: [2026-11-13]--[2345-13-25 -2d .+1d Sun] =>  1:30\n* \n  CLOSED:<0999-11-13 --3w-11:00> DEADLINE: [2345-00-02]\n#+C: two]] y\nhttp://x.org/a_(b) [[(nope)]]and _\nCLOCK: [2026-03-24 123:45 +1d -2d]--[0999-13-08 .+1d 9:00-10:30 9:00>\n* DONE [#A] x\n:PROPERTIES:\n  CLOCK:\t[2345-10-26 9:00 x]y> x\n\n:custom_id: cid\n:END:\n#+begin_comment\n* TODO Task\n:PROPERTIES:\n:custom_id: cid\n:END:\n ", 160, ORG_OPEN_ERROR, 0, "No match for fuzzy expression: ttps://x.org/a" },   /* the margin line of backward-paragraph */
			{ "** [fn:n] :t}ag:x:\nCLOSE\xcc\x81""D: [2026-11-27 Fri 10:00]\n:PROPERTIES:\n:CUSTOM_ID: other\n:END:\n[[Lattice]] _\n<<tgt>>\n* COMMENT Hidden\n[[(nope)]]http://x.org/a_(b) [[#nope]>]\nCLOCK: [2026-11-27 Fri 10:00]--[2026-11-27 Fri 11:00] =>  1:00\n:END:\n* x\n* NEXTLattice\n<2026-11-27 Fri>\n=[[tgt]]= [[Head one]]\n[fn::a *b* [[tgt]]] [[radi]] [fn:n]\n#+begin_verse\n ", 89, ORG_OPEN_ERROR, 0, "No match for fuzzy expression: Lattice" },   /* text glued to a keyword is no title */
			{ "** https://x.org/a :tag:x: \n* head  onex  [fn:m: inline def]\n- [ ]  <<<Order theory>>> +s+\n#+CAPTION[[fn:n]]: order  theory<<<radio>>>\n#+end_comment\n* [[Order\n theory]]\nhttp://a(b [[Tgt]] [[*Lattice]] {{{\n#+name: name\n#+TITLE: [%] <2026-11-27 Fri>\n*b* see [[HT\xc3\xa9""TPS:://x]] $x$ <<<rradio>>>\n\\_ [[Task]] {{{m}}} https://x.org/a\n* head  one\n#+begin_src c\na (ref:ref)\n ", 26, ORG_OPEN_OFFER, 0, "" },   /* a title ends before its tags */
			{ "# <http:\nd\nb\n# >\n[FN:x]\n#+m:", 13, ORG_OPEN_LINK, 0, "http db# " },   /* [FN: separates paragraphs too */
			{ "=[[t]]\xe2\x80\x83""= ", 1, ORG_OPEN_ERROR, 0, "No match for fuzzy expression: t" },   /* an em space before = closes no verbatim */
			{ "# <URL:a@b> y\n", 5, ORG_OPEN_LINK, 0, "mailto a@b" },   /* a bare address */
			{ "# <URL:ssh://h/\"x> y\n", 5, ORG_OPEN_ERROR, 0, "No valid link in \"ssh://h/\\\"x\"" },   /* %S escapes a quote */
			/* what each part of the grammar decides, each answer Org's */
			{ "* [[e]]_*", 7, ORG_OPEN_OFFER, 0, "" }, { "$r $[[t]]$", 4, ORG_OPEN_ERROR, 0, "No link found" }, { "$[fn:1] $ ", 1, ORG_OPEN_GOTO, 1, "" },
			{ "call_f()[[b]]", 8, ORG_OPEN_ERROR, 0, "No link found" }, { "* ::", 2, ORG_OPEN_OFFER, 0, "" }, { "* [[x]]\\\\ :t:", 7, ORG_OPEN_ERROR, 0, "No link found" },
			{ "[[a \nb]]", 0, ORG_OPEN_ERROR, 0, "No match for fuzzy expression: a b" },
			{ "[[\\\\]]\xc3\xa9\xc3\xa9", 0, ORG_OPEN_ERROR, 0, "No match for fuzzy expression: \\" },
			{ "#+<URL:ftp.>", 0, ORG_OPEN_ERROR, 0, "Garbage after link in \"ftp://ftp.\" (\".\")" }, { "#+]:tel:\\", 8, ORG_OPEN_ERROR, 0, "No link found" },
			{ "<<<a b>>> a\nb\n", 10, ORG_OPEN_GOTO, 0, "" }, { "<<<radi>>>radic", 11, ORG_OPEN_ERROR, 0, "No link found" },
			{ ":PROPERTIES:\n:CUSTOM_ID: cid\n:END:\n[[#C]]", 35, ORG_OPEN_ERROR, 0, "No match for custom ID: C" },
			{ "#+begin_verse\n[[x][a\n\nb]]\n#+end_verse", 14, ORG_OPEN_ERROR, 0, "No match for fuzzy expression: x" },
			{ "@@a-b:[[x]]@@\n", 6, ORG_OPEN_ERROR, 0, "No link found" }, { "{{{a_b([[x]])}}}\n", 7, ORG_OPEN_ERROR, 0, "No link found" },
			{ "[[~x]]\n", 0, ORG_OPEN_ERROR, 0, "No match for fuzzy expression: ~x" },
			{ "[[file:///x]]\n", 0, ORG_OPEN_FILE, 0, "/x" }, { "[[file://c:/x]]\n", 0, ORG_OPEN_FILE, 0, "c:/x" },
			{ "# me@.x\n", 2, ORG_OPEN_ERROR, 0, "No link found" }, { "- [@3]=[[x]]= :: d\n", 7, ORG_OPEN_ERROR, 0, "No link found" }, { "* COMMENT=[[x]]=\n", 10, ORG_OPEN_OFFER, 0, "" },
			{ "=<<<a>>>= <<<a>>> a\n", 18, ORG_OPEN_GOTO, 10, "" },
		};
		for (size_t i = 0; i < sizeof one / sizeof *one; i++) {
			size_t n = strlen(one[i].t);
			char *b = malloc(n);
			OrgOpen r;
			CHECK(b);
			memcpy(b, one[i].t, n);
			CHECK(!org_open(b, n, one[i].at, &r) && r.kind == one[i].kind && (r.kind == ORG_OPEN_GOTO ? r.pos == one[i].to : r.kind > ORG_OPEN_ERROR || !strcmp(r.s, one[i].s)));
			free(b);
		}
	}
	size_t k = 1;
	OrgNode *e = org_parse("", 0, &k);
	CHECK(e && k == 0);
	free(e);
	/* an update drops the scan kept from one window to the next: once the
	   begin line is gone, the end line is no block's */
	static const char blk[] = "a\n#+begin_example\nb\n#+end_example\n";
	size_t n = sizeof blk - 1;
	unsigned char f[sizeof blk] = { 0 }, g[sizeof blk] = { 0 };
	Text *t = text_new(blk, n);
	OrgFx *x = t ? orgfx_new(t) : NULL;
	CHECK(x && orgfx_update(x, NULL));
	orgfx_faces(x, 0, n, f);   /* the scan ends at the end line, inside */
	orgfx_edit(x, t, 2, 1, 1);
	CHECK(!text_delete(t, 2, 1) && !text_insert(t, 2, "x", 1) && orgfx_update(x, NULL));
	orgfx_faces(x, 20, n, g + 20);
	memset(f, 0, n);
	orgfx_faces(x, 0, n, f);
	CHECK(!memcmp(f + 20, g + 20, n - 20));
	orgfx_free(x);
	text_free(t);
	Conceal cc[4];   /* and conceal's scan too: x^{2} is raised once no block holds it */
	t = text_new("a\n#+begin_example\nx^{2}\nx^{2}\n#+end_example\n", 44);
	x = t ? orgfx_new(t) : NULL;
	CHECK(x && orgfx_update(x, NULL) && orgfx_conceal(x, 2, cc, 4) == 0);   /* keeps the scan at line 2 */
	orgfx_edit(x, t, 2, 1, 1);
	CHECK(!text_delete(t, 2, 1) && !text_insert(t, 2, "x", 1));
	/* until the update, the state the faces paint (one parse a frame, package
	   4): the block still holds line 3, and the edited line 1 shows as typed */
	CHECK(orgfx_conceal(x, 3, cc, 4) == 0 && orgfx_conceal(x, 1, cc, 4) == 0);
	CHECK(orgfx_update(x, NULL) && orgfx_conceal(x, 3, cc, 4) == 3);
	orgfx_free(x);
	text_free(t);
	/* the same for LaTeX: lines above the edit keep their spans, the edited
	   line has none, spans below move with the text (to_new) */
	OrgTex ot[2];
	t = text_new("x^{2}\nx^{2}\n$x$\n", 16);
	x = t ? orgfx_new(t) : NULL;
	CHECK(x && orgfx_update(x, NULL));
	orgfx_edit(x, t, 6, 0, 2);
	CHECK(!text_insert(t, 6, "cc", 2) && orgfx_conceal(x, 0, cc, 4) == 3 && orgfx_conceal(x, 1, cc, 4) == 0);
	CHECK(orgfx_latex(x, 2, ot, 2) == 1 && ot[0].a == 14 && ot[0].z == 17);
	orgfx_free(x);
	text_free(t);
	t = text_new("\\(a\nb\\)\n", 8);   /* a span the edit touches from a line above: none */
	x = t ? orgfx_new(t) : NULL;
	CHECK(x && orgfx_update(x, NULL));
	orgfx_edit(x, t, 4, 1, 2);
	CHECK(!text_delete(t, 4, 1) && !text_insert(t, 4, "cc", 2) && orgfx_latex(x, 0, ot, 2) == 0);
	CHECK(orgfx_update(x, NULL) && orgfx_latex(x, 0, ot, 2) == 1 && ot[0].z == 8);
	orgfx_free(x);
	text_free(t);
	/* a line starting where the edit's new text ends is touched by it */
	t = text_new("a\nbx^{2}\n", 9);
	x = t ? orgfx_new(t) : NULL;
	CHECK(x && orgfx_update(x, NULL));
	orgfx_edit(x, t, 2, 1, 0);
	CHECK(!text_delete(t, 2, 1) && orgfx_conceal(x, 1, cc, 4) == 0);
	orgfx_free(x);
	text_free(t);
	/* cap bounds what is written: on an environment's line, and in the walk */
	OrgTex *few = malloc(2 * sizeof *few);
	t = text_new("\\begin{x}\n\\end{x}\n$a$ $b$ $c$\n", 30);
	x = t ? orgfx_new(t) : NULL;
	CHECK(few && x && orgfx_update(x, NULL) && orgfx_latex(x, 0, few + 2, 0) == 0 && orgfx_latex(x, 2, few, 2) == 2);
	orgfx_free(x);
	text_free(t);
	free(few);
	/* valid() forgets the paragraph it read once the text changes: a fragment
	   from the line above now holds line 2, whose span is no longer thrown */
	unsigned char f0[24];
	t = text_new("[fn:1] aa\nbb x [fn::\n", 21);
	x = t ? orgfx_new(t) : NULL;
	CHECK(x && orgfx_update(x, NULL));
	orgfx_faces(x, 0, 21, f0);
	CHECK(f0[13] == FACE_MARKUP_LINK_LABEL);
	orgfx_edit(x, t, 7, 5, 5);
	CHECK(!text_delete(t, 7, 5) && !text_insert(t, 7, "$$\n$$", 5) && orgfx_update(x, NULL));
	orgfx_faces(x, 0, 21, f0);
	CHECK(f0[13] != FACE_MARKUP_LINK_LABEL);
	orgfx_free(x);
	text_free(t);
	/* nor takes what it read of a paragraph below (the second definition's,
	   asked first) for the paragraph at line 2 */
	unsigned char f2[38];
	t = text_new("[fn:1] $$\n$$ x [fn::\n[fn:2]\ny\nz [fn::\n", 38);
	x = t ? orgfx_new(t) : NULL;
	CHECK(x && orgfx_update(x, NULL));
	orgfx_faces(x, 28, 38, f2 + 28);
	orgfx_faces(x, 0, 38, f2);
	CHECK(f2[13] != FACE_MARKUP_LINK_LABEL && f2[30] == FACE_MARKUP_LINK_LABEL);
	orgfx_free(x);
	text_free(t);
	/* links and footnotes, each as Org colours it (tools/org_conform.py -f
	   and -s agree on each text): the byte at, and whether its face is */
	static const struct { const char *text; size_t at; unsigned char face; int is; } fx[] = {
		{ "[[a\n#+b]]c: d\n", 0, FACE_MARKUP_LINK_URL, 1 },   /* "]]" ends no separator there */
		{ "[[a][x\n#+b]]c: d\n", 0, FACE_MARKUP_LINK_URL, 1 },   /* nor in a description */
		{ "<id:\nclock: [2345-07-18]\nh>\n", 0, FACE_MARKUP_LINK_URL, 1 },   /* clock: is no clock line to font-lock */
		{ "[fn:1] b\n\\cite{[fn:1]} x\n", 9, FACE_MARKUP_LINK_LABEL, 0 },   /* a LaTeX fragment */
		{ "[fn:1] b\n$\\cite{[fn:1]}$ x\n", 9, FACE_MARKUP_LINK_LABEL, 0 },
		{ "[fn:1] b\n$\\cite{[fn:1]}$x\n", 9, FACE_MARKUP_LINK_LABEL, 1 },   /* no fragment: x after $ */
		{ "[fn:1] b\n\\alpha \\cite{[fn:1]}\n", 9, FACE_MARKUP_LINK_LABEL, 1 },   /* an entity */
		{ "[fn:1] b\nx [fn:2:{\n* h\ny}] z\n", 19, FACE_MARKUP_HEADING_1, 1 },   /* a span stops at a headline */
		{ "[fn:1] b\nx [fn:2:{\n* h\ny}] z\n", 23, FACE_MARKUP_LINK_LABEL, 0 },
		{ "<id:\n#+[:>\n", 0, FACE_MARKUP_LINK_URL, 0 },   /* #+[: is a keyword: \S-+ backtracks to [ */
		{ "* COMMENTx\n", 5, FACE_MARKUP_HEADING_1, 1 },   /* COMMENT then a word is no comment */
		{ "[fn:1]\n# [fn::\n", 6, FACE_MARKUP_LINK_LABEL, 0 },   /* a comment line ends a definition's span */
		{ "[fn:1] $$\n$$ x [fn::\n", 13, FACE_MARKUP_LINK_LABEL, 0 },   /* inside a fragment from the line above */
	};
	for (size_t i = 0; i < sizeof fx / sizeof *fx; i++) {
		unsigned char f1[64];
		size_t n1 = strlen(fx[i].text);
		t = text_new(fx[i].text, n1);
		x = t ? orgfx_new(t) : NULL;
		CHECK(x && orgfx_update(x, NULL));
		orgfx_faces(x, 0, n1, f1);
		CHECK((f1[fx[i].at] == fx[i].face) == fx[i].is);
		orgfx_free(x);
		text_free(t);
	}
	t = text_new("[fn:1] a\nx^{2}[[a]][fn:2:b]\n", 28);   /* a link ending at a reference holds none */
	x = t ? orgfx_new(t) : NULL;
	Conceal c5[5];
	CHECK(x && orgfx_update(x, NULL) && orgfx_conceal(x, 1, c5, 5) == 5 && c5[1].a == 3 && !strcmp(c5[1].s, "²"));
	orgfx_free(x);
	text_free(t);
	/* a script from the line above holds x^{}; a headline under an
	   unclosed block shows its stars (Org: a block needs its end) */
	static const char *const sh[] = { "x_{\nx^{}}\n", "#+begin_src *e\n** \n" };
	for (size_t i = 0; i < 2; i++) {
		t = text_new(sh[i], strlen(sh[i]));
		x = t ? orgfx_new(t) : NULL;
		CHECK(x && orgfx_update(x, NULL) && orgfx_conceal(x, 1, c5, 5) == 0);
		orgfx_free(x);
		text_free(t);
	}
	t = text_new("x_{a^{c}\n}\n", 11);   /* a script's braces over one newline hold the ^{c} (Org leaves it as typed) */
	x = t ? orgfx_new(t) : NULL;
	CHECK(x && orgfx_update(x, NULL) && orgfx_conceal(x, 0, c5, 5) == 0);
	orgfx_free(x);
	text_free(t);
	{   /* the walk's checkpoints after an edit above them: x^{2} sits in the block it makes */
		static char cp[9000 * 2 + 32];
		for (size_t i = 0; i < 9000; i++) memcpy(cp + 2 * i, "a\n", 2);
		memcpy(cp + 18000, "x^{2}\n#+end_example\n", 20);
		t = text_new(cp, 18020);
		x = t ? orgfx_new(t) : NULL;
		CHECK(x && orgfx_update(x, NULL) && orgfx_conceal(x, 9000, cc, 4) == 3);
		orgfx_edit(x, t, 0, 0, 16);
		CHECK(!text_insert(t, 0, "#+begin_example\n", 16) && orgfx_update(x, NULL) && orgfx_conceal(x, 9001, cc, 4) == 0);
		orgfx_free(x);
		text_free(t);
	}
	{   /* an inline footnote that failed to close is asked again once its ] is typed */
		unsigned char ff[10];
		t = text_new("x [fn::a\n", 9);
		x = t ? orgfx_new(t) : NULL;
		CHECK(x && orgfx_update(x, NULL) && (orgfx_faces(x, 0, 9, ff), ff[2] != FACE_MARKUP_LINK_LABEL));
		orgfx_edit(x, t, 8, 0, 1);
		CHECK(!text_insert(t, 8, "]", 1) && orgfx_update(x, NULL) && (orgfx_faces(x, 0, 10, ff), ff[2] == FACE_MARKUP_LINK_LABEL));
		orgfx_free(x);
		text_free(t);
	}
	for (size_t i = 0; i < sizeof todos / sizeof *todos; i++) {
		static char b[1024];
		char *got = NULL;
		size_t len = 0, m = strlen(todos[i].text);
		memcpy(b, todos[i].text, m);
		FILE *o = open_memstream(&got, &len);
		CHECK(o && steps(o, b, m, sizeof b, todos[i].pos, todos[i].dirs) >= 0);
		fclose(o);
		if (strcmp(got, todos[i].want)) fprintf(stderr, "todo %zu:\n%s--- Org says:\n%s", i, got, todos[i].want);
		CHECK(!strcmp(got, todos[i].want));
		free(got);
	}
	/* the frame gate on one 64 KB line asked in the core's 256-byte pieces,
	   against the line of plain words asked whole: each line coloured
	   once (not once a piece), and no date or diary sexp scan to the
	   line's end from every opener; then what the line shows, with no scan
	   to the line's end from every emphasis marker, rule check or script;
	   each reference's link and macro search goes on along the line, not
	   from its start; under a definition, valid() asked once a line, and
	   its span put once.  Measured under the sanitizers, 40 runs, half
	   beside 4 busy loops: at most 8.9 times the plain line asked whole
	   (a[fn:1]); each plant aimed at it at least 29 times on one unit
	   (its span put whole again; 30 runs, 3 tries) */
	static const char *const units[] = { "word ", "<2026-01-01 x ", "<%%(x) ", "*a /b ", "=a ", "+-", "x^{a} \\alpha ", "x^{é} ",
		"a[fn:1] ", "a [fn::b c] ", "a [fn:: (", "[[a][b]] ", "http://b.c ", "<http:b c> ", "[[a][b ", "<http:b ",
		"a \\cite{[fn:1]} ", "a [[b][[fn:1]]] " };
	static char line[sizeof units / sizeof *units][65536];
	size_t lm[sizeof units / sizeof *units];
	for (size_t i = 0; i < sizeof units / sizeof *units; i++) {
		size_t m = 9, ul = strlen(units[i]);   /* under a definition, so references throw its span */
		memcpy(line[i], "[fn:1] d\n", m);
		while (m + ul < sizeof *line) memcpy(line[i] + m, units[i], ul), m += ul;
		if (*units[i] == '=') line[i][m - 1] = '=';   /* every marker's closer at the end */
		line[i][m++] = '\n';
		lm[i] = m;
		size_t c = i == 4 || i == 6 || i == 11 || i == 17 ? 64 : 0;
		double a = 1e9, b = 1e9;
		for (int r = 0; r < 5; r++) a = least(a, colour_line(line[i], m, 256, c)), b = least(b, colour_line(line[0], lm[0], lm[0], 0));
		CHECK(a < 16 * b);
	}
	/* the plain line against its first sixteenth: what slows the plain line
	   too cancels above, so this sees a scan to the line's end from every
	   byte (PR 143's review).  40 runs as above: 13.3 to 16.4 times; that
	   plant 71 to 116 */
	double a = 1e9, b = 1e9;
	for (int r = 0; r < 5; r++) a = least(a, colour_line(line[0], lm[0], lm[0], 0)), b = least(b, colour_line(line[0], lm[0] / 16, lm[0] / 16, 0));
	CHECK(a < 32 * b);
	/* the frame gate on many lines, against as many lines of x: the last
	   50 lines of a paragraph without a headline, shown one after another
	   and then coloured, take one walk from the top of the text, and a
	   link search that failed is not done again on every line; an inline
	   footnote that never closes, on the first line, then the first 50
	   lines shown (typing it: the walk, the colours and the conceal each
	   ask it), and a paragraph of them.  Each entry's bound sits between
	   the most it took and the least a plant aimed at it took, in times
	   the lines of x, under the sanitizers: 40 runs, half beside 4 busy
	   loops (plants 103, 118, 133), or 30 runs with 3 tries (117), or
	   PR 127's 2 runs (2567 and more) */
	static const struct { const char *ln; size_t n, shown; double bound; const char *end, *top; } gate[] = {
		{ "a *b* x^{2}\n", 100000, 5, 2, "", "" },   /* 1.07; the text of the checkpoint check, whose plants walk plain lines too */
		{ "[fn:1] [[a][b]] *b* x^{2}\n", 100000, 7, 2.7, "", "" },   /* 1.68; 4.38 */
		/* openers that never close, then one closer at the end, past the blank lines */
		{ "<http:a\n", 20000, 0, 20, "", "" }, { "[[a][x\n", 20000, 0, 20, "", "" },   /* 5.67, 2.83; 2567, 5937 */
		{ "<http:a\n\n", 50000, 0, 3.2, "a>", "" }, { "[[a][x\n\n", 50000, 0, 8, "]]", "" },   /* 1.93, 2.41; 5.41, 30.6 */
		{ "a *b* x^{2}\n", 100000, 5, 40, "", "x [fn::a xx" }, { "x [fn::a\n", 20000, 0, 20, "", "" },   /* 22.2, 6.45; 65.7, 2159 */
	};
	for (size_t k = 0; k < sizeof gate / sizeof *gate; k++) {
		static char many[100000 * 26], plain[sizeof many];
		static unsigned char fc[50 * 256], fp[sizeof fc];
		size_t m = 0, w = strlen(gate[k].ln), n = gate[k].n, l0 = *gate[k].top ? 0 : n - 50;   /* the lines shown */
		while (m < n * w) memcpy(many + m, gate[k].ln, w), m += w;
		memcpy(many + m - strlen(gate[k].end), gate[k].end, strlen(gate[k].end));
		memcpy(many, gate[k].top, strlen(gate[k].top));
		for (size_t i = 0; i < m; i++) plain[i] = (i + 1) % w ? 'x' : '\n';
		double a = 1e9, b = 1e9;
		for (int r = 0; r < 5; r++) a = least(a, frame(many, m, l0, w, gate[k].shown, *gate[k].top, fc)), b = least(b, frame(plain, m, l0, w, 0, 0, fp));
		CHECK(a < gate[k].bound * b);
		CHECK(k != 1 || (fc[0] == FACE_MARKUP_LINK_LABEL && fc[7] == FACE_MARKUP_LINK_URL));
		if (k) continue;
		/* checkpoints: lines shown going up the text after one walk start
		   at the checkpoint below each, not at the top; four of them cost
		   less than half the walk (PR 127's review, 1,500 runs each, idle
		   and under load: at most 0.21 of it; without checkpoints, as they
		   walk 2.0 texts, at least 1.09) */
		t = text_new(many, m);
		x = t ? orgfx_new(t) : NULL;
		CHECK(x && orgfx_update(x, NULL));
		Conceal c[64];
		double u0 = cpu_ms();
		orgfx_conceal(x, n - 1, c, 64);
		double u1 = cpu_ms();
		for (size_t j = 4; j > 0; j--) orgfx_conceal(x, n / 5 * j, c, 64);
		CHECK(2 * (cpu_ms() - u1) < u1 - u0);
		orgfx_free(x);
		text_free(t);
	}
	/* every emphasis match on a line counts, not the first 64: Org leaves
	   the script inside the 66th as typed (PR 108's review, emph65.org) */
	{
		static char e65[65 * 4 + 8];
		static Conceal c[256];
		for (int i = 0; i < 65; i++) memcpy(e65 + 4 * i, "*a* ", 4);
		memcpy(e65 + 260, "=x^{2}=", 7);
		t = text_new(e65, 267);
		x = t ? orgfx_new(t) : NULL;
		CHECK(x && orgfx_update(x, NULL) && orgfx_conceal(x, 0, c, 256) == 132);
		orgfx_free(x);
		text_free(t);
	}
	/* a script takes all its spans or none: with room for two, x^{2}
	   stays as typed beside \leq's one */
	Conceal two[2];
	t = text_new("x^{2} \\leq\nb \\leq c", 19);
	x = t ? orgfx_new(t) : NULL;
	CHECK(x && orgfx_update(x, NULL) && orgfx_conceal(x, 0, two, 2) == 1 && two[0].a == 6 && !strcmp(two[0].s, "≤"));
	/* columns of the line, not offsets in the text (syntax.h) */
	CHECK(orgfx_conceal(x, 1, two, 2) == 1 && two[0].a == 2 && two[0].z == 6);
	orgfx_free(x);
	text_free(t);
	/* org-at-timestamp-p 'agenda on a stamp ending the text: Org takes the
	   last element there (PR 203 review), as with a newline after it */
	CHECK(org_agenda_ts("* WAIT a\n<2025-11-08 Sat +3d>", 29, 9, 29) == 1);
	CHECK(org_agenda_ts("* WAIT a\n<2025-11-08 Sat +3d>\n", 30, 9, 29) == 1);
	{   /* priv.h's readers for the agenda, on a text of their own */
		size_t z;
		CHECK(org_bk_head("* a\nb\n", 6, 5) == 0 && org_bk_head("a\n* b", 5, 1) == ORG_NONE);
		CHECK(org_tags("* a :x:", 7, 2, 7, &z) == 4 && z == 7);
		CHECK(org_prio("[#A] b", 6, 0, 6, 0, &z) == 'A' && z == 4);
	}
	printf("test_org: %zu texts and %zu TODO and structure steps agree with Org\n", sizeof cases / sizeof *cases, sizeof todos / sizeof *todos);
	return 0;
}
