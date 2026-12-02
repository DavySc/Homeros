/* What org.c shares with the other files of package 16 (agenda.c), so a
   mechanism has one copy; not for other packages, which code against org.h. */
#ifndef ORG_PRIV_H
#define ORG_PRIV_H
#include <stddef.h>

/* is c in a class.h table (sorted, disjoint ranges)? */
int org_class(const unsigned (*t)[2], size_t k, unsigned c);
#define IN(t, c) org_class(t, sizeof t / sizeof *t, c)
int org_up(int c);   /* ASCII upcase, as case-fold-search compares */
size_t org_bol(const char *s, size_t p);   /* the start of p's line */
/* org-entry-get on the headline at h, without inheritance, from its
   property drawer (the last line naming it, any case): the value's
   [*a, *z), trimmed; 0 when it has none */
int org_prop(const char *s, size_t n, size_t h, const char *name, size_t *a, size_t *z);
/* org.c's readers on any text s (they set its S and N): re-search-backward
   "^\*+ " from p (the match ends by p), ORG_NONE when none; the tags
   ending the line [q, e), as tags() (their first colon, *z after the
   last; ORG_NONE when none); the priority cookie at x before e, as prio()
   (its value, *end after it; -1 when none) */
size_t org_bk_head(const char *s, size_t n, size_t p);
size_t org_tags(const char *s, size_t n, size_t q, size_t e, size_t *z);
int org_prio(const char *s, size_t n, size_t x, size_t e, int fold, size_t *end);
/* org-at-timestamp-p 'agenda in the stamp starting at a,
   q the match's end (past a range's first stamp): a planning or property
   line, or a timestamp object */
int org_agenda_ts(const char *s, size_t n, size_t a, size_t q);
#endif
