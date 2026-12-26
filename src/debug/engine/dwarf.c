#include "dwarf.h"
#include "le.h"
#include <stdlib.h>

/* ---- the ELF file: its sections by name, and where it loads ---- */

bool dwarf_open(Dwarf *d, const void *data, uint64_t size)
{
	static const char *const names[DW_SECTIONS] = {".debug_info", ".debug_abbrev", ".debug_line", ".debug_line_str", ".debug_str",
	                                               ".debug_str_offsets", ".debug_addr", ".debug_rnglists", ".debug_ranges", ".eh_frame", ".debug_loclists", ".debug_loc"};
	const uint8_t *f = data;
	*d = (Dwarf){0};
	if (size < 64 || memcmp(f, "\177ELF\2\1", 6)) return false;           /* 64 bits, little-endian */
	uint64_t shoff = le64(f + 0x28), phoff = le64(f + 0x20);
	uint16_t shsize = le16(f + 0x3a), shnum = le16(f + 0x3c), shstr = le16(f + 0x3e), phsize = le16(f + 0x36), phnum = le16(f + 0x38);
	d->machine = le16(f + 0x12);
	if (shsize < 64 || shoff > size || (uint64_t)shnum * shsize > size - shoff || shstr >= shnum) return false;
	for (uint16_t i = 0; phsize >= 56 && phoff <= size && i < phnum && (uint64_t)(i + 1) * phsize <= size - phoff; i += 1) {
		const uint8_t *ph = f + phoff + (uint64_t)i * phsize;
		if (le32(ph) == 1) { d->base = le64(ph + 16) - le64(ph + 8); break; }   /* the first PT_LOAD: where file offset 0 is */
	}
	const uint8_t *strs = f + shoff + (uint64_t)shstr * shsize;
	uint64_t str_at = le64(strs + 24), str_n = le64(strs + 32);
	if (str_at > size || str_n > size - str_at) return false;
	for (uint16_t i = 0; i < shnum; i += 1) {
		const uint8_t *sh = f + shoff + (uint64_t)i * shsize;
		uint64_t name = le32(sh), at = le64(sh + 24), n = le64(sh + 32);
		/* SHT_NOBITS has no bytes; a compressed section (SHF_COMPRESSED) is not read: it counts as missing */
		if (le32(sh + 4) == 8 || le64(sh + 8) & 0x800 || at > size || n > size - at || name >= str_n) continue;
		for (int k = 0; k < DW_SECTIONS; k += 1)
			if (strlen(names[k]) < str_n - name && !memcmp(f + str_at + name, names[k], strlen(names[k]) + 1))
				d->s[k] = (DwSpan){f + at, n}, d->eh_frame = k == DW_EH_FRAME ? le64(sh + 16) : d->eh_frame;
	}
	return d->s[DW_INFO].n != 0;
}

/* ---- reading ---- */

const uint8_t dw_gp[16] = {0, 2, 1, 3, 6, 7, 5, 4, 8, 9, 10, 11, 12, 13, 14, 15};

uint64_t dw_u(DwRead *r, unsigned bytes)
{
	uint64_t v = 0;
	if (r->bad || bytes > 8 || bytes > r->s.n || r->at > r->s.n - bytes) return r->bad = true, 0;
	if (bytes) memcpy(&v, r->s.p + r->at, bytes), r->at += bytes;   /* none from an empty section, whose p is null */
	return v;
}

uint64_t dw_uleb(DwRead *r)
{
	uint64_t v = 0;
	for (unsigned shift = 0;; shift += 7) {
		uint8_t b = (uint8_t)dw_u(r, 1);
		if (shift < 64) v |= (uint64_t)(b & 0x7f) << shift;
		if (!(b & 0x80) || r->bad) return v;
	}
}

int64_t dw_sleb(DwRead *r)
{
	uint64_t v = 0;
	for (unsigned shift = 0;; ) {
		uint8_t b = (uint8_t)dw_u(r, 1);
		if (shift < 64) v |= (uint64_t)(b & 0x7f) << shift;
		shift += 7;
		if (!(b & 0x80) || r->bad) return (int64_t)(shift < 64 && (b & 0x40) ? v | ~0ull << shift : v);
	}
}

