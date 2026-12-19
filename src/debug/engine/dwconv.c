/* DWARF to RDI (conv.h): units, their line tables, procedures and their scopes. Addresses become image offsets
   (less the image's base, dwarf.h). Not yet: inline sites, types, variables. */
#include "conv.h"
#include "dwarf.h"
#include "rdimake.h"
#include <stdlib.h>

typedef struct { Buf *pairs; uint64_t base; } Ranges;

/* a range of an entry, as an image offset. A function the linker dropped is left at address 0, which is below the image
   or, in a position-independent one, its first byte: the ELF header, where no code is. So one at the base is none. */
static void range(void *ctx, uint64_t first, uint64_t opl)
{
	Ranges *r = ctx;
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
	uint64_t order = 0;
	rm_begin(&o, d.machine == 62 ? 1 : d.machine == 3 ? 2 : 0);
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
		   opened or the one around it. */
		unit.procs_first = COUNT(o.s[RDI_PROCEDURES], RdiSymbol);
		open.n = 0;
		*(uint32_t *)rm_add(&open, 4) = 0;
		while (dw_die(&u, &at, &e)) {
			if (!e.tag) {
				if (open.n > 4) open.n -= 4;
				continue;
			}
			uint32_t top = *LAST(open, uint32_t), made = top, proc = ((RdiScope *)o.s[RDI_SCOPES].p)[top].proc;
			uint64_t start = o.s[RDI_SCOPE_VOFFS].n;
			if (e.tag == DW_TAG_subprogram && dw_ranges(&u, &e, range, &r) && o.s[RDI_SCOPE_VOFFS].n > start) {
				DwSpan n = name_of(&u, &other, e, DW_AT_name), link = name_of(&u, &other, e, DW_AT_linkage_name);
				RdiSymbol y = {.name = rm_intern(&o.strings, n.p, (uint32_t)n.n), .link_name = rm_intern(&o.strings, link.p, (uint32_t)link.n),
				               .container_flags = dw_attr(&u, &e, DW_AT_external).u ? 0x80 : 0};
				uint32_t made_proc = rm_proc(&o, y, start);
				made = ((RdiSymbol *)o.s[RDI_PROCEDURES].p)[made_proc].root_scope;
			} else if (proc && (e.tag == DW_TAG_lexical_block || e.tag == DW_TAG_inlined_subroutine) && dw_ranges(&u, &e, range, &r))
				made = rm_scope(&o, proc, top, 0, start);
			else o.s[RDI_SCOPE_VOFFS].n = start;
			if (e.children) *(uint32_t *)rm_add(&open, 4) = made;
		}
		unit.procs_count = COUNT(o.s[RDI_PROCEDURES], RdiSymbol) - unit.procs_first;
		*(RdiUnit *)rm_add(&o.s[RDI_UNITS], sizeof unit) = unit;
	}
	dw_unit_free(&other);
	rm_vmap(&o.s[RDI_UNIT_VMAP], &ranges);
	uint8_t *file = rm_end(&o, &maps, out_size);
	Buf *rest[] = {&lines, &ranges, &files, &open};
	for (unsigned i = 0; i < sizeof rest / sizeof *rest; i += 1) free(rest[i]->p);
	return file;
}
