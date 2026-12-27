/* Org (package 16, src/org/): the parser.  Org's own parser, org-element
   (Org 9.8.7 in Emacs 31.1), is the reference: org_parse gives the elements
   that org-element-parse-buffer gives at granularity element, with the same
   positions (bytes from 0 here, characters from 1 there).  Objects inside
   paragraphs (markup, links, timestamps) are not parsed yet.  Build B won
   the A/B comparison (2026-11-17). */
#ifndef ORG_H
#define ORG_H
#include <stddef.h>
#include "str.h"
#include "text.h"
#include "syntax.h"

/* org-element-all-elements without inlinetask (org-inlinetask is not loaded
   by default, so 15 stars make a headline) */
enum {
	ORG_HEADLINE, ORG_SECTION, ORG_PLANNING, ORG_PROPERTY_DRAWER, ORG_NODE_PROPERTY,
	ORG_DRAWER, ORG_CLOCK, ORG_COMMENT, ORG_KEYWORD, ORG_BABEL_CALL, ORG_PARAGRAPH,
	ORG_PLAIN_LIST, ORG_ITEM, ORG_TABLE, ORG_TABLE_ROW, ORG_SRC_BLOCK,
	ORG_EXAMPLE_BLOCK, ORG_EXPORT_BLOCK, ORG_COMMENT_BLOCK, ORG_VERSE_BLOCK,
	ORG_QUOTE_BLOCK, ORG_CENTER_BLOCK, ORG_SPECIAL_BLOCK, ORG_DYNAMIC_BLOCK,
	ORG_LATEX_ENVIRONMENT, ORG_FIXED_WIDTH, ORG_HORIZONTAL_RULE,
	ORG_FOOTNOTE_DEFINITION, ORG_DIARY_SEXP, ORG_TYPES
};
#define ORG_NONE ((size_t)-1)

/* org-element's :begin, :post-affiliated, :contents-begin, :contents-end
   and :end; cbeg and cend are ORG_NONE when it has none. */
typedef struct {
	size_t begin, aff, cbeg, cend, end;
	size_t parent;   /* index of the enclosing node, ORG_NONE at the top */
	int type;
} OrgNode;

/* The elements of s[0, n) in document order (a node before its children),
   *count of them, in an array to free(); NULL when out of memory.
   A subtree (a headline's begin to its end) parses alone to the same nodes,
   shifted, unless one of them ends past it (only a babel call can: its
   brackets are matched to the end of the text, as Org does). */
OrgNode *org_parse(const char *s, size_t n, size_t *count);
/* After an edit replaced del bytes at pos by ins bytes, making s[0, n):
   updates *e and *count (from org_parse or org_edit, for the text before)
   to what org_parse(s, n) gives, reparsing only the top-level subtrees the
   edit touched.  0 ok; -1 out of memory, *e then freed and NULL. */
int org_edit(OrgNode **e, size_t *count, const char *s, size_t n, size_t pos, size_t del, size_t ins);

/* The keywords of org-todo-keywords, done ones from org_done on; NULL ends. */
extern const char *const org_todo[];
enum { org_done = 3 };

/* A headline's title fields, as org-element--headline-parse-title reads the
   line at begin: level (stars), todo (index in org_todo or -1), pri (Org's
   priority value or -1), commented (COMMENT), the title [ta, tz) trimmed
   (:raw-value) and the tags [ga, gz) between their outer colons (ga == gz
   when there are none). */
typedef struct { int level, todo, pri, commented; size_t ta, tz, ga, gz; } OrgHead;
void org_head(const char *s, size_t n, size_t begin, OrgHead *h);

/* A timestamp as org-element-timestamp-parser reads it: [begin, end) with
   the blanks after it; type 'a' active, 'A' active-range, 'i' inactive,
   'I' inactive-range, 'd' diary; range 0, 'd' daterange, 't' timerange;
   the start and end fields -1 when Org has nil; rep 0, '+' cumulate, '#'
   catch-up (++), '.' restart (.+); warn 0, 'a' all (-), 'f' first (--);
   units h d w m y. */
