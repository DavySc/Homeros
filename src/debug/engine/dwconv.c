/* DWARF to RDI (conv.h): units, their line tables, procedures and their scopes, types, and the variables of each
   scope. Addresses become image offsets (less the image's base, dwarf.h). Not yet: inline sites and globals. */
#include "conv.h"
#include "dwarf.h"
#include "rdimake.h"
#include <stddef.h>
#include <stdlib.h>

typedef struct { Buf *pairs; uint64_t base; } Ranges;

/* a range of an entry, as an image offset. A function the linker dropped is left at address 0, which is below the image
   or, in a position-independent one, its first byte: the ELF header, where no code is. So one at the base is none. */
static void range(void *ctx, uint64_t first, uint64_t opl, DwSpan no)
{
	Ranges *r = ctx;
	(void)no;
	if (first <= r->base) return;
	rm_pair(r->pairs, first - r->base, opl - r->base);
}

/* `other` the unit that holds offset `at`, kept from the call before when it does */
static bool unit_of(const Dwarf *d, uint64_t at, DwUnit *other)
{
	if (other->codes && at >= other->entries && at < other->end) return true;
	dw_unit_free(other);
	for (uint64_t next = 0; dw_unit(d, &next, other); dw_unit_free(other))
		if (at >= other->entries && at < other->end) return true;
	return false;
}

/* The name of an entry, or of the declaration or the abstract entry it refers to (a definition out of its class,
   an inlined function's): at most two steps, into another unit too (gcc -flto refers across them) */
static DwSpan name_of(const DwUnit *u, DwUnit *other, DwDie e, uint64_t attr)
{
	for (int step = 0; step < 3; step += 1) {
		DwValue n = dw_attr(u, &e, attr), up = dw_attr(u, &e, DW_AT_specification);
		if (n.cls == DW_STRING) return n.bytes;
		if (attr == DW_AT_linkage_name && (n = dw_attr(u, &e, DW_AT_MIPS_linkage_name)).cls == DW_STRING) return n.bytes;
		if (up.cls != DW_REFERENCE) up = dw_attr(u, &e, DW_AT_abstract_origin);
		uint64_t at = up.u;
		if (up.cls != DW_REFERENCE) break;
		if ((at < u->entries || at >= u->end) && !unit_of(u->d, at, other)) break;
		if (at < u->entries || at >= u->end) u = other;
		if (!dw_die(u, &at, &e)) break;
	}
	return (DwSpan){0};
}

/* Types. An entry's node is made when the entry is met; what it names (another entry, by its offset in
   .debug_info: a later one, or itself) is written at the end, from `fix`: (section, the field's byte offset, entry).
   Members and enumerators wait in `parts` until each owner's are put together. `at`: (entry, node), in order. */
/* what: the type's entry, or the value; bits WIDTH: as many as the type has (Zig's packed fields name none); anon: no name */
typedef struct { uint32_t owner, order, name, kind, off, bits, first; bool anon; uint64_t what; } Part;
enum { WIDTH = UINT32_MAX };
/* widths: (entry, DW_AT_bit_size) of the types that have one (Zig's u3: one byte, three bits), in order; flat: the
   members unnamed members may still bring in, for the whole program, since K unnamed members of a record's own type
   would bring in K^depth */
typedef struct { Buf at, fix, parts, widths; uint32_t void_type, basic[0x20], flat; } Types;
/* per depth of entries: see the walk in rdi_from_dwarf */
typedef struct { uint32_t scope, owner, dim; bool own; uint64_t elem, entry; DwSpan frame; } Open;

static void need(Types *t, uint32_t section, uint64_t field, uint64_t entry) { rm_rec(&t->fix, section, field, entry, 0); }

/* the second of the pair (entry, value) in b whose entry is `entry`, 0 when none: b's pairs are in order of entry */
static uint64_t find(const Buf *b, uint64_t entry)
{
	const uint64_t *a = (const uint64_t *)b->p;
	for (uint64_t lo = 0, hi = b->n / 16; lo < hi;) {
		uint64_t mid = lo + (hi - lo) / 2;
		if (a[2 * mid] == entry) return a[2 * mid + 1];
		if (a[2 * mid] < entry) lo = mid + 1; else hi = mid;
	}
	return 0;
}

