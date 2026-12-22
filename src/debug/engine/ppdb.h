/* Portable PDB (the .NET compilers' debug information, ECMA-335 metadata
   with the tables of PortablePdb-Metadata.md), read by homeros-clr, the C#
   debugger's engine program (raddbg-kb 11e-csharp-engine.md: source lines
   to IL offsets for breakpoints, IL offsets to lines at a stop, step
   ranges).  The bytes are the file as read and stay the caller's; nothing
   is allocated. */
#ifndef PPDB_H
#define PPDB_H
#include <stddef.h>
#include <stdint.h>

typedef struct {
	const unsigned char *blob, *str, *doc, *mdi, *scope, *var;   /* the #Blob and #Strings heaps; the Document, MethodDebugInformation,
	                                                                LocalScope and LocalVariable rows */
	uint32_t nblob, nstr, ndoc, nmdi, nscope, nvar, wdoc, wmdi, wscope, wvar;   /* the heaps' bytes; each table's rows and bytes a row */
	uint32_t vlist;                          /* where a LocalScope row's VariableList is */
	int bigblob, bigdoc, bigvar;             /* #Blob, Document and LocalVariable indexes are 4 bytes */
} Ppdb;

/* A sequence point: IL offset of a method, its document (Document row,
   from 1), the lines and columns from 1, end exclusive; a hidden point
   (compiler code with no source) is line PPDB_HIDDEN, columns 0, as
   System.Reflection.Metadata gives it. */
#define PPDB_HIDDEN 0xfeefee
typedef struct { uint32_t il, doc, line, col, eline, ecol; } PpdbPoint;

/* The PDB in b[0, n): 0, or -1 when it is not one (a bound broken, a
   table missing). */
int ppdb_open(Ppdb *p, const unsigned char *b, size_t n);
/* Document row d's name (its parts joined by its separator) into out, cap
   bytes with the NUL: its length, -1 for no such row, a damaged name or
   one that does not fit. */
long ppdb_doc(const Ppdb *p, uint32_t d, char *out, size_t cap);
/* MethodDebugInformation row m's sequence points (m is the method's
   MethodDef row) into v, cap of them, in the blob's order: how many, 0 for
   a method with none, -1 for no such row, a damaged blob or more than cap. */
long ppdb_points(const Ppdb *p, uint32_t m, PpdbPoint *v, size_t cap);
/* A local variable in scope: its slot (ICorDebugILFrame::GetLocalVariable's
   index), its attributes (1: DebuggerHidden, the compiler's own), its name
   in the #Strings heap. */
typedef struct { uint32_t slot, attrs; const char *name; } PpdbLocal;
/* The local variables of method m in scope at IL offset il into v, cap of
   them, the outermost scope's first, each scope's in the table's order: how
   many, -1 for a damaged row or name or more than cap. */
long ppdb_locals(const Ppdb *p, uint32_t m, uint32_t il, PpdbLocal *v, size_t cap);
/* The number of MethodDebugInformation rows (methods). */
uint32_t ppdb_methods(const Ppdb *p);

#endif