typedef struct {
	size_t begin, end;
	char type, range, rep, rep_unit, rep_dl_unit, warn, warn_unit;
	int y, m, d, h, min, y2, m2, d2, h2, min2, rep_n, rep_dl_n, warn_n;
} OrgTs;
/* The timestamp at p, read as in a paragraph or clock line
   (case-fold-search on); 0 when there is none. */
int org_ts(const char *s, size_t n, size_t p, OrgTs *t);
/* A planning node's CLOSED, DEADLINE and SCHEDULED in t[0], t[1], t[2], as
   org-element-planning-parser reads them; returns which (bits 1, 2, 4). */
int org_planning(const char *s, size_t n, const OrgNode *e, OrgTs t[3]);
/* A clock node's :value in *t (returns 0 when it has none) and its
   :duration [dur[0], dur[1]), empty while the clock runs. */
int org_clock(const char *s, size_t n, const OrgNode *e, OrgTs *t, size_t dur[2]);

/* Org's colours for the syntax module (package 12), shaped as tsql.h: the
   faces (grid.h) that Org's own font-lock gives a whole buffer
   (org-set-font-lock-defaults); the objects inside paragraphs (links,
   emphasis, footnotes) are not coloured yet. */
typedef struct OrgFx OrgFx;
OrgFx *orgfx_new(const Text *t);
void   orgfx_free(OrgFx *f);
/* Called before every change, while t is still the old text: at pos, ndel
   bytes become nins. */
void   orgfx_edit(OrgFx *f, const Text *t, size_t pos, size_t ndel, size_t nins);
/* Deferred work, after a frame: reads the changed bytes and reparses the
   subtrees they touch (org_edit, one step: stop is not asked).  0 nothing
   changed, 1 colours changed. */
int    orgfx_update(OrgFx *f, int (*stop)(void));
/* One face per byte of [a, z) into face, cleared by the caller; no
   allocation.  Before an update, the bytes an edit did not touch keep the
   colours they had. */
void   orgfx_faces(OrgFx *f, size_t a, size_t z, unsigned char *face);
/* the fold level of line, as nvim-orgmode's foldexpr: the stars of the
   headline whose subtree holds it (org-current-level), 0 before the first;
   *start is 1 on the headline itself.  It sees edits made since the last
   update (it updates first). */
int    orgfx_foldexpr(OrgFx *f, size_t line, int *start);
/* syntax_conceal for an Org buffer, from Emacs Org's own org-entities and
   its sub/superscript and emphasis regexps */
size_t orgfx_conceal(OrgFx *f, size_t line, Conceal *out, size_t cap);
/* org-todo 'right (dir 1) or 'left (dir -1) on the entry holding pos,
   with Davy's keywords and logging (kitty-org.el): blocking by children
   and ORDERED, COMMENT, CLOSED, repeaters, LAST_REPEAT, the LOGBOOK note.
   now is local minutes since 1970.  The new text is s with [*a, *b)
   replaced by the *len bytes returned (valid until the next call);
   *a == *b and *len == 0 when nothing changes; NULL when out of memory. */
const char *org_todo_step(const char *s, size_t n, size_t pos, int dir, long now, size_t *a, size_t *b, size_t *len);
/* Org's structure commands at pos, as kitty-org.el's keys run them: cmd
   '<' and '>' org-do-promote and org-do-demote (<< and >> on a heading
   line), 'K' and 'J' org-move-subtree-up and -down (SPC o K, SPC o J), 'P'
   and 'p' org-priority-up and -down (ciR, cir), and the motions '}' '{'
   (org-next- and org-previous-visible-heading), ']' '[' (org-forward- and
   org-backward-heading-same-level) and 'u' (outline-up-heading, g{); 'h'
   org-insert-heading-respect-content (SPC o i h), 't' and 'T'
   org-insert-todo-heading-respect-content and org-insert-todo-heading
   (SPC o i t, SPC o i T), '*' org-toggle-heading (SPC o *) and 'M'
   org-meta-return (SPC RET), both a new item on a list item, and 'x'
   org-toggle-checkbox (C-SPC); 'M' in a table gives the error "table"
   (no table editing) and '*' on an item "list" (org-list-to-subtree is
   Org's exporter).  The
   new text is s with [e->a, e->b) replaced by the e->len bytes at e->r
   (valid until the next call), e->cur the cursor in it; e->err Org's
   error, the text and e->cur (pos) then unchanged.  0 done; 1 not Org's (<< off a heading
   is Vim's); -1 out of memory. */