static uint32_t node_of(const Types *t, uint64_t entry) { return (uint32_t)find(&t->at, entry); }

static void pair(Buf *b, uint64_t entry, uint64_t value)
{
	uint64_t *a = rm_add(b, 16);
	a[0] = entry, a[1] = value;
}

static uint32_t keep(Out *o, Types *t, uint64_t entry, RdiType y)
{
	uint32_t node = rm_type(o, y);
	pair(&t->at, entry, node);
	return node;
}

static int rm_cmp_part(const void *a, const void *b)
{
	const Part *x = a, *y = b;
	return x->owner != y->owner ? (x->owner < y->owner ? -1 : 1) : (x->order > y->order) - (x->order < y->order);
}

/* RDI's built-in type for DW_AT_encoding at a size: boolean, float, signed, signed char, unsigned, unsigned char,
   UTF (DWARF 5, 7.8); 0 for one it has none of (128-bit integers, long double) */
static uint32_t basic(uint64_t encoding, uint64_t size)
{
	static const uint8_t by[0x11][9] = {[2] = {[1] = 0x18}, [4] = {[4] = 0x1b, [8] = 0x1e}, [5] = {[1] = 0x11, [2] = 0x12, [4] = 0x13, [8] = 0x14},
	                                    [6] = {[1] = 0x04}, [7] = {[1] = 0x0a, [2] = 0x0b, [4] = 0x0c, [8] = 0x0d}, [8] = {[1] = 0x07}, [0x10] = {[1] = 0x04, [2] = 0x05, [4] = 0x06}};
	return encoding < 0x11 && size < 9 ? by[encoding][size] : 0;
}

/* The byte size of a node, through aliases and modifiers, an array's from its elements' (a file whose types go round
   gives 0) */
static uint32_t size_of(const Out *o, uint32_t node, int depth)
{
	const RdiType *y = (const RdiType *)o->s[RDI_TYPE_NODES].p + node;
	if (y->byte_size || depth > 32 || !node) return y->byte_size;
	if (y->kind == 0x1000) return size_of(o, y->a, depth + 1);
	if (y->kind == 0x2004) return size_of(o, y->b, depth + 1);
	return y->kind == 0x1004 ? y->b * size_of(o, y->a, depth + 1) : 0;
}

/* the node of built-in type `kind` (0: none), made when first asked for */
static uint32_t built_in(Out *o, Types *t, uint32_t kind, uint64_t size)
{
	if (kind && !t->basic[kind]) t->basic[kind] = rm_type(o, (RdiType){.kind = (uint16_t)kind, .byte_size = (uint32_t)size});
	return t->basic[kind];
}

/* A variable's place from its DWARF expression, as compilers write it for code built without optimisation: a
   register plus an offset (DW_OP_bregN; DW_OP_fbreg over the procedure's frame base, a register or the CFA,
   DW_OP_call_frame_cfa), maybe then the address stored there (DW_OP_deref); a register (DW_OP_regN); a static's
   address (DW_OP_addr); a known value (a constant, DW_OP_stack_value). 0, no place: any other expression. */