DwSpan dw_cstr(DwRead *r)
{
	if (r->bad || r->at >= r->s.n) return r->bad = true, (DwSpan){0};
	const uint8_t *p = r->s.p + r->at, *z = memchr(p, 0, r->s.n - r->at);
	if (!z) return r->bad = true, (DwSpan){0};
	r->at += (uint64_t)(z - p) + 1;
	return (DwSpan){p, (uint64_t)(z - p)};
}

static DwSpan str_at(DwSpan s, uint64_t at)
{
	DwRead r = {s, at, false};
	return dw_cstr(&r);
}

/* a 4-byte length, or 0xffffffff and an 8-byte one (64-bit DWARF) */
static uint64_t length(DwRead *r, uint8_t *offset_size)
{
	uint64_t n = dw_u(r, 4);
	*offset_size = 4;
	if (n == 0xffffffff) n = dw_u(r, 8), *offset_size = 8;
	return n;
}

/* ---- forms ---- */

enum { F_ADDR = 0x01, F_BLOCK2 = 0x03, F_BLOCK4, F_DATA2, F_DATA4, F_DATA8, F_STRING, F_BLOCK, F_BLOCK1, F_DATA1, F_FLAG, F_SDATA,
       F_STRP, F_UDATA, F_REF_ADDR, F_REF1, F_REF2, F_REF4, F_REF8, F_REF_UDATA, F_INDIRECT, F_SEC_OFFSET, F_EXPRLOC,
       F_FLAG_PRESENT, F_STRX, F_ADDRX, F_REF_SUP4, F_STRP_SUP, F_DATA16, F_LINE_STRP, F_REF_SIG8, F_IMPLICIT_CONST, F_LOCLISTX,
       F_RNGLISTX, F_REF_SUP8, F_STRX1, F_STRX2, F_STRX3, F_STRX4, F_ADDRX1, F_ADDRX2, F_ADDRX3, F_ADDRX4,
       F_GNU_ADDR_INDEX = 0x1f01, F_GNU_STR_INDEX, F_GNU_REF_ALT = 0x1f20, F_GNU_STRP_ALT };

static DwSpan block(DwRead *r, uint64_t n)
{
	if (r->bad || n > r->s.n - r->at) return r->bad = true, (DwSpan){0};
	r->at += n;
	return (DwSpan){r->s.p + r->at - n, n};
}

static uint64_t indexed(const DwUnit *u, int k, uint64_t base, uint64_t i, unsigned size)
{
	DwRead t = {u->d->s[k], base + i * size, false};
	return dw_u(&t, size);
}

