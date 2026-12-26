/* Package 17's inside: magit's sections (magit-section.el) over lines of
   text, and the parsers that turn git's output into them.  No processes and
   no editor here, so the tests and the fuzzer drive it directly. */
#ifndef GIT_SEC_H
#define GIT_SEC_H
#include <stddef.h>
#include "str.h"   /* (package 17's, agreed by thread 0) */

/* Section types, magit's names */
enum {
	T_STATUS, T_HEADERS, T_UNTRACKED, T_UNSTAGED, T_STAGED, T_STASHES,
	T_UNPUSHED, T_UNPULLED, T_RECENT, T_FILE, T_HUNK, T_COMMIT, T_STASH,
	T_INFO, T_LOG, T_DIFF, T_MERGING, T_CHANGES,
	T_THREAD,                  /* pr.c's: comments on a line, a file or the whole pull request */
	T_PREVIEW, T_ITEM, T_GROUP, T_PAGE   /* forge.h's: the preview, a line's item, a heading; T_PAGE + S_* a screen */
};

typedef struct {
	int type, parent;          /* parent: index in View.sec, -1 for the root */
	int after;                 /* index after this section's subtree */
	size_t start, end;         /* its lines [start, end); start is the heading */
	size_t value;              /* offset of its NUL-terminated value in pool; 0 none */
	size_t aux;                /* file: its diff header; hunk: file status letter etc. */
	int hidden;
} Sec;

/* One line: [off, off + len) of pool; sec is the innermost section.  In
   the status's one list, a diff line's src is the line it shows (its line
   in the view build_changes read, + 1; 0 none) and wl the work tree's line
   (from 1) it is on or just before, for visiting it.  face: where in pool
   its faces are, a byte each, if sec_linef gave them (else 0); bg: its
   backgrounds, if sec_bg did, a byte each and one for the line break */
typedef struct { size_t off, len; int sec; size_t src, wl, face, bg; } Line;

/* Remembered visibility (magit-section-visibility-cache): idents, each
   ending in "\x1e" plus '0' shown or '1' hidden. */
typedef struct { Str s; } Cache;

typedef struct {
	Str pool;                  /* starts with one NUL, so value 0 is "none" */
	Line *ln; size_t nln, cln;
	Sec *sec; int nsec; size_t csec;
	int open[8], nopen;        /* sections being built */
	Cache *cache;
	/* what is shown: visible lines, their text and a FACE_* per byte of it
	   (magit's faces), rebuilt by sec_render */
	size_t *vis; size_t nvis, cvis;
	Str text, face;
	Str bg;                    /* a background per byte of text; empty when no line has one */
} View;


void view_clear(View *v);      /* keeps the cache */
void view_free(View *v);
/* Builder, as magit-insert-section: open a section (its hidden default
   unless the cache says otherwise), add lines, close it. */
int  sec_open(View *v, int type, const char *value, size_t vlen, int hide);
int  sec_line(View *v, const char *s, size_t n);
int  sec_linef(View *v, const char *s, const char *face, size_t n);   /* its faces with it */
int  sec_bg(View *v, const char *bg);   /* the last line's backgrounds, one a byte and one for the line break */
void sec_close(View *v);
const char *sec_value(const View *v, int i);
/* a hunk heading "@@ -a,b +c,d @@" (b, d 1 when left out) */
void sec_counts(const char *s, long *a, long *b, long *c, long *d);
/* magit-section-ident as a string: "type value" pairs up to the root */
int  sec_up(const View *v, int i, int type);   /* the section of type that holds i, or i itself; -1 none */
int  sec_grow(void **p, size_t *cap, size_t need, size_t size);   /* room for need of size bytes; -1 out of memory */
int  sec_ident(const View *v, int i, Str *out);
int  sec_cache_set(View *v, int i);
/* Shown lines: text holds them joined by '\n' (each ends in '\n'), a hidden
   section's heading followed by "…" when it has a body; face colours them:
   a top-level heading as magit-section-heading, a hunk's heading as
   magit-diff-hunk-heading, added and removed lines, the one list's marks. */
