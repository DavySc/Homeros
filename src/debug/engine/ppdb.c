/* Portable PDB reader (ppdb.h): ECMA-335 II.24 metadata (the root, its
   streams, the #~ tables stream) with the Portable PDB tables of
   dotnet/runtime's docs/design/specs/PortablePdb-Metadata.md.  Every read
   is bounded by the bytes given: a PDB comes from a build, but a damaged
   or hostile one must only be refused (fuzz_debug_ppdb). */
#include <string.h>
#include "ppdb.h"

static uint32_t u16(const unsigned char *b) { return (uint32_t)b[0] | (uint32_t)b[1] << 8; }
static uint32_t u32(const unsigned char *b) { return u16(b) | u16(b + 2) << 16; }

/*@ logic integer culen(unsigned char *p) = p[0] < 0x80 ? 1 : p[0] < 0xC0 ? 2 : 4;
    logic integer cuval(unsigned char *p) = p[0] < 0x80 ? p[0]
      : p[0] < 0xC0 ? (p[0] - 0x80) * 0x100 + p[1]
      : (((p[0] - 0xC0) * 0x100 + p[1]) * 0x100 + p[2]) * 0x100 + p[3];
    predicate cuok(unsigned char *p, unsigned char *e) = p < e && p[0] < 0xE0 && e - p >= culen(p);
    logic integer span(integer n) = n == 1 ? 0x40 : n == 2 ? 0x2000 : 0x10000000;
*/

/* II.23.2's compressed unsigned integer at *b (below e): 1, 2 or 4 bytes,
   *b moved past it; -1 when it runs past e or its first byte is 111xxxxx */
/*@ requires \valid(b) && \base_addr(*b) == \base_addr(e) && *b <= e;
    requires \valid_read(*b + (0 .. e - *b - 1)) && \separated(b, *b + (0 .. e - *b - 1));
    assigns *b;
    behavior ok:
      assumes cuok(*b, e);
      ensures \result == cuval(\old(*b)) && *b == \old(*b) + culen(\old(*b));
    behavior bad:
      assumes !cuok(*b, e);
      ensures \result == -1 && *b == \old(*b);
    complete behaviors;
    disjoint behaviors;
*/
static int64_t cu(const unsigned char **b, const unsigned char *e)
{
	const unsigned char *p = *b;
	if (p >= e) return -1;
	if (p[0] < 0x80) return *b = p + 1, p[0];
	if (p[0] < 0xC0) return e - p < 2 ? -1 : (*b = p + 2, (int64_t)(p[0] - 0x80) * 0x100 + p[1]);
	if (p[0] < 0xE0) return e - p < 4 ? -1 : (*b = p + 4, (((int64_t)(p[0] - 0xC0) * 0x100 + p[1]) * 0x100 + p[2]) * 0x100 + p[3]);
	return -1;
}

/* II.23.2's compressed signed integer: the unsigned form, its lowest bit
   the sign, the rest the value's bits (6, 13 or 28) */
/*@ requires \valid(b) && \valid(v) && \base_addr(*b) == \base_addr(e) && *b <= e;
    requires \valid_read(*b + (0 .. e - *b - 1)) && \separated(b, v, *b + (0 .. e - *b - 1));
    assigns *b, *v;
    behavior ok:
      assumes cuok(*b, e);
      ensures \result == 0 && *b == \old(*b) + culen(\old(*b));
      ensures *v == (cuval(\old(*b)) % 2 == 1 ? cuval(\old(*b)) / 2 - span(culen(\old(*b))) : cuval(\old(*b)) / 2);
    behavior bad:
      assumes !cuok(*b, e);
      ensures \result == -1 && *b == \old(*b);
    complete behaviors;
    disjoint behaviors;
*/
static int cs(const unsigned char **b, const unsigned char *e, int64_t *v)
{
	const unsigned char *p = *b;
	int64_t u = cu(b, e);
	if (u < 0) return -1;
	int64_t span = *b - p == 1 ? 0x40 : *b - p == 2 ? 0x2000 : 0x10000000;
	*v = u % 2 ? u / 2 - span : u / 2;
	return 0;
}

/* blob i of the #Blob heap: its bytes [*a, *e); -1 out of the heap */
static int blob(const Ppdb *p, uint32_t i, const unsigned char **a, const unsigned char **e)
{
	if (i >= p->nblob) return -1;
	const unsigned char *b = p->blob + i, *end = p->blob + p->nblob;
	int64_t n = cu(&b, end);
	if (n < 0 || n > end - b) return -1;
	*a = b, *e = b + n;
	return 0;
}