/* reads one value of `form` at r; false on a form not known */
static bool value(const DwUnit *u, DwRead *r, uint64_t form, int64_t implicit, DwValue *v)
{
	static const uint8_t sizes[] = {[F_DATA1] = 1, [F_DATA2] = 2, [F_DATA4] = 4, [F_DATA8] = 8, [F_REF1] = 1, [F_REF2] = 2, [F_REF4] = 4, [F_REF8] = 8,
	                                [F_STRX1] = 1, [F_STRX2] = 2, [F_STRX3] = 3, [F_STRX4] = 4, [F_ADDRX1] = 1, [F_ADDRX2] = 2, [F_ADDRX3] = 3, [F_ADDRX4] = 4};
	*v = (DwValue){.form = form};
	uint8_t n = form < sizeof sizes ? sizes[form] : 0;
	switch (form) {
	case F_ADDR: v->cls = DW_ADDRESS, v->u = dw_u(r, u->addr_size); break;
	case F_DATA1: case F_DATA2: case F_DATA4: case F_DATA8:
		v->cls = DW_CONSTANT, v->u = dw_u(r, n), v->s = n < 8 && v->u >> (8 * n - 1) ? (int64_t)(v->u | ~0ull << 8 * n) : (int64_t)v->u; break;
	case F_SDATA: v->cls = DW_CONSTANT, v->s = dw_sleb(r), v->u = (uint64_t)v->s; break;
	case F_UDATA: v->cls = DW_CONSTANT, v->u = dw_uleb(r), v->s = (int64_t)v->u; break;
	case F_IMPLICIT_CONST: v->cls = DW_CONSTANT, v->s = implicit, v->u = (uint64_t)implicit; break;
	case F_DATA16: v->cls = DW_BLOCK, v->bytes = block(r, 16); break;
	case F_FLAG: v->cls = DW_FLAG, v->u = dw_u(r, 1); break;
	case F_FLAG_PRESENT: v->cls = DW_FLAG, v->u = 1; break;
	case F_STRING: v->cls = DW_STRING, v->bytes = dw_cstr(r); break;
	case F_STRP: case F_LINE_STRP: v->cls = DW_STRING, v->bytes = str_at(u->d->s[form == F_STRP ? DW_STR : DW_LINE_STR], dw_u(r, u->offset_size)); break;
	case F_STRP_SUP: case F_GNU_STRP_ALT: v->cls = DW_STRING, dw_u(r, u->offset_size); break;   /* in a supplementary file: not read */
	case F_STRX: case F_GNU_STR_INDEX: case F_STRX1: case F_STRX2: case F_STRX3: case F_STRX4: {
		uint64_t i = n ? dw_u(r, n) : dw_uleb(r);
		v->cls = DW_STRING, v->bytes = str_at(u->d->s[DW_STR], indexed(u, DW_STR_OFFSETS, u->str_offsets, i, u->offset_size));
	} break;
	case F_ADDRX: case F_GNU_ADDR_INDEX: case F_ADDRX1: case F_ADDRX2: case F_ADDRX3: case F_ADDRX4: {
		uint64_t i = n ? dw_u(r, n) : dw_uleb(r);
		v->cls = DW_ADDRESS, v->u = indexed(u, DW_ADDR, u->addr, i, u->addr_size);
	} break;
	case F_REF1: case F_REF2: case F_REF4: case F_REF8: v->cls = DW_REFERENCE, v->u = u->at + dw_u(r, n); break;
	case F_REF_UDATA: v->cls = DW_REFERENCE, v->u = u->at + dw_uleb(r); break;
	case F_REF_ADDR: v->cls = DW_REFERENCE, v->u = dw_u(r, u->version <= 2 ? u->addr_size : u->offset_size); break;
	case F_REF_SIG8: v->cls = DW_CONSTANT, v->u = dw_u(r, 8); break;   /* a type unit's signature: not followed */
	case F_REF_SUP4: dw_u(r, 4); break;
	case F_REF_SUP8: dw_u(r, 8); break;
	case F_GNU_REF_ALT: dw_u(r, u->offset_size); break;
	case F_BLOCK1: case F_BLOCK2: case F_BLOCK4: v->cls = DW_BLOCK, v->bytes = block(r, dw_u(r, form == F_BLOCK1 ? 1 : form == F_BLOCK2 ? 2 : 4)); break;
	case F_BLOCK: case F_EXPRLOC: v->cls = DW_BLOCK, v->bytes = block(r, dw_uleb(r)); break;
	case F_SEC_OFFSET: v->cls = DW_OFFSET, v->u = dw_u(r, u->offset_size); break;
	case F_LOCLISTX: case F_RNGLISTX: v->cls = DW_LIST, v->u = dw_uleb(r); break;
	case F_INDIRECT: {   /* once: an indirect form naming another would recurse a level per byte */
		uint64_t f = dw_uleb(r);
		return f != F_INDIRECT && value(u, r, f, implicit, v);
	}
	default: return false;
	}
	return !r->bad;
}

/* ---- units and entries ---- */

static bool attrs(const DwUnit *u, const DwDie *e, uint64_t name, DwValue *out, uint64_t *next)
{
	DwRead a = {u->d->s[DW_ABBREV], e->attrs, false}, r = {u->d->s[DW_INFO], e->values, false};
	DwValue v;
	*out = (DwValue){0};
	for (;;) {
		uint64_t at = dw_uleb(&a), form = dw_uleb(&a);
		int64_t implicit = form == F_IMPLICIT_CONST ? dw_sleb(&a) : 0;
		if (a.bad) return false;
		if (!at && !form) break;
		if (!value(u, &r, form, implicit, &v)) return false;
		if (at == name) *out = v;
	}
	if (next) *next = r.at;
	return true;
}