typedef struct { size_t a, b, len, cur; const char *r, *err; } OrgEdit;
int org_struct(const char *s, size_t n, size_t pos, int cmd, OrgEdit *e);
/* The source block at pos as org-babel-get-src-block-info (Org 9.8.7) reads
   it: [begin, end) from its first affiliated keyword to its #+end_src
   line's end; its language; its body, less the commas
   that escape a * or #+ at a line's start (its indentation kept, unlike
   Org's); its header arguments as ":key\0value\0", the last of a key
   being the one that counts: those of #+PROPERTY: header-args lines, of the
   header-args properties of the headlines around it, then its own.  A
   value's Lisp and :var are not evaluated, #+SETUPFILE is not read.  body
   and args grow and are the caller's to free.  1 ok, 0 no source block
   there or one whose language is longer than lang holds, -1 out of memory.
   Thread 0's, as the two below, agreed 2026-12-27. */
typedef struct { size_t begin, end; char lang[16]; Str body, args; } OrgSrc;
int org_src(const char *s, size_t n, size_t pos, OrgSrc *b);
/* org-babel-insert-result with :results replace: the edit (OrgEdit's a, b,
   r, len) that puts the lines r[0, rn), Org already (org_table's, or ": "
   lines), in the #+RESULTS: of the source block at pos: its named ones
   wherever they are, else those right after it, else new ones there.  0 ok,
   1 no source block there, -1 out of memory. */
int org_result(const char *s, size_t n, size_t pos, const char *r, size_t rn, OrgEdit *e);
/* The lines s[0, n), cells between tabs, the first the names, as an Org
   table at o's end, laid out as org-table-align does (a column of numbers
   to the right); a | in a cell is \vert{}.  The one aligner of Org tables:
   Tab in a table uses it once it is built.  0 ok, -1 out of memory. */
int org_table(Str *o, const char *s, size_t n);
/* What org-open-at-point (Org 9.8.7) does at pos (a byte of s, at a
   character's start), with Davy's settings (kitty-org.el: SPC o o, and RET
   on a link): kind ORG_OPEN_GOTO moves the cursor to o->pos (pos itself
   when Org does nothing); ORG_OPEN_FILE opens the file o->s (with its
   ::search); ORG_OPEN_LINK opens o->s, "TYPE PATH" (https, mailto, id, ...);
   ORG_OPEN_ERROR shows the message o->s; the rest name what Org opens
   instead: a menu of the entry's links (OFFER), the agenda at a date
   (AGENDA), the tags' agenda (TAGS), a source block's result (RESULT), a
   citation (CITE), a new footnote (NEW), the footnote menu (MENU).  A
   target over 511 bytes is ORG_OPEN_ERROR, never cut.  0 ok, -1 out of
   memory. */
enum { ORG_OPEN_GOTO, ORG_OPEN_FILE, ORG_OPEN_LINK, ORG_OPEN_ERROR, ORG_OPEN_OFFER, ORG_OPEN_AGENDA,
       ORG_OPEN_TAGS, ORG_OPEN_RESULT, ORG_OPEN_CITE, ORG_OPEN_NEW, ORG_OPEN_MENU };
typedef struct { int kind; size_t pos; char s[512]; } OrgOpen;
int org_open(const char *s, size_t n, size_t pos, OrgOpen *o);
#endif