static uint64_t place_of(Out *o, DwSpan x, DwSpan frame, uint64_t base, uint8_t addr_size)
{
	DwRead r = {x, 0, false}, f = {frame, 0, false};
	uint64_t op = dw_u(&r, 1), reg = RM_CFA, at;
	int64_t off = 0;
	if (op == 0x91) {   /* fbreg: the frame base plus an offset */
		uint64_t fop = dw_u(&f, 1);
		off = dw_sleb(&r);
		if (fop >= 0x70 && fop <= 0x7f) reg = dw_gp[fop - 0x70] + 1u, off += dw_sleb(&f);
		else if (fop >= 0x50 && fop <= 0x5f) reg = dw_gp[fop - 0x50] + 1u;
		else if (fop != 0x9c || f.bad) return 0;
		if (f.bad || f.at != f.s.n) return 0;
	} else if (op >= 0x70 && op <= 0x7f) reg = dw_gp[op - 0x70] + 1u, off = dw_sleb(&r);
	else if (op >= 0x50 && op <= 0x5f) return r.at == r.s.n && !r.bad ? 5ull << 56 | (uint64_t)(dw_gp[op - 0x50] + 1u) << 48 : 0;
	else if (op == 0x03) return at = dw_u(&r, addr_size), !r.bad && r.at == r.s.n && at > base ? 6ull << 56 | (at - base) : 0;
	else if ((op >= 0x30 && op <= 0x4f) || op == 0x10 || op == 0x11) {   /* a known value (DW_OP_litN, constu, consts, then stack_value) */
		at = op == 0x10 ? dw_uleb(&r) : op == 0x11 ? (uint64_t)dw_sleb(&r) : op - 0x30;
		if (r.bad || r.at + 1 != r.s.n || r.s.p[r.at] != 0x9f) return 0;
		*(uint64_t *)rm_add(&o->s[RDI_LOCATION_CONSTANTS], 8) = at;
		return 8ull << 56 | (o->s[RDI_LOCATION_CONSTANTS].n - 8);
	}
	else return 0;
	bool at_stored = r.at < r.s.n && r.s.p[r.at] == 0x06 && (r.at += 1);
	return r.bad || r.at != r.s.n || off < INT32_MIN || off > INT32_MAX ? 0 : rm_reg_plus(o, reg, (int32_t)off, at_stored);
}

/* A variable's places along its code, as rm_locals takes them: (first, end, location) per range with a place,
   everywhere (0 to all ones) for a single expression */
typedef struct { Out *o; DwSpan frame; uint64_t base; uint8_t addr_size; uint32_t count; } Cases;

static void place_case(void *ctx, uint64_t first, uint64_t opl, DwSpan x)
{
	Cases *c = ctx;
	uint64_t l = place_of(c->o, x, c->frame, c->base, c->addr_size), all = first == 0 && opl == ~0ull;
	if (!l || (!all && first <= c->base)) return;
	rm_rec(&c->o->cases, all ? 0 : first - c->base, all ? ~0ull : opl - c->base, l, 0);
	c->count += 1;
}

/* The first part of `owner` among the n sorted parts (n when it has none) */
static uint32_t parts_of(const Part *p, uint32_t n, uint32_t owner)
{
	uint32_t lo = 0, hi = n;
	while (lo < hi) {
		uint32_t mid = lo + (hi - lo) / 2;
		if (p[mid].owner < owner) lo = mid + 1; else hi = mid;
	}
	return lo < n && p[lo].owner == owner ? lo : n;
}

/* Writes the members of `owner`, `base` bytes on; an unnamed record or union among them by its own members, as MSVC's
   PDB has them, so C's an.s1 names one (depth: a file whose records hold themselves). Returns how many it wrote. */
static uint32_t members(Out *o, Types *t, const Part *p, uint32_t n, uint32_t owner, uint32_t base, int depth)
{
	uint32_t written = 0;
	for (uint32_t k = parts_of(p, n, owner); k < n && p[k].owner == owner; k += 1) {
		if (depth) t->flat -= t->flat > 0;
		uint32_t type = node_of(t, p[k].what), size = size_of(o, type, 0), off = base + p[k].off, inner = type;
		for (int hops = 0; hops < 32 && ((RdiType *)o->s[RDI_TYPE_NODES].p)[inner].kind == 0x1000; hops += 1) inner = ((RdiType *)o->s[RDI_TYPE_NODES].p)[inner].a;
		uint16_t kind = ((RdiType *)o->s[RDI_TYPE_NODES].p)[inner].kind;
		if (p[k].anon && kind >= 0x2000 && kind <= 0x2002 && depth < 8 && t->flat) {
			written += members(o, t, p, n, inner, off, depth + 1);
			continue;
		}
		uint32_t bits = p[k].bits == WIDTH ? (uint32_t)find(&t->widths, p[k].what) : p[k].bits;
		if (p[k].bits == WIDTH && !bits) bits = 8 * size;
		/* a bit field: its first bit counted in the byte at its offset, and as many bytes read as hold it (gdb); a whole
		   number of bytes at a byte is a member of its own */
		if (bits && size && (bits < 8 * size || p[k].first)) type = rm_type(o, (RdiType){.kind = 0xf000, .byte_size = size, .a = type, .b = p[k].first, .c = bits});
		*(RdiMember *)rm_add(&o->s[RDI_MEMBERS], sizeof(RdiMember)) = (RdiMember){.kind = (uint16_t)p[k].kind, .name = p[k].name, .type = type, .off = off};
		written += 1;
	}
	return written;
}