DwValue dw_attr(const DwUnit *u, const DwDie *e, uint64_t name)
{
	DwValue v;
	attrs(u, e, name, &v, NULL);
	return v;
}

bool dw_skip(const DwUnit *u, const DwDie *e, uint64_t *next) { return attrs(u, e, 0, &(DwValue){0}, next); }

bool dw_die(const DwUnit *u, uint64_t *at, DwDie *e)
{
	DwRead r = {u->d->s[DW_INFO], *at, false};
	if (*at >= u->end) return false;
	*e = (DwDie){.offset = *at};
	uint64_t code = dw_uleb(&r);
	if (r.bad) return false;
	if (!code) return *at = r.at, true;
	if (code > u->code_count || !u->codes[code - 1]) return false;
	DwRead a = {u->d->s[DW_ABBREV], u->codes[code - 1], false};
	e->tag = dw_uleb(&a), e->children = dw_u(&a, 1) == 1, e->attrs = a.at, e->values = r.at;
	return !a.bad && dw_skip(u, e, at) && *at <= u->end;
}

void dw_unit_free(DwUnit *u) { free(u->codes), u->codes = NULL; }

bool dw_unit(const Dwarf *d, uint64_t *at, DwUnit *u)
{
	DwRead r;
	do {   /* a version not known, or an address size: the next unit */
		r = (DwRead){d->s[DW_INFO], *at, false};
		*u = (DwUnit){.d = d, .at = *at};
		uint64_t n = length(&r, &u->offset_size);
		if (r.bad || n > r.s.n - r.at) return false;
		u->end = r.at + n, *at = u->end;
		u->version = (uint16_t)dw_u(&r, 2);
		if (u->version < 2 || u->version > 5) continue;
		if (u->version == 5) u->kind = (uint8_t)dw_u(&r, 1), u->addr_size = (uint8_t)dw_u(&r, 1), u->abbrev = dw_u(&r, u->offset_size);
		else u->kind = 1, u->abbrev = dw_u(&r, u->offset_size), u->addr_size = (uint8_t)dw_u(&r, 1);
		if (u->version == 5 && (u->kind == 4 || u->kind == 5)) dw_u(&r, 8);                     /* skeleton, split: a dwo id */
		else if (u->version == 5 && (u->kind == 2 || u->kind == 6)) dw_u(&r, 8), dw_u(&r, u->offset_size);   /* type units */
	} while (r.bad || u->version < 2 || u->version > 5 || (u->addr_size != 4 && u->addr_size != 8));
	u->entries = r.at;
	/* the abbreviations: each code's offset (codes are small and mostly dense) */
	uint32_t cap = 0;
	for (DwRead a = {d->s[DW_ABBREV], u->abbrev, false};;) {
		uint64_t code = dw_uleb(&a);
		if (!code || a.bad) break;
		if (code > 1u << 20) break;
		if (code > cap) {
			uint32_t more = (uint32_t)code * 2;
			if (!(u->codes = realloc(u->codes, more * sizeof *u->codes))) abort();
			memset(u->codes + cap, 0, (more - cap) * sizeof *u->codes);
			cap = more;
		}
		u->codes[code - 1] = a.at;
		dw_uleb(&a), dw_u(&a, 1);
		for (uint64_t name = 1, form = 1; !a.bad && (name || form);)
			if ((name = dw_uleb(&a), form = dw_uleb(&a)) == F_IMPLICIT_CONST) dw_sleb(&a);
	}
	u->code_count = cap;
	/* the bases DWARF 5's index forms count from, in the unit's first entry */
	DwDie e;
	uint64_t first = u->entries;
	if (dw_die(u, &first, &e) && e.tag) {
		DwValue s = dw_attr(u, &e, DW_AT_str_offsets_base), x = dw_attr(u, &e, DW_AT_addr_base), g = dw_attr(u, &e, DW_AT_rnglists_base), l = dw_attr(u, &e, DW_AT_loclists_base);
		u->str_offsets = s.cls ? s.u : 8, u->addr = x.cls ? x.u : 8, u->rnglists = g.cls ? g.u : 0, u->loclists = l.cls ? l.u : 0;
		u->low = dw_attr(u, &e, DW_AT_low_pc).u;   /* read once the bases are: it can be an index into .debug_addr */
	}
	return true;
}