static uint32_t idx(const unsigned char *b, int big) { return big ? u32(b) : u16(b); }

int ppdb_open(Ppdb *p, const unsigned char *b, size_t n)
{
	memset(p, 0, sizeof *p);
	/* the root: signature, versions, the version string (its length a
	   multiple of 4), flags, then each stream's offset, size and name (a
	   NUL ends it, padded to 4) */
	if (n < 16 || u32(b) != 0x424A5342) return -1;
	uint32_t vl = u32(b + 12);
	if (vl % 4 || vl > n - 16 || n - 16 - vl < 4) return -1;
	size_t at = 16 + vl + 2, ns = u16(b + at);
	const unsigned char *tables = NULL;
	uint32_t ntables = 0;
	for (at += 2; ns--; ) {
		if (n - at < 8) return -1;
		uint32_t off = u32(b + at), size = u32(b + at + 4);
		const unsigned char *name = b + at + 8, *z = memchr(name, 0, n - at - 8 < 32 ? n - at - 8 : 32);
		if (!z || off > n || size > n - off) return -1;
		at += 8 + ((size_t)(z - name) / 4 + 1) * 4;
		if (at > n) return -1;
		if (!strcmp((const char *)name, "#Blob")) p->blob = b + off, p->nblob = size;
		else if (!strcmp((const char *)name, "#Strings")) p->str = b + off, p->nstr = size;
		else if (!strcmp((const char *)name, "#~")) tables = b + off, ntables = size;
	}
	/* #~: heap sizes, which tables are present, their row counts; a
	   standalone PDB holds only tables 0x30 to 0x37, in that order:
	   Document, MethodDebugInformation, LocalScope, LocalVariable,
	   LocalConstant, ImportScope, ... */
	if (!tables || !p->blob || ntables < 24) return -1;
	int heaps = tables[6], bigg = heaps / 2 % 2;
	p->bigblob = heaps / 4 % 2;
	uint32_t lo = u32(tables + 8), hi = u32(tables + 12), rows[8] = { 0 }, k = 0;
	if (lo || hi & 0xFF00FFFFu) return -1;
	for (uint32_t t = 0; t < 8; t += 1)
		if (hi >> (16 + t) & 1) {
			if (ntables - 24 < 4 * (k + 1)) return -1;
			rows[t] = u32(tables + 24 + 4 * k++);
		}
	p->ndoc = rows[0], p->nmdi = rows[1], p->nscope = rows[2], p->nvar = rows[3];
	p->bigdoc = p->ndoc > 0xFFFF, p->bigvar = p->nvar > 0xFFFF;
	p->wdoc = 2 * (p->bigblob ? 4 : 2) + 2 * (bigg ? 4 : 2);   /* Name, HashAlgorithm, Hash, Language */
	p->wmdi = (p->bigdoc ? 4 : 2) + (p->bigblob ? 4 : 2);      /* Document, SequencePoints */
	/* Method (MethodDef: as many rows as MethodDebugInformation), ImportScope, VariableList, ConstantList, StartOffset, Length */
	p->vlist = (p->nmdi > 0xFFFF ? 4 : 2) + (rows[5] > 0xFFFF ? 4 : 2);
	p->wscope = p->vlist + (p->bigvar ? 4 : 2) + (rows[4] > 0xFFFF ? 4 : 2) + 8;
	p->wvar = 4 + (heaps % 2 ? 4 : 2);                          /* Attributes, Index, Name */
	size_t data = 24 + 4 * (size_t)k;
	const unsigned char **to[4] = { &p->doc, &p->mdi, &p->scope, &p->var };
	uint32_t w[4] = { p->wdoc, p->wmdi, p->wscope, p->wvar };
	for (int t = 0; t < 4; t += 1) {
		if ((ntables - data) / w[t] < rows[t]) return -1;
		*to[t] = tables + data, data += (size_t)rows[t] * w[t];
	}
	return 0;
}

