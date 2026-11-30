/* libFuzzer: any bytes as a PDB, read three ways, each with one seed corpus (tests/fuzz_debug_pdb/):
   as a container, every stream read (no read outside the file, no allocation larger than it); as a PDB,
   every module with its line records, every contribution and section (no read outside the streams); and
   through the converter, then the reader over what it wrote (the converter never reads outside the PDB,
   and what it writes always opens). */
#include "../src/debug/engine/conv.h"
#include "../src/debug/engine/msf.h"
#include "../src/debug/engine/pdb.h"
#include "../src/debug/engine/rdi.h"
#include <stdlib.h>
#include <string.h>

static void container(const uint8_t *data, size_t size)
{
	uint8_t *buf = malloc(size ? size : 1);   /* exact size, so ASan sees one byte past the file */
	memcpy(buf, data, size);
	Msf m;
	if (msf_open(&m, buf, size)) {
		volatile uint32_t sum = 0;
		for (uint32_t i = 0; i < m.streams && i < 4096; i += 1) {
			uint32_t n;
			uint8_t *s = msf_stream(&m, i, &n);
			if (n) sum += s[0] + s[n - 1];
			free(s);
		}
		msf_close(&m);
	}
	free(buf);
}

static void pdb(const uint8_t *data, size_t size)
{
	uint8_t *buf = malloc(size ? size : 1);
	memcpy(buf, data, size);
	Pdb p;
	if (pdb_open(&p, buf, size)) {
		volatile uint64_t sum = 0;
		PdbModule m;
		for (uint32_t at = 0; pdb_module(&p, &at, &m);) {
			for (uint32_t i = 0; i < m.name.n; i += 1) sum += m.name.p[i];
			for (uint32_t i = 0; i < m.obj.n; i += 1) sum += m.obj.p[i];
			sum += m.stream + m.first.size;
			PdbSpan syms, c13;
			uint8_t *stream = pdb_module_stream(&p, &m, &syms, &c13);
			PdbLineBlock b;
			for (PdbLineCursor c = {0}; pdb_line_block(&p, c13, &c, &b);) {
				for (uint32_t i = 0; i < b.file.n; i += 1) sum += b.file.p[i];
				for (uint32_t i = 0; i < b.sum.n; i += 1) sum += b.sum.p[i];
				for (uint32_t i = 0; i < 8 * b.count; i += 1) sum += b.lines[i];
			}
			if (syms.n) sum += syms.p[0] + syms.p[syms.n - 1];
			free(stream);
		}
		for (uint32_t i = 0; i < pdb_contribs(&p); i += 1) {
			PdbContrib c = pdb_contrib(&p, i);
			sum += pdb_voff(&p, c.sec, c.off) + c.size + c.mod;
		}
		for (uint32_t i = 0; i <= p.sections + 1; i += 1) {
			PdbSection s = pdb_section(&p, i);
			for (uint32_t j = 0; j < s.name.n; j += 1) sum += s.name.p[j];
		}
		pdb_close(&p);
	}
	free(buf);
}