/* ---- ranges ---- */

/* A list of ranges (DW_AT_ranges) or, with `places`, a location list (each range with an expression): before DWARF 5
   pairs, a first of all ones setting the base, (0, 0) ending (.debug_ranges, .debug_loc: an expression of 2-byte length);
   from 5 the entries of .debug_rnglists or .debug_loclists, whose kinds differ only in loclists' default location (5) */
static bool walk(const DwUnit *u, DwValue v, bool places, DwEach each, void *ctx)
{
	uint64_t base = u->low, max = u->addr_size == 4 ? 0xffffffffu : ~0ull, a = 0, b = 0;
	if (v.cls == DW_BLOCK && places) return each(ctx, 0, ~0ull, v.bytes), true;
	if (v.cls != DW_OFFSET && v.cls != DW_LIST && v.cls != DW_CONSTANT) return false;   /* DWARF 2 and 3: an offset as data4 or data8 */
	if (u->version < 5) {
		for (DwRead r = {u->d->s[places ? DW_LOC : DW_RANGES], v.u, false};;) {
			DwSpan x = {0};
			a = dw_u(&r, u->addr_size), b = dw_u(&r, u->addr_size);
			if (places && a != max && (a || b)) x.n = dw_u(&r, 2), x.p = r.s.p + r.at, r.at += x.n, r.bad |= r.at > r.s.n;
			if (r.bad || (!a && !b)) return true;
			if (a == max) base = b;
			else if (a < b) each(ctx, base + a, base + b, x);
		}
	}
	int k = places ? DW_LOCLISTS : DW_RNGLISTS;
	uint64_t list_base = places ? u->loclists : u->rnglists, at = v.cls == DW_LIST ? list_base + indexed(u, k, list_base, v.u, u->offset_size) : v.u;
	for (DwRead r = {u->d->s[k], at, false};;) {
		uint64_t kind = dw_u(&r, 1);
		DwSpan x = {0};
		if (places && kind == 5) kind = 8, a = 0, b = ~0ull;   /* a default location: everywhere (no other is written beside one here) */
		else if (places && kind > 5) kind -= 1;
		switch (kind) {
		case 1: base = indexed(u, DW_ADDR, u->addr, dw_uleb(&r), u->addr_size); continue;
		case 2: a = indexed(u, DW_ADDR, u->addr, dw_uleb(&r), u->addr_size), b = indexed(u, DW_ADDR, u->addr, dw_uleb(&r), u->addr_size); break;
		case 3: a = indexed(u, DW_ADDR, u->addr, dw_uleb(&r), u->addr_size), b = a + dw_uleb(&r); break;
		case 4: a = base + dw_uleb(&r), b = base + dw_uleb(&r); break;
		case 5: base = dw_u(&r, u->addr_size); continue;
		case 6: a = dw_u(&r, u->addr_size), b = dw_u(&r, u->addr_size); break;
		case 7: a = dw_u(&r, u->addr_size), b = a + dw_uleb(&r); break;
		case 8: break;
		default: return true;   /* 0 ends the list; anything else is not known */
		}
		if (places) x.n = dw_uleb(&r), x.p = r.s.p + r.at, r.bad |= x.n > r.s.n - r.at, r.at += r.bad ? 0 : x.n;
		if (r.bad) return true;
		if (a < b) each(ctx, a, b, x);
	}
}

bool dw_ranges(const DwUnit *u, const DwDie *e, DwEach each, void *ctx)
{
	DwValue lo = dw_attr(u, e, DW_AT_low_pc), hi = dw_attr(u, e, DW_AT_high_pc);
	if (lo.cls == DW_ADDRESS && hi.cls) {
		uint64_t opl = hi.cls == DW_ADDRESS ? hi.u : lo.u + hi.u;
		if (lo.u < opl) each(ctx, lo.u, opl, (DwSpan){0});
		return true;
	}
	return walk(u, dw_attr(u, e, DW_AT_ranges), false, each, ctx);
}