int  sec_render(View *v);
int  sec_at(const View *v, size_t line);  /* innermost section of a line */
int  sec_has_body(const View *v, int i);
/* The visible line showing line l, or the nearest visible one before it */
size_t sec_vis_of(const View *v, size_t l);

/* Parsers.  Each appends sections to v; the text is git's output. */
typedef struct {
	char *head;                /* branch name, NULL when detached */
	char *oid;                 /* HEAD's commit, "(initial)" before the first */
	char *upstream;            /* NULL without one */
	long ahead, behind;
	int ab;                    /* ahead and behind are known */
	Str untracked;             /* paths, each ending in NUL */
	int nuntracked;
	Str conflicts;             /* "XY path" of unmerged entries, each ending in NUL */
} Branch;
/* git status --porcelain=v2 -z --branch into b.  The other entries are not
   needed: the diffs say what changed. */
int  parse_status(const char *s, size_t n, Branch *b);
void branch_free(Branch *b);
/* magit-insert-untracked-files */
int  build_untracked(View *v, const Branch *b);
/* magit-insert-child-count: a heading ending in ':' gets " (N)" instead */
int  sec_child_count(View *v, int i);
/* git diff and git diff --cached (--no-prefix), washed as
   magit-diff-wash-diffs: a section per file (hidden by default in the
   status buffer, as magit's), a hunk section per hunk.  Returns how many
   files, -1 out of memory. */
int  parse_diff(View *v, const char *s, size_t n, int file_hidden, const Branch *b);
/* a diff line's sign ('+', '-', ' ', '\\'), past the one list's mark */
char sec_sign(const View *v, size_t l);
/* the top-level section of type (under the root), -1 none */
int  sec_top(const View *v, int type);
/* the file section for path under section t (-1: none), or -1 */
int  sec_file(const View *v, int t, const char *path);
/* The one list of changes (Davy, 2026-12-11: every change once, its
   staged state on each line): a T_CHANGES section holding a file section
   per path of src's T_UNSTAGED and T_STAGED sections (src as parse_diff
   left them) and of b's untracked files, in path order.  A file's hunks are
   the two diffs composed in the index's lines: one hunk per run of index
   lines either diff shows, each changed line once, a staged one marked
   "✓".  A line staged and then changed again shows both: its staged
   version and its change.  0, -1 out of memory. */
int  build_changes(View *v, const View *src, const Branch *b, const Str *status);
int  sec_xy(const Str *status, const char *path, char *x, char *y, char *orig, size_t norig);
/* git log --format=%m%x1f%h%x1f%D%x1f%s, one commit per line: commit
   sections whose mark is m (0 any); refs as magit-log-format-refs-labels
   shows them given the branch. */
int  parse_log(View *v, const char *s, size_t n, int m, const Branch *b);
/* the subject of the commit decorated with ref (e.g. "refs/remotes/origin/main"),
   or of the first commit when ref is NULL; into out */
int  log_subject(const char *s, size_t n, const char *ref, Str *out);
/* git log --graph --format=%h%x1f%D%x1f%aN%x1f%at%x1f%s: one commit
   section per line, "hash graph refs subject" in width - 30 columns, then
   magit's margin (author in 18 columns, the age at time now) */
/* columns of UTF-8 text (code points), and the first bytes that fill at most w */
size_t sec_cols(const char *s, size_t n);
size_t sec_fit(const char *s, size_t n, size_t w);
int  sec_age(long now, long at, Str *out);   /* magit--age, padded for its margin */
int  parse_logbuf(View *v, const char *s, size_t n, const Branch *b, int width, long now);
/* git diff -p --stat (or show): the stat as one section headed by its
   summary, then the files, shown (magit-diff-mode) */
int  parse_diffbuf(View *v, const char *s, size_t n, const Branch *b);
int  parse_revbuf(View *v, const char *s, size_t n, const Branch *b);
int  parse_stashbuf(View *v, const char *s, size_t n, const Branch *b);
#endif
