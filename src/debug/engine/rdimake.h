/* Writing an RDI file (rdi.h) from what a converter reads: the shared half of conv.c (PDB) and dwconv.c
   (DWARF), as RAD's rdi_make is of its converters. A converter fills Out's tables, then rm_end lays them out. */
#ifndef DBG_RDIMAKE_H
#define DBG_RDIMAKE_H
#include "rdi.h"
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

typedef struct { uint8_t *p; uint64_t n, cap; } Buf;
#define COUNT(buf, T) ((uint32_t)((buf).n / sizeof(T)))
#define LAST(buf, T) ((T *)((buf).p + (buf).n) - 1)
void *rm_add(Buf *b, uint64_t n);   /* n more zeroed bytes */

/* Everything that is sorted is a record of four numbers compared in order */
void rm_rec(Buf *b, uint64_t k0, uint64_t k1, uint64_t k2, uint64_t k3);
int rm_cmp(const void *a, const void *b);
uint64_t *rm_sorted(Buf *b, uint64_t *count);
/* a name map entry: `index` of a table is filed under a string; nothing is filed under the empty string */
void rm_named(Buf *pairs, uint64_t kind, uint32_t string, uint64_t index);

/* A set of byte strings numbered in order of arrival: the string table, the path tree's (parent, name) pairs,
   the source files */
typedef struct { Buf keys, at, slots; } Names;   /* at: where each key starts, then the end */
uint32_t rm_intern(Names *m, const void *key, uint32_t len);
uint32_t *rm_find(Names *m, const void *key, uint32_t len);   /* the key's slot (1 + its number), or the empty one it belongs in */

typedef struct {
	Buf s[RDI_SECTIONS];
	Names strings, nodes, files;
	Buf pairs;                 /* name map entries: (kind, string, index) */
	Buf scopes;                /* what each scope covers: (first, ~end, scope) */
	Buf globals;               /* what each global variable covers, the same way */
	Buf cases;                 /* where local variables live: (first, end, location), each local's together */
	/* types: per type id of the reader, 1 + the index of the type made for it (0: not made); the full definitions
	   by name; scratch for a key or a parameter list */
	uint32_t pointer_size;
	Buf made, scratch, defined_id;
	Names defined;
	const void *reader;        /* the converter's own state */
} Out;

/* A new output; arch is RDI_Arch (1 x64, 2 x86) */
void rm_begin(Out *o, uint32_t arch);
/* The file, in a block the caller frees, from what o holds and maps (per line with code: file, line, offset, 0).
   Frees what o and maps hold. */
uint8_t *rm_end(Out *o, Buf *maps, uint64_t *size);

bool rm_slash(uint8_t c);
/* The path's node in the tree of path parts, made if new; a relative path starts from `node` */
uint32_t rm_path(Out *o, uint32_t node, const uint8_t *p, uint32_t n);
/* the source file of a path's node, made if new; a file keeps the first checksum seen for it (kind: 1 MD5, 2 SHA1, 3 SHA256) */
uint32_t rm_file(Out *o, uint32_t node, uint8_t sum_kind, const uint8_t *sum, uint32_t sum_n);
uint64_t rm_pair(Buf *b, uint64_t first, uint64_t opl);   /* where it went, for rm_scope and rm_proc */
/* A scope of `proc` inside `parent`, covering the pairs [first, opl) written to the scope offsets since `start` */
uint32_t rm_scope(Out *o, uint32_t proc, uint32_t parent, uint32_t inline_site, uint64_t start);
uint32_t rm_type(Out *o, RdiType y);
/* A location at a register (RDI_RegCodeX64, or RM_CFA: the CFA) plus an offset, or at the address stored there */
enum { RM_CFA = 0xff };
uint64_t rm_reg_plus(Out *o, uint64_t reg, int32_t off, bool indirect);
/* A line table from records (offset, order, file, line), sorted here */
uint32_t rm_lines(Out *o, Buf *lines);
/* A procedure and its root scope, covering the pairs written to the scope offsets since `start` */
uint32_t rm_proc(Out *o, RdiSymbol y, uint64_t start);
/* Puts each scope's locals together and writes their location sets (rm_end does it) */
void rm_locals(Out *o);
/* A vmap from ranges (first, ~end, index): at each offset the covering range that sorts last */
void rm_vmap(Buf *out, Buf *ranges);
#endif