long ppdb_locals(const Ppdb *p, uint32_t m, uint32_t il, PpdbLocal *v, size_t cap)
{
	size_t n = 0;
	for (uint32_t i = 0; i < p->nscope; i += 1) {
		const unsigned char *r = p->scope + (size_t)i * p->wscope;
		uint32_t start = u32(r + p->wscope - 8), len = u32(r + p->wscope - 4);
		if (idx(r, p->nmdi > 0xFFFF) != m || il < start || il - start >= len) continue;
		uint32_t a = idx(r + p->vlist, p->bigvar), z = i + 1 < p->nscope ? idx(r + p->wscope + p->vlist, p->bigvar) : p->nvar + 1;
		if (a < 1 || z > p->nvar + 1 || a > z) return -1;
		for (; a < z; a += 1) {
			const unsigned char *x = p->var + (size_t)(a - 1) * p->wvar;
			uint32_t s = idx(x + 4, p->wvar == 8);
			if (n == cap || s >= p->nstr || !memchr(p->str + s, 0, p->nstr - s)) return -1;
			v[n++] = (PpdbLocal){ u16(x + 2), u16(x), (const char *)p->str + s };
		}
	}
	return (long)n;
}

uint32_t ppdb_methods(const Ppdb *p) { return p->nmdi; }

long ppdb_doc(const Ppdb *p, uint32_t d, char *out, size_t cap)
{
	const unsigned char *a, *e;
	if (d < 1 || d > p->ndoc || blob(p, idx(p->doc + (size_t)(d - 1) * p->wdoc, p->bigblob), &a, &e) || a == e || !cap) return -1;
	/* the separator, then each part's blob, joined by it (a separator 0: none) */
	unsigned char sep = *a++;
	size_t n = 0;
	for (int first = 1; a < e; first = 0) {
		int64_t i = cu(&a, e);
		const unsigned char *pa, *pe;
		if (i < 0 || blob(p, (uint32_t)i, &pa, &pe)) return -1;
		size_t m = (size_t)(pe - pa) + (!first && sep);
		if (m >= cap - n) return -1;
		if (!first && sep) out[n++] = (char)sep;
		if (pe != pa) memcpy(out + n, pa, (size_t)(pe - pa)), n += (size_t)(pe - pa);
	}
	out[n] = 0;
	return (long)n;
}

long ppdb_points(const Ppdb *p, uint32_t m, PpdbPoint *v, size_t cap)
{
	if (m < 1 || m > p->nmdi) return -1;
	const unsigned char *row = p->mdi + (size_t)(m - 1) * p->wmdi, *a, *e;
	uint32_t doc = idx(row, p->bigdoc), sp = idx(row + (p->bigdoc ? 4 : 2), p->bigblob);
	if (!sp) return 0;
	if (blob(p, sp, &a, &e)) return -1;
	/* the header: the local signature, then the first document when the
	   row names none */
	int64_t x = cu(&a, e);
	if (x < 0 || (!doc && (x = cu(&a, e)) < 0)) return -1;
	if (!doc) doc = (uint32_t)x;
	size_t n = 0;
	int64_t il = 0, line = -1, col = 0;   /* line -1: no visible point yet */
	for (int first = 1; a < e; first = 0) {
		int64_t d = cu(&a, e), dl, dc;
		if (d < 0) return -1;
		if (!first && !d) {   /* a document record */
			if ((x = cu(&a, e)) < 0) return -1;
			doc = (uint32_t)x;
			continue;
		}
		il += d;
		if ((dl = cu(&a, e)) < 0 || (dl ? cs(&a, e, &dc) : (dc = cu(&a, e)) < 0)) return -1;
		if (n == cap) return -1;
		PpdbPoint *q = &v[n++];
		if (!dl && !dc) { *q = (PpdbPoint){ (uint32_t)il, doc, PPDB_HIDDEN, 0, PPDB_HIDDEN, 0 }; continue; }
		/* the start: absolute for the first visible point, else a signed
		   change from the last visible one */
		int64_t sl, sc;
		if (line < 0) { if ((sl = cu(&a, e)) < 0 || (sc = cu(&a, e)) < 0) return -1; }
		else if (cs(&a, e, &sl) || cs(&a, e, &sc)) return -1;
		line = line < 0 ? sl : line + sl, col = col + sc;
		if (line < 0 || col < 0 || line + dl > 0xFFFFFFFF || col + dc < 0 || col + dc > 0xFFFF) return -1;
		*q = (PpdbPoint){ (uint32_t)il, doc, (uint32_t)line, (uint32_t)col, (uint32_t)(line + dl), (uint32_t)(col + dc) };
	}
	return (long)n;
}