/* After the last unit: every entry named becomes its node; each record's and enum's members are put together in
   the order met; sizes that DWARF leaves to the type named (an alias's, a modifier's, an array's) are worked out.
   Nodes are named by index: rm_type may move them. */
static void types_end(Out *o, Types *t)
{
	uint64_t n, *f = rm_sorted(&t->fix, &n);
	for (uint64_t i = 0; i < n; i += 1)
		*(uint32_t *)(o->s[f[4 * i]].p + f[4 * i + 1]) = f[4 * i + 2] ? node_of(t, f[4 * i + 2]) : t->void_type;
	for (uint32_t i = 1; i < COUNT(o->s[RDI_TYPE_NODES], RdiType); i += 1) {
		uint32_t size = size_of(o, i, 0);
		((RdiType *)o->s[RDI_TYPE_NODES].p)[i].byte_size = size;
	}
	Part *p = (Part *)t->parts.p;
	uint32_t count = COUNT(t->parts, Part);
	if (count) qsort(p, count, sizeof *p, rm_cmp_part);
	for (uint32_t i = 0, k; i < count; i = k) {
		uint32_t owner = p[i].owner;
		bool values = ((RdiType *)o->s[RDI_TYPE_NODES].p)[owner].kind == 0x2003;
		uint32_t first = values ? COUNT(o->s[RDI_ENUM_MEMBERS], RdiEnumMember) : COUNT(o->s[RDI_MEMBERS], RdiMember), made = 0;
		((RdiType *)o->s[RDI_TYPE_NODES].p)[owner].c = COUNT(o->s[RDI_UDTS], RdiUdt);
		for (k = i; k < count && p[k].owner == owner; k += 1)
			if (values) *(RdiEnumMember *)rm_add(&o->s[RDI_ENUM_MEMBERS], sizeof(RdiEnumMember)) = (RdiEnumMember){.name = p[k].name, .val = p[k].what}, made += 1;
		if (!values) made = members(o, t, p, count, owner, 0, 0);
		*(RdiUdt *)rm_add(&o->s[RDI_UDTS], sizeof(RdiUdt)) = (RdiUdt){.self_type = owner, .flags = values, .member_first = first, .member_count = made};
	}
}

/* A line program's file as an RDI source file: a relative directory is taken from the unit's, a relative name from
   its directory. `files` caches it, 1 + the RDI file, per number. */
static uint32_t file_of(Out *o, const DwLines *l, uint64_t f, uint32_t unit_dir, Buf *files)
{
	if (f >= 1u << 16) return 0;
	while (files->n / 4 <= f) rm_add(files, 4);
	uint32_t *slot = (uint32_t *)files->p + f;
	if (*slot) return *slot - 1;
	DwSpan dir, name;
	uint32_t node = 0;
	if (dw_file(l, f, &dir, &name)) {
		if (name.n && !rm_slash(name.p[0])) node = rm_path(o, dir.n && rm_slash(dir.p[0]) ? 0 : unit_dir, dir.p, (uint32_t)dir.n);
		node = rm_path(o, node, name.p, (uint32_t)name.n);
	}
	*slot = rm_file(o, node, 0, NULL, 0) + 1;
	return *slot - 1;
}