bool dw_places(const DwUnit *u, const DwDie *e, DwEach each, void *ctx) { return walk(u, dw_attr(u, e, DW_AT_location), true, each, ctx); }

/* ---- line programs ---- */

static void restart(DwLines *l) { l->addr = 0, l->file = 1, l->line = 1, l->stmt = l->default_stmt, l->end_seq = false; }

/* DWARF 5's directory or file table: its format (pairs of content type and form), then its entries */
static void table(DwLines *l, const DwUnit *u, uint64_t *format, uint8_t *format_count, uint64_t *count, DwSpan *entries)
{
	*format_count = (uint8_t)dw_u(&l->r, 1), *format = l->r.at;
	for (uint8_t i = 0; i < *format_count; i += 1) dw_uleb(&l->r), dw_uleb(&l->r);
	*count = dw_uleb(&l->r);
	if (l->r.at > l->end || *count > l->end - l->r.at || (*count && !*format_count)) l->r.bad = true;   /* bounds the loops below and entry()'s */
	uint64_t start = l->r.at;
	for (uint64_t i = 0; i < *count && !l->r.bad; i += 1) {
		DwRead f = {l->r.s, *format, false};
		for (uint8_t k = 0; k < *format_count; k += 1) {
			dw_uleb(&f);
			if (!value(u, &l->r, dw_uleb(&f), 0, &(DwValue){0})) l->r.bad = true;
		}
	}
	*entries = (DwSpan){l->r.s.p + start, l->r.at - start};
}

static DwUnit line_unit(const DwLines *l, const Dwarf *d) { return (DwUnit){.d = d, .version = l->version, .addr_size = l->addr_size, .offset_size = l->offset_size, .str_offsets = 8}; }

bool dw_lines(DwLines *l, const Dwarf *d, uint64_t offset, uint8_t addr_size)
{
	*l = (DwLines){.r = {d->s[DW_LINE], offset, false}, .addr_size = addr_size, .d = d};
	uint64_t n = length(&l->r, &l->offset_size);
	if (l->r.bad || n > l->r.s.n - l->r.at) return false;
	l->end = l->r.at + n;
	l->version = (uint16_t)dw_u(&l->r, 2);
	if (l->version < 2 || l->version > 5) return false;
	if (l->version == 5) l->addr_size = (uint8_t)dw_u(&l->r, 1), dw_u(&l->r, 1);
	uint64_t header = dw_u(&l->r, l->offset_size);
	l->program = l->r.at + header;
	l->min_inst = (uint8_t)dw_u(&l->r, 1);
	l->max_ops = l->version >= 4 ? (uint8_t)dw_u(&l->r, 1) : 1;
	l->default_stmt = (uint8_t)dw_u(&l->r, 1);
	l->line_base = (int8_t)dw_u(&l->r, 1), l->line_range = (uint8_t)dw_u(&l->r, 1), l->opcode_base = (uint8_t)dw_u(&l->r, 1);
	if (l->r.bad || !l->line_range || !l->opcode_base || l->program > l->end) return false;
	l->lengths = block(&l->r, l->opcode_base - 1u).p;
	if (l->version == 5) {
		DwUnit u = line_unit(l, d);
		table(l, &u, &l->dir_format, &l->dir_format_count, &l->dir_count, &l->dirs);
		table(l, &u, &l->file_format, &l->file_format_count, &l->file_count, &l->files);
	} else {   /* strings until an empty one; files: a name, then its directory, time and size */
		uint64_t start = l->r.at;
		while (!l->r.bad && dw_cstr(&l->r).n) l->dir_count += 1;
		l->dirs = (DwSpan){l->r.s.p + start, l->r.at - start};
		start = l->r.at;
		while (!l->r.bad && dw_cstr(&l->r).n) dw_uleb(&l->r), dw_uleb(&l->r), dw_uleb(&l->r), l->file_count += 1;
		l->files = (DwSpan){l->r.s.p + start, l->r.at - start};
	}
	if (l->r.bad) return false;
	l->r.at = l->program, l->r.s.n = l->end;
	restart(l);
	return true;
}