static void converted(const uint8_t *data, size_t size)
{
	uint8_t *buf = malloc(size ? size : 1);
	memcpy(buf, data, size);
	uint64_t n;
	uint8_t *rdi = rdi_from_pdb(buf, size, &n);
	if (rdi) {
		Rdi r;
		char path[256];
		volatile uint64_t sum = 0;
		if (!rdi_open(&r, rdi, n)) abort();
		for (uint64_t voff = 0x1000; voff < 0x1400; voff += 7) {
			RdiLine l = rdi_row(&r, voff).line;
			RdiSpan v = rdi_voffs_from_line(&r, l.file, l.line);
			for (uint64_t i = 0; i < v.n; i += 1) sum += ((const uint64_t *)v.p)[i];
			sum += rdi_path(&r, rdi_at(&r, RDI_SOURCE_FILES, RdiSourceFile, l.file)->path_node, path, sizeof path);
			const RdiSymbol *y = rdi_at(&r, RDI_PROCEDURES, RdiSymbol, rdi_at(&r, RDI_SCOPES, RdiScope, rdi_vmap(&r, RDI_SCOPE_VMAP, voff))->proc);
			sum += rdi_str(&r, y->name).n + rdi_str(&r, y->link_name).n;
			const RdiInlineSite *site = rdi_at(&r, RDI_INLINE_SITES, RdiInlineSite, rdi_at(&r, RDI_SCOPES, RdiScope, rdi_vmap(&r, RDI_SCOPE_VMAP, voff))->inline_site);
			sum += rdi_str(&r, site->name).n + rdi_row_in(&r, site->line_table, voff).line.line;
		}
		/* a type is made only of types before it, so reading one through always ends */
		for (uint64_t i = 1; i < r.s[RDI_TYPE_NODES].n; i += 1) {
			const RdiType *t = rdi_at(&r, RDI_TYPE_NODES, RdiType, i);
			RdiSpan params = rdi_run(&r, RDI_INDEX_RUNS, t->c, t->kind == 0x1005 || t->kind == 0x1006 ? t->b : 0);
			if ((t->kind < 0x1000 ? 0 : t->kind < 0x2000 || t->kind == 0xf000 ? t->a : t->b) >= i) abort();
			for (uint64_t k = 0; k < params.n; k += 1) if (((const uint32_t *)params.p)[k] >= i) abort();
		}
		/* each record of members is the one its type names, and the records share out the two member tables in order */
		uint64_t next[2] = {1, 1};
		for (uint64_t i = 1; i < r.s[RDI_UDTS].n; i += 1) {
			const RdiUdt *u = rdi_at(&r, RDI_UDTS, RdiUdt, i);
			if (rdi_at(&r, RDI_TYPE_NODES, RdiType, u->self_type)->c != i || (u->member_count && u->member_first != next[u->flags & 1])) abort();
			next[u->flags & 1] += u->member_count;
		}
		if (next[0] != r.s[RDI_MEMBERS].n || next[1] != r.s[RDI_ENUM_MEMBERS].n) abort();
		/* a variable or constant has a type that is there and a place of its kind; at a global variable's first byte the map finds one that covers it */
		static const int tables[3] = {RDI_GLOBALS, RDI_THREAD_VARS, RDI_CONSTANTS};
		for (int k = 0; k < 3; k += 1)
			for (uint64_t i = 1; i < r.s[tables[k]].n; i += 1) {
				const RdiSymbol *y = rdi_at(&r, tables[k], RdiSymbol, i), *found;
				uint64_t off = y->location & 0x00ffffffffffffff;
				if (y->type >= r.s[RDI_TYPE_NODES].n || y->location >> 56 != 6u + (unsigned)k || (k == 2 && off / 8 >= r.s[RDI_LOCATION_CONSTANTS].n)) abort();
				if (k != 0 || rdi_at(&r, RDI_TYPE_NODES, RdiType, y->type)->byte_size == 0) continue;
				found = rdi_at(&r, RDI_GLOBALS, RdiSymbol, rdi_vmap(&r, RDI_GLOBAL_VMAP, off));
				if (off - (found->location & 0x00ffffffffffffff) >= rdi_at(&r, RDI_TYPE_NODES, RdiType, found->type)->byte_size) abort();
			}
		/* the scopes share out the locals in order; a local names its scope and a type that is there; its place is none, at or in a
       register, bytecode that is all there, or a set of such places that is all there */
		uint64_t local = 1;
		for (uint64_t i = 1; i < r.s[RDI_SCOPES].n; i += 1) {
			const RdiScope *c = rdi_at(&r, RDI_SCOPES, RdiScope, i);
			if (c->local_count && c->local_first != local) abort();
			local += c->local_count;
			for (uint64_t j = c->local_first; j < local && c->local_count; j += 1) {
				const RdiSymbol *y = rdi_at(&r, RDI_LOCALS, RdiSymbol, j);
				uint64_t l = y->location, cases = l >> 56 == 9 ? l >> 32 & 0xffffff : 1;
				if (y->container_flags != 2 || y->container != i || y->type >= r.s[RDI_TYPE_NODES].n || (l >> 56 == 9 && (l & 0xffffffff) + cases > r.s[RDI_LOCATION_SETS].n)) abort();
				for (uint64_t k = 0; k < cases; k += 1) {
					uint64_t at = l >> 56 == 9 ? rdi_at(&r, RDI_LOCATION_SETS, RdiLocationCase, (l & 0xffffffff) + k)->location : l, kind = at >> 56;
					if (!(kind == 1 || kind == 3 || kind == 4 || kind == 5 || at == 0) || (l >> 56 == 9 && at == 0) || (kind == 1 && (at & 0x00ffffffffffffff) + 16 > r.s[RDI_LOCATION_BYTECODE].n)) abort();
				}
			}
		}
		if (local != r.s[RDI_LOCALS].n) abort();
		free(rdi);
	}
	free(buf);
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	container(data, size), pdb(data, size), converted(data, size);
	return 0;
}