uint8_t *rdi_from_dwarf(const void *data, uint64_t size, uint64_t *out_size)
{
	Dwarf d;
	if (!dwarf_open(&d, data, size)) return 0;
	Out o = {.pointer_size = 8};
	Buf lines = {0}, maps = {0}, ranges = {0}, files = {0}, open = {0};
	Types t = {.flat = 1 << 20};
	uint64_t order = 0;
	rm_begin(&o, d.machine == 62 ? 1 : d.machine == 3 ? 2 : 0);
	t.void_type = rm_type(&o, (RdiType){.kind = 1});
	DwUnit u, other = {0};
	for (uint64_t next = 0; dw_unit(&d, &next, &u); dw_unit_free(&u)) {
		uint64_t at = u.entries;
		DwDie e;
		if ((u.kind != 1 && u.kind != 3) || !dw_die(&u, &at, &e) || (e.tag != DW_TAG_compile_unit && e.tag != DW_TAG_partial_unit)) continue;
		DwSpan name = name_of(&u, &other, e, DW_AT_name), dir = dw_attr(&u, &e, DW_AT_comp_dir).bytes;
		DwValue stmts = dw_attr(&u, &e, DW_AT_stmt_list);
		uint32_t unit_index = COUNT(o.s[RDI_UNITS], RdiUnit), unit_dir = rm_path(&o, 0, dir.p, (uint32_t)dir.n);
		/* a unit is named by the last part of its path, as conv.c names a PDB's */
		DwSpan last = name;
		for (uint64_t i = 0; i + 1 < name.n; i += 1) if (rm_slash(name.p[i])) last = (DwSpan){name.p + i + 1, name.n - i - 1};
		RdiUnit unit = {.name = rm_intern(&o.strings, last.p, (uint32_t)last.n), .source_path = rm_path(&o, name.n && rm_slash(name.p[0]) ? 0 : unit_dir, name.p, (uint32_t)name.n)};
		rm_named(&o.pairs, RDI_NAMES_UNITS, unit.name, unit_index);
		Ranges r = {&o.s[RDI_SCOPE_VOFFS], d.base};

		/* Lines: the rows that are statements, and after each sequence a record that ends it, as conv.c does a PDB's
		   blocks. A row on the line of the one before it adds no line; line 0 (code of no line) is no line. The unit
		   covers its sequences: its own ranges can hold holes that end them early (Zig's .debug_ranges). */
		DwLines l;
		lines.n = files.n = 0;
		if (stmts.cls == DW_OFFSET || stmts.cls == DW_CONSTANT) {
			bool live = false, dead = false;
			uint64_t first = 0, line = 0, file = 0;
			DwRow row;
			for (bool ok = dw_lines(&l, &d, stmts.u, u.addr_size); ok && dw_line(&l, &row);) {
				if (dead) { dead = !row.end; continue; }   /* decided at a sequence's first row, as range() does: to its end */
				if (!live) dead = !row.end && row.addr <= d.base, live = !row.end && !dead, first = row.addr, line = 0;
				if (!live) continue;
				uint64_t voff = row.addr - d.base;
				if (row.end) {
					rm_rec(&lines, voff, order++, 0, 0);
					if (first < row.addr) rm_rec(&ranges, first - d.base, ~voff, unit_index, 0);
					live = false;
					continue;
				}
				if (!row.stmt || (row.line == line && row.file == file)) continue;
				line = row.line, file = row.file;
				uint32_t f = row.line ? file_of(&o, &l, row.file, unit_dir, &files) : 0;
				rm_rec(&lines, voff, 1ull << 63 | order++, f, f ? row.line : 0);
				if (f) rm_rec(&maps, f, row.line, voff, 0);
			}
		}
		unit.line_table = rm_lines(&o, &lines);

		/* Procedures and scopes: a subprogram with code opens its root scope, a block or an inlined call a scope
		   inside the open one; an entry's children end at a null entry. `open` holds, per depth, the scope its entry
		   opened or the one around it, and what its children belong to: the scope it opened (`own`), a record's or
		   enum's node, an array's dimensions. */
		unit.procs_first = COUNT(o.s[RDI_PROCEDURES], RdiSymbol);
		open.n = 0;
		rm_add(&open, sizeof(Open));
		while (dw_die(&u, &at, &e)) {
			Open *in = LAST(open, Open);
			if (!e.tag) {
				if (in->elem) need(&t, RDI_TYPE_NODES, in->dim * sizeof(RdiType) + offsetof(RdiType, a), in->elem);   /* the innermost dimension holds the elements */
				if (open.n > sizeof(Open)) open.n -= sizeof(Open);
				continue;
			}
			Open mine = {.scope = in->scope, .frame = in->frame};
			uint32_t proc = ((RdiScope *)o.s[RDI_SCOPES].p)[in->scope].proc;
			uint64_t start = o.s[RDI_SCOPE_VOFFS].n, type = dw_attr(&u, &e, DW_AT_type).u, size = dw_attr(&u, &e, DW_AT_byte_size).u;
			DwSpan n = name_of(&u, &other, e, DW_AT_name);
			uint32_t name = rm_intern(&o.strings, n.p, (uint32_t)n.n), node;
			DwValue width = dw_attr(&u, &e, DW_AT_bit_size);
			if (width.cls == DW_CONSTANT && e.tag != DW_TAG_member) pair(&t.widths, e.offset, width.u);
			if (e.tag == DW_TAG_subprogram && dw_ranges(&u, &e, range, &r) && o.s[RDI_SCOPE_VOFFS].n > start) {
				DwSpan link = name_of(&u, &other, e, DW_AT_linkage_name);
				RdiSymbol y = {.name = name, .link_name = rm_intern(&o.strings, link.p, (uint32_t)link.n), .container_flags = dw_attr(&u, &e, DW_AT_external).u ? 0x80 : 0};
				uint32_t made_proc = rm_proc(&o, y, start);
				mine.scope = ((RdiSymbol *)o.s[RDI_PROCEDURES].p)[made_proc].root_scope, mine.own = true;
				mine.frame = dw_attr(&u, &e, DW_AT_frame_base).bytes;
			} else if (proc && (e.tag == DW_TAG_lexical_block || e.tag == DW_TAG_inlined_subroutine) && dw_ranges(&u, &e, range, &r))
				mine.scope = rm_scope(&o, proc, in->scope, 0, start), mine.own = true;
			else o.s[RDI_SCOPE_VOFFS].n = start;
			if ((e.tag == DW_TAG_variable || e.tag == DW_TAG_formal_parameter) && in->own) {
				Cases c = {&o, in->frame, d.base, u.addr_size, 0};
				uint64_t before = o.cases.n;
				dw_places(&u, &e, place_case, &c);
				need(&t, RDI_LOCALS, o.s[RDI_LOCALS].n + offsetof(RdiSymbol, type), type);
				*(RdiSymbol *)rm_add(&o.s[RDI_LOCALS], sizeof(RdiSymbol)) = (RdiSymbol){.name = name, .flags = e.tag == DW_TAG_formal_parameter, .container = in->scope,
					.root_scope = (uint32_t)(before / 32), .link_name = c.count};
			} else if (e.tag == DW_TAG_base_type) {
				uint32_t b = basic(dw_attr(&u, &e, DW_AT_encoding).u, size);
				keep(&o, &t, e.offset, (RdiType){.kind = 0x2004, .byte_size = (uint32_t)size, .a = name, .b = built_in(&o, &t, b, size)});
			} else if (e.tag == DW_TAG_pointer_type || e.tag == DW_TAG_reference_type || e.tag == DW_TAG_rvalue_reference_type || e.tag == DW_TAG_subroutine_type) {
				node = keep(&o, &t, e.offset, (RdiType){.kind = e.tag == DW_TAG_pointer_type ? 0x1001 : e.tag == DW_TAG_reference_type ? 0x1002 : e.tag == DW_TAG_subroutine_type ? 0x1005 : 0x1003, .byte_size = 8});
				need(&t, RDI_TYPE_NODES, node * sizeof(RdiType) + offsetof(RdiType, a), type);
			} else if (e.tag == DW_TAG_const_type || e.tag == DW_TAG_volatile_type) {
				node = keep(&o, &t, e.offset, (RdiType){.kind = 0x1000, .flags = e.tag == DW_TAG_const_type ? 1 : 2});
				need(&t, RDI_TYPE_NODES, node * sizeof(RdiType) + offsetof(RdiType, a), type);
			} else if (e.tag == DW_TAG_typedef) {
				node = keep(&o, &t, e.offset, (RdiType){.kind = 0x2004, .a = name});
				need(&t, RDI_TYPE_NODES, node * sizeof(RdiType) + offsetof(RdiType, b), type);
			} else if (e.tag == DW_TAG_structure_type || e.tag == DW_TAG_class_type || e.tag == DW_TAG_union_type || e.tag == DW_TAG_enumeration_type) {
				uint16_t kind = e.tag == DW_TAG_structure_type ? 0x2000 : e.tag == DW_TAG_class_type ? 0x2001 : e.tag == DW_TAG_union_type ? 0x2002 : 0x2003;
				bool declared = dw_attr(&u, &e, DW_AT_declaration).u;   /* a declaration only: the name, nothing in it */
				mine.owner = keep(&o, &t, e.offset, (RdiType){.kind = declared ? kind + 5 : kind, .byte_size = (uint32_t)size, .a = name});
				if (kind == 0x2003 && type) need(&t, RDI_TYPE_NODES, mine.owner * sizeof(RdiType) + offsetof(RdiType, b), type);
				if (declared) mine.owner = 0;
			} else if ((e.tag == DW_TAG_member || e.tag == DW_TAG_inheritance || e.tag == DW_TAG_enumerator) && in->owner
			           && !dw_attr(&u, &e, DW_AT_external).u && !dw_attr(&u, &e, DW_AT_declaration).u) {   /* not a C++ static member (DWARF 4 names it a member) */
				DwValue off = dw_attr(&u, &e, DW_AT_data_member_location), bit = dw_attr(&u, &e, DW_AT_data_bit_offset), high = dw_attr(&u, &e, DW_AT_bit_offset);
				uint64_t bits = width.cls ? width.u : bit.cls == DW_CONSTANT ? WIDTH : 0;   /* Zig's packed fields: a first bit, no width */
				if (high.cls == DW_CONSTANT) bit.u = 8 * size - high.u - bits;   /* DWARF 2 to 4: counted from the high end of `size` bytes at the member's offset */
				if (off.cls == DW_BLOCK && off.bytes.n >= 2 && off.bytes.p[0] == 0x23) off.u = dw_uleb(&(DwRead){{off.bytes.p + 1, off.bytes.n - 1}, 0, false});   /* DWARF 2: DW_OP_plus_uconst */
				*(Part *)rm_add(&t.parts, sizeof(Part)) = (Part){.owner = in->owner, .order = COUNT(t.parts, Part), .name = name, .kind = e.tag == DW_TAG_inheritance ? 0x201 : 1,
					.off = (uint32_t)(bit.cls == DW_CONSTANT ? bit.u / 8 : off.u + bit.u / 8), .bits = (uint32_t)bits, .first = (uint32_t)(bit.u % 8), .anon = !n.n && e.tag == DW_TAG_member,
					.what = e.tag == DW_TAG_enumerator ? dw_attr(&u, &e, DW_AT_const_value).u : type};
			} else if (e.tag == DW_TAG_variant_part || e.tag == DW_TAG_variant) mine.owner = in->owner;   /* a variant's members are its record's (Zig's own backend) */
			else if (e.tag == DW_TAG_array_type) mine.elem = type ? type : ~0ull, mine.entry = e.offset;
			else if (e.tag == DW_TAG_subrange_type && in->elem) {   /* one dimension, the outermost first */
				DwValue count = dw_attr(&u, &e, DW_AT_count), upper = dw_attr(&u, &e, DW_AT_upper_bound);
				RdiType y = {.kind = 0x1004, .b = (uint32_t)(count.cls == DW_CONSTANT ? count.u : upper.cls == DW_CONSTANT ? upper.u + 1 : 0)};
				node = in->dim ? rm_type(&o, y) : keep(&o, &t, in->entry, y);
				if (in->dim) ((RdiType *)o.s[RDI_TYPE_NODES].p)[in->dim].a = node;
				in->dim = node;
			}
			if (e.children) *(Open *)rm_add(&open, sizeof(Open)) = mine;
		}
		unit.procs_count = COUNT(o.s[RDI_PROCEDURES], RdiSymbol) - unit.procs_first;
		*(RdiUnit *)rm_add(&o.s[RDI_UNITS], sizeof unit) = unit;
	}
	dw_unit_free(&other);
	types_end(&o, &t);
	rm_vmap(&o.s[RDI_UNIT_VMAP], &ranges);
	uint8_t *file = rm_end(&o, &maps, out_size);
	Buf *rest[] = {&lines, &ranges, &files, &open, &t.at, &t.fix, &t.parts, &t.widths};
	for (unsigned i = 0; i < sizeof rest / sizeof *rest; i += 1) free(rest[i]->p);
	return file;
}