bool dw_line(DwLines *l, DwRow *row)
{
	if (l->end_seq) restart(l);
	while (l->r.at < l->end && !l->r.bad) {
		uint8_t op = (uint8_t)dw_u(&l->r, 1);
		if (op >= l->opcode_base) {   /* special: an address and a line advance, then a row */
			uint8_t adj = op - l->opcode_base;
			l->addr += (uint64_t)l->min_inst * (adj / l->line_range), l->line += (uint64_t)(l->line_base + adj % l->line_range);
		} else if (op == 0) {         /* extended */
			uint64_t n = dw_uleb(&l->r), next = l->r.at + n;
			if (n > l->end - l->r.at) return false;
			uint8_t sub = n ? (uint8_t)dw_u(&l->r, 1) : 0;
			if (sub == 1) l->end_seq = true;
			else if (sub == 2 && n >= 2) l->addr = dw_u(&l->r, n - 1 < 8 ? (unsigned)n - 1 : 8);
			l->r.at = next;
			if (sub != 1) continue;
		} else if (op == 2) { l->addr += l->min_inst * dw_uleb(&l->r); continue; }
		else if (op == 3) { l->line += (uint64_t)dw_sleb(&l->r); continue; }
		else if (op == 4) { l->file = dw_uleb(&l->r); continue; }
		else if (op == 6) { l->stmt = !l->stmt; continue; }
		else if (op == 8) { l->addr += (uint64_t)l->min_inst * ((255u - l->opcode_base) / l->line_range); continue; }
		else if (op == 9) { l->addr += dw_u(&l->r, 2); continue; }
		else if (op != 1) {           /* any other standard opcode: its operands, as the header counts them */
			for (uint8_t i = 0; i < l->lengths[op - 1]; i += 1) dw_uleb(&l->r);
			continue;
		}
		if (l->r.bad) return false;
		*row = (DwRow){.addr = l->addr, .file = l->file, .line = l->line, .stmt = l->stmt, .end = l->end_seq};
		return true;
	}
	return false;
}

/* entry i of a DWARF 5 table: its path, directory index */
static bool entry(const DwLines *l, DwSpan entries, uint64_t format, uint8_t format_count, uint64_t count, uint64_t i, DwSpan *path, uint64_t *dir)
{
	if (i >= count) return false;
	DwUnit u = line_unit(l, l->d);
	DwRead r = {entries, 0, false};
	for (uint64_t k = 0; k <= i; k += 1) {
		DwRead f = {l->r.s, format, false};
		for (uint8_t j = 0; j < format_count; j += 1) {
			uint64_t type = dw_uleb(&f);
			DwValue v;
			if (!value(&u, &r, dw_uleb(&f), 0, &v)) return false;
			if (k == i && type == 1) *path = v.bytes;        /* DW_LNCT_path */
			if (k == i && type == 2) *dir = v.u;             /* DW_LNCT_directory_index */
		}
	}
	return true;
}

/* entry i of a table of strings (before DWARF 5); a file's entry has three numbers after its string */
static bool string_entry(DwSpan entries, uint64_t i, bool file, DwSpan *s, uint64_t *dir)
{
	DwRead r = {entries, 0, false};
	for (uint64_t k = 0; r.at < entries.n; k += 1) {
		*s = dw_cstr(&r);
		if (file) *dir = dw_uleb(&r), dw_uleb(&r), dw_uleb(&r);
		if (r.bad) return false;
		if (k == i) return true;
	}
	return false;
}

bool dw_file(const DwLines *l, uint64_t f, DwSpan *dir, DwSpan *name)
{
	uint64_t d = 0;
	*dir = *name = (DwSpan){0};
	if (l->version == 5)
		return entry(l, l->files, l->file_format, l->file_format_count, l->file_count, f, name, &d) &&
		       (entry(l, l->dirs, l->dir_format, l->dir_format_count, l->dir_count, d, dir, &(uint64_t){0}) || true);
	/* before 5, files count from 1 and directory 0 is the unit's own */
	if (!f || !string_entry(l->files, f - 1, true, name, &d)) return false;
	if (d) string_entry(l->dirs, d - 1, false, dir, &(uint64_t){0});
	return true;
}
