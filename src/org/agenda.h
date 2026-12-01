/* Until thread 0 moves it into include/org.h (requested): the agenda's
   interface. */
#ifndef ORG_AGENDA_H
#define ORG_AGENDA_H
#include <stddef.h>
/* The agenda (src/org/agenda.c), as Org's org-agenda with Davy's settings
   (kitty-org.el): f[0, nf) are the agenda files, name the path (its file
   name without .org is the category when the file sets none); key 'a' the
   week agenda holding day (days since 1970), 'd' that day, 't' the TODO
   list, 'm' the headlines that match (Org's match syntax), 'M' the TODO
   ones; now is local minutes since 1970.  The text, *len bytes, and for
   each of its *lines lines where RET goes (Org's org-marker: file index
   and byte, file -1 for none), valid until the next call; NULL when out
   of memory or when Org signals an error. */
typedef struct { const char *name, *s; size_t n; } OrgFile;
typedef struct { int file; size_t pos; } OrgAt;
const char *org_agenda(const OrgFile *f, int nf, int key, const char *match, long day, long now, size_t *len, const OrgAt **at, size_t *lines);
#endif
